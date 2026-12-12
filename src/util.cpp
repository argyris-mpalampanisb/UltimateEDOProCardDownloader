// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
#include "util.h"
#include "config.h"  // UPSCALED_TAG

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <thread>
#include <fstream>
#include <stdexcept>
#include <system_error>

namespace ucd {

std::string_view trim(std::string_view s) {
    constexpr std::string_view ws = " \t\r\n\v\f";
    const auto start = s.find_first_not_of(ws);
    if (start == std::string_view::npos) return {};
    const auto end = s.find_last_not_of(ws);
    return s.substr(start, end - start + 1);
}

std::string to_lower_ascii(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::optional<uint32_t> parse_id(std::string_view s) {
    s = trim(s);
    if (s.empty() || s.front() < '0' || s.front() > '9') return std::nullopt;
    uint32_t value = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc{} || ptr != s.data() + s.size() || value == 0) return std::nullopt;
    return value;
}

std::vector<uint32_t> parse_id_list(std::string_view s) {
    std::vector<uint32_t> ids;
    while (!s.empty()) {
        const auto comma = s.find(',');
        if (auto id = parse_id(s.substr(0, comma))) ids.push_back(*id);
        if (comma == std::string_view::npos) break;
        s.remove_prefix(comma + 1);
    }
    return ids;
}

std::vector<IdRange> parse_ranges(std::string_view spec) {
    std::vector<IdRange> ranges;
    while (!spec.empty()) {
        const auto comma = spec.find(',');
        const auto part = trim(spec.substr(0, comma));
        if (!part.empty()) {
            const auto dash = part.find('-');
            const auto lo = parse_id(part.substr(0, dash));
            const auto hi = dash == std::string_view::npos ? lo : parse_id(part.substr(dash + 1));
            if (!lo || !hi) throw std::invalid_argument("invalid ID or range '" + std::string(part) + "'");
            if (*lo > *hi) {
                throw std::invalid_argument("invalid range '" + std::string(part) + "': start is greater than end");
            }
            ranges.emplace_back(*lo, *hi);
        }
        if (comma == std::string_view::npos) break;
        spec.remove_prefix(comma + 1);
    }
    return ranges;
}

std::optional<std::string_view> strip_suffix(std::string_view name) {
    name = trim(name);
    if (name.empty() || name.back() != ')') return std::nullopt;
    const auto open = name.rfind('(');
    if (open == std::string_view::npos) return std::nullopt;
    const auto inner = name.substr(open + 1, name.size() - open - 2);
    if (inner.find_first_of("()") != std::string_view::npos) return std::nullopt;
    const auto base = trim(name.substr(0, open));
    if (base.empty()) return std::nullopt;
    return base;
}

ImageInfo image_info(const fs::path& path) {
    ImageInfo info;
    // C stdio is much lighter than std::ifstream for tens of thousands of tiny reads.
#ifdef _WIN32
    std::FILE* f = _wfopen(path.c_str(), L"rb");
#else
    std::FILE* f = std::fopen(path.c_str(), "rb");
#endif
    if (!f) return info;
    struct Closer { std::FILE* f; ~Closer() { std::fclose(f); } } closer{f};

    // One read covers the header of almost every JPEG; longer EXIF blocks fall back to seeking.
    unsigned char buf[4096];
    const std::size_t n = std::fread(buf, 1, sizeof buf, f);
    if (n < 24) return info;
    if (buf[0] == 0x89 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G') {
        info.width = (uint32_t{buf[16]} << 24) | (uint32_t{buf[17]} << 16) | (uint32_t{buf[18]} << 8) | buf[19];
        return info;
    }
    if (buf[0] != 0xFF || buf[1] != 0xD8) return info;

    // Reads len bytes at pos, from the buffer when possible.
    const auto read_at = [&](long pos, unsigned char* out, std::size_t len) {
        if (pos + static_cast<long>(len) <= static_cast<long>(n)) {
            std::memcpy(out, buf + pos, len);
            return true;
        }
        return std::fseek(f, pos, SEEK_SET) == 0 && std::fread(out, 1, len, f) == len;
    };

    // Walk the JPEG segments up to the frame header (SOF0/1/2) without reading image data.
    long pos = 2;
    for (int i = 0; i < 64; ++i) {
        unsigned char seg[9];
        if (!read_at(pos, seg, 9) || seg[0] != 0xFF) return info;
        if (seg[1] == 0xC0 || seg[1] == 0xC1 || seg[1] == 0xC2) {
            info.width = (uint32_t{seg[7]} << 8) | seg[8];
            return info;
        }
        const long len = (long{seg[2]} << 8) | seg[3];
        if (seg[1] == 0xFE && len - 2 >= static_cast<long>(UPSCALED_TAG.size())) {  // COM: comment
            unsigned char text[UPSCALED_TAG.size()];
            if (read_at(pos + 4, text, sizeof text) &&
                std::string_view(reinterpret_cast<const char*>(text), sizeof text) == UPSCALED_TAG) {
                info.upscaled = true;
            }
        }
        pos += 2 + len;
    }
    return info;
}

void parallel_for(std::size_t count, const std::function<void(std::size_t)>& fn) {
    const std::size_t threads = std::min<std::size_t>(std::max(1u, std::thread::hardware_concurrency()), 16);
    if (count < 256 || threads == 1) {
        for (std::size_t i = 0; i < count; ++i) fn(i);
        return;
    }
    std::atomic<std::size_t> next{0};
    auto work = [&] {
        for (std::size_t i; (i = next.fetch_add(64)) < count;) {
            for (std::size_t j = i; j < std::min(i + 64, count); ++j) fn(j);
        }
    };
    std::vector<std::thread> pool;
    for (std::size_t t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (auto& t : pool) t.join();
}

bool looks_like_image(std::string_view d) {
    if (d.size() >= 3 && static_cast<unsigned char>(d[0]) == 0xFF && static_cast<unsigned char>(d[1]) == 0xD8 &&
        static_cast<unsigned char>(d[2]) == 0xFF) {
        return true;
    }
    return d.size() >= 8 && d.substr(0, 8) == std::string_view("\x89PNG\r\n\x1a\n", 8);
}

std::unordered_set<uint32_t> list_image_ids(const fs::path& dir) {
    std::unordered_set<uint32_t> ids;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const auto& p = it->path();
        const auto ext = to_lower_ascii(p.extension().string());
        if (ext != ".jpg" && ext != ".png") continue;
        if (auto id = parse_id(p.stem().string())) ids.insert(*id);
    }
    return ids;
}

void write_file_atomic(const fs::path& path, std::string_view data) {
    fs::path part = path;
    part += ".part";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("cannot write " + part.string());
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.close();
        if (!out) {
            std::error_code ec;
            fs::remove(part, ec);
            throw std::runtime_error("write failed: " + part.string());
        }
    }
    std::error_code ec;
    fs::rename(part, path, ec);  // replaces the old file on every platform
    if (ec) {
        fs::remove(part, ec);
        throw std::runtime_error("cannot replace " + path.string());
    }
}

}  // namespace ucd
