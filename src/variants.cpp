// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
#include "variants.h"

#include <sqlite3.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <memory>
#include <stdexcept>
#include <unordered_set>

namespace ucd {

namespace {

constexpr int64_t TYPE_TOKEN = 0x4000;
constexpr int64_t SCOPE_RUSH = 0x200;

bool is_rush(const CardRow& c) { return (c.ot & SCOPE_RUSH) != 0; }

std::vector<fs::path> card_databases(const Config& config) {
    std::vector<fs::path> dbs;
    std::error_code ec;
    auto add_dir = [&](const fs::path& dir) {
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (to_lower_ascii(it->path().extension().string()) == ".cdb") dbs.push_back(it->path());
        }
        ec.clear();
    };
    add_dir(config.edopro_path / "expansions");
    for (fs::directory_iterator it(config.edopro_path / "repositories", ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_directory()) add_dir(it->path());
    }
    std::sort(dbs.begin(), dbs.end());
    return dbs;
}

void read_db(const fs::path& path, CardDb& cards) {
    sqlite3* raw = nullptr;
    const auto uri = path.string();
    if (sqlite3_open_v2(uri.c_str(), &raw, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        const std::string msg = raw ? sqlite3_errmsg(raw) : "out of memory";
        sqlite3_close(raw);
        throw std::runtime_error("cannot open " + uri + ": " + msg);
    }
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(raw, sqlite3_close);

    sqlite3_stmt* stmt_raw = nullptr;
    constexpr const char* sql = "SELECT d.id, d.ot, d.alias, d.type, t.name FROM datas d JOIN texts t ON d.id = t.id";
    if (sqlite3_prepare_v2(db.get(), sql, -1, &stmt_raw, nullptr) != SQLITE_OK) {
        throw std::runtime_error("cannot read " + uri + ": " + sqlite3_errmsg(db.get()));
    }
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt(stmt_raw, sqlite3_finalize);

    int rc;
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        const auto id = sqlite3_column_int64(stmt.get(), 0);
        if (id <= 0 || id > UINT32_MAX) continue;
        const auto alias = sqlite3_column_int64(stmt.get(), 2);
        const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 4));
        cards[static_cast<uint32_t>(id)] = CardRow{
            sqlite3_column_int64(stmt.get(), 1),
            alias > 0 && alias <= UINT32_MAX ? static_cast<uint32_t>(alias) : 0,
            sqlite3_column_int64(stmt.get(), 3),
            name ? name : "",
        };
    }
    if (rc != SQLITE_DONE) throw std::runtime_error("error reading " + uri + ": " + sqlite3_errmsg(db.get()));
}

}  // namespace

CardDb load_card_db(const Config& config) {
    CardDb cards;
    cards.reserve(40000);
    for (const auto& db : card_databases(config)) read_db(db, cards);
    return cards;
}

std::vector<uint32_t> rush_ids(const Config& config, const CardDb& db) {
    std::vector<uint32_t> ids;
    for (const auto& [id, c] : db) {
        if (is_rush(c) && c.alias == 0 && !(c.type & TYPE_TOKEN) && !config.is_protected(id)) ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

VariantReport apply_variant_art(const Config& config, const CardDb& cards) {
    // Folders checked for HD images, in EDOPro's priority order.
    const fs::path dirs[] = {config.legacy_pics_path, config.pics_path};
    const std::unordered_set<uint32_t> existing[] = {list_image_ids(dirs[0]), list_image_ids(dirs[1])};

    auto file_of = [](uint32_t id) { return std::to_string(id) + ".jpg"; };

    // HD image for every card that has one. Only headers of files that exist are read, on every core.
    struct Candidate {
        uint32_t id;
        fs::path paths[2];
        int hd_dir = -1;
    };
    std::vector<Candidate> candidates;
    for (const auto& kv : cards) {
        Candidate c{kv.first, {}, -1};
        bool any = false;
        for (int d = 0; d < 2; ++d) {
            if (existing[d].count(kv.first)) {
                c.paths[d] = dirs[d] / file_of(kv.first);
                any = true;
            }
        }
        if (any) candidates.push_back(std::move(c));
    }
    parallel_for(candidates.size(), [&](std::size_t i) {
        auto& c = candidates[i];
        for (int d = 0; d < 2; ++d) {
            if (!c.paths[d].empty() && image_width(c.paths[d]) >= HD_MIN_WIDTH) {
                c.hd_dir = d;
                return;
            }
        }
    });
    std::unordered_map<uint32_t, fs::path> hd;
    hd.reserve(candidates.size());
    for (auto& c : candidates) {
        if (c.hd_dir >= 0) hd.emplace(c.id, std::move(c.paths[c.hd_dir]));
    }

    // Card with HD art per (lowercase name, is Rush), preferring the main artwork (alias 0),
    // then the lowest ID (so the result doesn't depend on hash order).
    std::vector<uint32_t> hd_ids;
    hd_ids.reserve(hd.size());
    for (const auto& kv : hd) hd_ids.push_back(kv.first);
    std::sort(hd_ids.begin(), hd_ids.end());
    std::map<std::pair<std::string, bool>, uint32_t> by_name;
    for (const auto id : hd_ids) {
        const auto& card = cards.at(id);
        auto key = std::make_pair(to_lower_ascii(card.name), is_rush(card));
        const auto it = by_name.find(key);
        if (it == by_name.end()) by_name.emplace(std::move(key), id);
        else if (card.alias == 0 && cards.at(it->second).alias != 0) it->second = id;
    }

    std::vector<uint32_t> targets;
    targets.reserve(cards.size());
    for (const auto& kv : cards) targets.push_back(kv.first);
    std::sort(targets.begin(), targets.end());

    VariantReport report;
    std::map<fs::path, std::ofstream> logs;

    for (const auto id : targets) {
        const auto& card = cards.at(id);
        if (hd.count(id) || (card.type & TYPE_TOKEN) || config.is_protected(id)) continue;

        // Rush cards only take Rush art; everything else only takes OCG/TCG art.
        const bool rush = is_rush(card);
        const auto same_kind = [&](uint32_t src) {
            const auto it = cards.find(src);
            return it != cards.end() && is_rush(it->second) == rush;
        };
        const auto name = to_lower_ascii(card.name);
        uint32_t source = 0;
        bool by_alias = false;
        if (card.alias != 0 && hd.count(card.alias) && same_kind(card.alias)) {
            source = card.alias;
            by_alias = true;
        } else if (auto it = by_name.find({name, rush}); it != by_name.end()) {
            source = it->second;
        } else if (auto base = strip_suffix(name)) {
            if (auto it2 = by_name.find({std::string(*base), rush}); it2 != by_name.end()) source = it2->second;
        }
        if (source == 0 || source == id) continue;

        // Copy next to the source image, so the copy lives wherever the HD art lives.
        const auto& src = hd.at(source);
        const auto dir = src.parent_path();
        fs::copy_file(src, dir / file_of(id), fs::copy_options::overwrite_existing);

        auto log_it = logs.find(dir);
        if (log_it == logs.end()) {
            const auto log_path = dir / "variant_art_log.csv";
            const bool is_new = !fs::exists(log_path);
            log_it = logs.emplace(dir, std::ofstream(log_path, std::ios::app)).first;
            if (is_new) log_it->second << "card_id,copied_from,match,name\n";
        }
        std::string quoted;
        for (char c : card.name) {
            if (c == '"') quoted += '"';
            quoted += c;
        }
        log_it->second << id << ',' << source << ',' << (by_alias ? "alias" : "name") << ",\"" << quoted << "\"\n";

        ++report.copied;
        ++(by_alias ? report.by_alias : report.by_name);
    }
    return report;
}

}  // namespace ucd
