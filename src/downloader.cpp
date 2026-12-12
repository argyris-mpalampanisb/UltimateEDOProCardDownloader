// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
#include "downloader.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

#include "http.h"

namespace ucd {

namespace {

using Clock = std::chrono::steady_clock;

constexpr int MAX_ATTEMPTS = 4;                 // first try + 3 retries
constexpr std::size_t WRITE_QUEUE_LIMIT = 256;  // back-pressure if the disk is slower than the network

volatile std::sig_atomic_t g_interrupts = 0;

extern "C" void on_sigint(int) {
    if (g_interrupts > 0) std::_Exit(130);  // second Ctrl+C: quit now
    g_interrupts = 1;
}

// YGOPRODeck stores this card's art under another ID (mirrors the Go tool's idConversionMap).
uint32_t convert_id(uint32_t id) { return id == 904186 ? 31533705 : id; }

std::string image_url(const DownloadItem& item) {
    return std::string(item.is_field ? "https://images.ygoprodeck.com/images/cards_cropped/"
                                     : "https://images.ygoprodeck.com/images/cards/") +
           std::to_string(convert_id(item.id)) + ".jpg";
}

size_t append_body(char* ptr, size_t size, size_t nmemb, void* userdata) {
    static_cast<std::string*>(userdata)->append(ptr, size * nmemb);
    return size * nmemb;
}

std::string format_duration(double s) {
    const auto t = static_cast<long>(s + 0.5);
    char buf[32];
    if (t >= 3600) std::snprintf(buf, sizeof buf, "%ldh%02ldm", t / 3600, (t / 60) % 60);
    else if (t >= 60) std::snprintf(buf, sizeof buf, "%ldm%02lds", t / 60, t % 60);
    else std::snprintf(buf, sizeof buf, "%lds", t);
    return buf;
}

// One console line that redraws itself; error lines are printed above it.
class Console {
public:
    void progress(const std::string& line) {
        std::string out = "\r" + line;
        if (line.size() < width_) out.append(width_ - line.size(), ' ');
        width_ = line.size();
        std::fputs(out.c_str(), stdout);
        std::fflush(stdout);
    }
    void message(const std::string& text) {
        if (width_) {
            std::fputs(("\r" + std::string(width_, ' ') + "\r").c_str(), stdout);
            std::fflush(stdout);
            width_ = 0;
        }
        std::cerr << text << '\n';
    }
    void finish() {
        if (width_) std::fputs("\n", stdout);
        width_ = 0;
    }

private:
    std::size_t width_ = 0;
};

// Saves finished downloads on its own thread so the network loop never waits for the disk.
class Writer {
public:
    struct Job {
        std::size_t index;
        fs::path target, legacy;
        std::string data;
    };

    explicit Writer(std::vector<Outcome>& outcomes) : outcomes_(outcomes), thread_([this] { run(); }) {}
    ~Writer() { close(); }

    void push(Job job) {
        std::unique_lock lock(mutex_);
        space_.wait(lock, [this] { return queue_.size() < WRITE_QUEUE_LIMIT; });
        queue_.push_back(std::move(job));
        ready_.notify_one();
    }

    void close() {
        {
            std::lock_guard lock(mutex_);
            if (closed_) return;
            closed_ = true;
        }
        ready_.notify_one();
        thread_.join();
    }

    // Errors since the last call, for the console (called from the network thread).
    std::vector<std::string> take_errors() {
        std::lock_guard lock(mutex_);
        return std::exchange(errors_, {});
    }

    std::size_t written() const { return written_.load(std::memory_order_relaxed); }

private:
    void run() {
        for (;;) {
            Job job;
            {
                std::unique_lock lock(mutex_);
                ready_.wait(lock, [this] { return closed_ || !queue_.empty(); });
                if (queue_.empty()) return;
                job = std::move(queue_.front());
                queue_.pop_front();
            }
            space_.notify_one();
            try {
                write_file_atomic(job.target, job.data);
                // EDOPro prefers expansions/pics over pics: drop an old copy there so it can't
                // hide the new image.
                std::error_code ec;
                fs::remove(job.legacy, ec);
                outcomes_[job.index] = Outcome::Ok;
                written_.fetch_add(1, std::memory_order_relaxed);
            } catch (const std::exception& e) {
                outcomes_[job.index] = Outcome::Failed;
                std::lock_guard lock(mutex_);
                errors_.push_back(e.what());
            }
        }
    }

    std::vector<Outcome>& outcomes_;
    std::mutex mutex_;
    std::condition_variable ready_, space_;
    std::deque<Job> queue_;
    std::vector<std::string> errors_;
    std::atomic<std::size_t> written_{0};
    bool closed_ = false;
    std::thread thread_;
};

struct Transfer {
    CURL* easy = nullptr;
    std::size_t index = 0;
    std::string body;
    char error[CURL_ERROR_SIZE] = {};
};

struct Retry {
    Clock::time_point at;
    std::size_t index;
    bool operator>(const Retry& o) const { return at > o.at; }
};

}  // namespace

void install_interrupt_handler() { std::signal(SIGINT, on_sigint); }
bool interrupted() { return g_interrupts != 0; }
void clear_interrupt() { g_interrupts = 0; }

Selection select_downloads(const Config& config, Tracker& tracker, const std::vector<DownloadItem>& items,
                           bool force) {
    Selection sel;
    // One directory listing per folder instead of a file check per card.
    const auto pics = list_image_ids(config.pics_path);
    const auto fields = list_image_ids(config.field_pics_path);
    const auto legacy = list_image_ids(config.legacy_pics_path);
    const auto legacy_fields = list_image_ids(config.legacy_field_path);

    // Pass 1 (cheap): decide per item; collect the files whose width must be read.
    struct Check {
        std::size_t item;
        fs::path file;
        ImageInfo info;
    };
    std::vector<Check> checks;
    std::unordered_set<uint64_t> seen;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        if (!seen.insert((uint64_t{item.is_field} << 32) | item.id).second) continue;  // duplicate
        if (config.is_protected(item.id)) {
            ++sel.protected_ids;
            continue;
        }
        if (force) {
            sel.to_download.push_back(item);
            continue;
        }
        if (tracker.is_recently_missing(item)) {
            ++sel.known_missing;
            continue;
        }
        // EDOPro shows expansions/pics first, so that copy decides what the player sees.
        const auto& main = item.is_field ? fields : pics;
        const auto& old = item.is_field ? legacy_fields : legacy;
        const fs::path& dir = old.count(item.id)    ? (item.is_field ? config.legacy_field_path : config.legacy_pics_path)
                              : main.count(item.id) ? (item.is_field ? config.field_pics_path : config.pics_path)
                                                    : fs::path();
        if (dir.empty()) sel.to_download.push_back(item);
        else checks.push_back({i, dir / (std::to_string(item.id) + ".jpg"), {}});
    }

    // Pass 2: read image headers on every core. The file decides, not the tracker: images can be
    // replaced or moved since the last run. EDOPro's own low-resolution images get replaced, and so do
    // AI upscales once YGOPRODeck has the real scan (a 404 writes nothing, so the upscale stays).
    parallel_for(checks.size(), [&](std::size_t k) { checks[k].info = image_info(checks[k].file); });
    for (const auto& c : checks) {
        if (c.info.width >= HD_MIN_WIDTH && !c.info.upscaled) {
            tracker.mark_downloaded(items[c.item]);
            ++sel.already_hd;
        } else {
            if (c.info.upscaled) ++sel.upscaled;
            sel.to_download.push_back(items[c.item]);
        }
    }
    return sel;
}

DownloadReport download_all(const Config& config, const std::vector<DownloadItem>& requested) {
    DownloadReport report;
    report.outcomes.assign(requested.size(), Outcome::Pending);
    const auto start = Clock::now();

    std::deque<std::size_t> pending;
    for (std::size_t i = 0; i < requested.size(); ++i) {
        if (config.is_protected(requested[i].id)) report.outcomes[i] = Outcome::Cancelled;  // never written
        else pending.push_back(i);
    }
    const std::size_t total = pending.size();
    if (total == 0) return report;
    config.setup_dirs();

    std::unique_ptr<CURLM, decltype(&curl_multi_cleanup)> multi(curl_multi_init(), curl_multi_cleanup);
    if (!multi) throw std::runtime_error("curl_multi_init failed");
    // HTTP/2 lets each connection carry many downloads at once. A handful of connections
    // spreads the load without opening one per image.
    const long connections = static_cast<long>(std::clamp<std::size_t>(config.concurrency / 12, 1, 8));
    curl_multi_setopt(multi.get(), CURLMOPT_MAX_HOST_CONNECTIONS, connections);
    curl_multi_setopt(multi.get(), CURLMOPT_PIPELINING, static_cast<long>(CURLPIPE_MULTIPLEX));

    const std::size_t slots = std::min(config.concurrency, total);
    std::vector<Transfer> pool(slots);
    std::vector<Transfer*> idle;
    for (auto& t : pool) {
        t.easy = curl_easy_init();
        if (!t.easy) throw std::runtime_error("curl_easy_init failed");
        http::apply_common_options(t.easy, false);
        curl_easy_setopt(t.easy, CURLOPT_WRITEFUNCTION, append_body);
        curl_easy_setopt(t.easy, CURLOPT_WRITEDATA, &t.body);
        curl_easy_setopt(t.easy, CURLOPT_PRIVATE, &t);
        curl_easy_setopt(t.easy, CURLOPT_ERRORBUFFER, t.error);
        idle.push_back(&t);
    }
    struct Cleanup {
        CURLM* multi;
        std::vector<Transfer>& pool;
        ~Cleanup() {
            for (auto& t : pool) {
                curl_multi_remove_handle(multi, t.easy);  // harmless if not added
                curl_easy_cleanup(t.easy);
            }
        }
    } cleanup{multi.get(), pool};

    std::vector<uint8_t> attempts(requested.size(), 0);
    std::priority_queue<Retry, std::vector<Retry>, std::greater<>> retries;
    Writer writer(report.outcomes);
    Console console;
    std::size_t in_flight = 0, finished = 0;
    auto last_draw = Clock::time_point{};

    // Request rate limit (token bucket). 0 = no limit until the server pushes back.
    double rate = config.rate;
    double tokens = 1;
    auto last_refill = Clock::now();
    auto paused_until = Clock::time_point{};

    auto start_transfer = [&](std::size_t index) {
        Transfer* t = idle.back();
        idle.pop_back();
        t->index = index;
        t->body.clear();
        t->body.reserve(192 * 1024);  // typical card image: 90-180 KB
        t->error[0] = '\0';
        const auto url = image_url(requested[index]);
        curl_easy_setopt(t->easy, CURLOPT_URL, url.c_str());
        curl_multi_add_handle(multi.get(), t->easy);
        ++attempts[index];
        ++in_flight;
    };

    auto fail = [&](std::size_t index, const std::string& why) {
        report.outcomes[index] = Outcome::Failed;
        ++finished;
        console.message("Failed " + std::to_string(requested[index].id) + ": " + why);
    };

    auto on_done = [&](Transfer* t, CURLcode res) {
        const std::size_t index = t->index;
        long status = 0;
        curl_easy_getinfo(t->easy, CURLINFO_RESPONSE_CODE, &status);
        curl_off_t retry_after = 0;
        curl_easy_getinfo(t->easy, CURLINFO_RETRY_AFTER, &retry_after);
        curl_multi_remove_handle(multi.get(), t->easy);
        idle.push_back(t);
        --in_flight;

        if (res == CURLE_OK && status == 200 && looks_like_image(t->body)) {
            report.bytes += t->body.size();
            const auto& item = requested[index];
            const auto legacy = (item.is_field ? config.legacy_field_path : config.legacy_pics_path) /
                                (std::to_string(item.id) + ".jpg");
            ++finished;
            writer.push({index, config.target_path(item), legacy, std::move(t->body)});
            t->body = std::string();
            return;
        }
        if (res == CURLE_OK && (status == 404 || status == 410)) {
            report.outcomes[index] = Outcome::NotFound;
            ++finished;
            return;
        }

        std::string why = res != CURLE_OK ? (t->error[0] ? std::string(t->error) : curl_easy_strerror(res))
                          : status == 200 ? "response is not an image"
                                          : "HTTP " + std::to_string(status);
        if (res == CURLE_OK && (status == 429 || status == 403)) {
            // The server is limiting us: pause, then continue at half the speed.
            const auto now = Clock::now();
            if (now >= paused_until) {
                const double pause = retry_after > 0 ? std::min<double>(static_cast<double>(retry_after), 300.0) : 30.0;
                paused_until = now + std::chrono::milliseconds(static_cast<long>(pause * 1000));
                rate = rate > 0 ? std::max(1.0, rate / 2) : 20.0;
                char msg[160];
                std::snprintf(msg, sizeof msg, "Server says slow down (HTTP %ld): pausing %.0f s, then %.0f requests/s.",
                              status, pause, rate);
                console.message(msg);
            }
        }
        // Certificate problems won't fix themselves by retrying.
        const bool tls_setup = res == CURLE_SSL_CACERT_BADFILE || res == CURLE_PEER_FAILED_VERIFICATION ||
                               res == CURLE_SSL_CERTPROBLEM || res == CURLE_UNSUPPORTED_PROTOCOL;
        const bool transient =
            (res != CURLE_OK && !tls_setup) || status == 200 || status == 403 || status == 408 || status == 429 || status >= 500;
        if (transient && attempts[index] < MAX_ATTEMPTS && !interrupted()) {
            // Exponential back-off (1 s, 2 s, 4 s), or what the server asks for (max 60 s).
            const double delay =
                retry_after > 0 ? std::min<double>(static_cast<double>(retry_after), 60.0) : 1 << (attempts[index] - 1);
            retries.push({Clock::now() + std::chrono::milliseconds(static_cast<long>(delay * 1000)), index});
            return;
        }
        fail(index, why);
    };

    while (finished < total) {
        if (interrupted()) break;

        const auto now = Clock::now();
        while (!retries.empty() && retries.top().at <= now) {
            pending.push_front(retries.top().index);
            retries.pop();
        }
        if (rate > 0) {
            tokens = std::min(std::max(rate, 1.0),
                              tokens + rate * std::chrono::duration<double>(now - last_refill).count());
        }
        last_refill = now;
        while (!idle.empty() && !pending.empty() && now >= paused_until && (rate <= 0 || tokens >= 1)) {
            start_transfer(pending.front());
            pending.pop_front();
            if (rate > 0) tokens -= 1;
        }

        int running = 0;
        if (curl_multi_perform(multi.get(), &running) != CURLM_OK) throw std::runtime_error("curl_multi_perform failed");
        int left = 0;
        while (CURLMsg* msg = curl_multi_info_read(multi.get(), &left)) {
            if (msg->msg != CURLMSG_DONE) continue;
            Transfer* t = nullptr;
            curl_easy_getinfo(msg->easy_handle, CURLINFO_PRIVATE, &t);
            on_done(t, msg->data.result);
        }
        for (auto& e : writer.take_errors()) console.message("Failed: " + e);

        if (now - last_draw > std::chrono::milliseconds(150) || finished == total) {
            last_draw = now;
            const double secs = std::chrono::duration<double>(now - start).count();
            const double rate = secs > 0 ? static_cast<double>(finished) / secs : 0;
            char line[160];
            std::snprintf(line, sizeof line, "Progress: %zu/%zu (%zu%%)  %.0f img/s  %.1f MB  ETA %s", finished, total,
                          finished * 100 / total, rate, static_cast<double>(report.bytes) / 1e6,
                          rate > 0 ? format_duration(static_cast<double>(total - finished) / rate).c_str() : "-");
            console.progress(line);
        }

        if (finished < total) {
            int timeout_ms = rate > 0 && !pending.empty() ? 10 : 200;
            if (in_flight == 0 && !retries.empty()) {
                const auto wait = std::chrono::duration_cast<std::chrono::milliseconds>(retries.top().at - Clock::now());
                timeout_ms = static_cast<int>(std::clamp<long long>(wait.count(), 0, 200));
            }
            curl_multi_poll(multi.get(), nullptr, 0, timeout_ms, nullptr);
        }
    }

    writer.close();
    for (auto& e : writer.take_errors()) console.message("Failed: " + e);
    console.finish();
    if (interrupted()) std::cout << "Stopped by Ctrl+C. Finished images are kept.\n";

    for (auto& o : report.outcomes) {
        switch (o) {
            case Outcome::Ok: ++report.ok; break;
            case Outcome::NotFound: ++report.not_found; break;
            case Outcome::Failed: ++report.failed; break;
            case Outcome::Pending: o = Outcome::Cancelled; [[fallthrough]];
            case Outcome::Cancelled: ++report.cancelled; break;
        }
    }
    report.seconds = std::chrono::duration<double>(Clock::now() - start).count();
    return report;
}

void record(Tracker& tracker, const std::vector<DownloadItem>& items, const DownloadReport& report,
            const std::unordered_set<uint32_t>* listed) {
    for (std::size_t i = 0; i < items.size(); ++i) {
        switch (report.outcomes[i]) {
            case Outcome::Ok: tracker.mark_downloaded(items[i]); break;
            case Outcome::NotFound:
                // YGOPRODeck's API lists this card, so a 404 is odd (server hiccup or block):
                // don't remember it, try again next run.
                if (listed && listed->count(items[i].id)) tracker.forget(items[i]);
                else tracker.mark_missing(items[i]);
                break;
            case Outcome::Failed: tracker.forget(items[i]); break;  // tried again next run
            default: break;
        }
    }
    tracker.save();
}

}  // namespace ucd
