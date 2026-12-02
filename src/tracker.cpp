// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
#include "tracker.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

namespace ucd {

using nlohmann::json;

int64_t today() {
    using namespace std::chrono;
    return duration_cast<hours>(system_clock::now().time_since_epoch()).count() / 24;
}

namespace {

void read_ids(const json& j, const char* key, std::unordered_set<uint32_t>& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array()) return;
    for (const auto& v : *it) {
        if (v.is_number_unsigned() && v.get<uint64_t>() <= UINT32_MAX) out.insert(v.get<uint32_t>());
    }
}

void read_missing(const json& j, const char* key, std::unordered_map<uint32_t, int64_t>& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_object()) return;
    for (const auto& [k, v] : it->items()) {
        if (auto id = parse_id(k); id && v.is_number_integer()) out[*id] = v.get<int64_t>();
    }
}

json sorted_array(const std::unordered_set<uint32_t>& s) {
    std::vector<uint32_t> v(s.begin(), s.end());
    std::sort(v.begin(), v.end());
    return json(v);
}

json sorted_object(const std::unordered_map<uint32_t, int64_t>& m) {
    json o = json::object();  // nlohmann's object is a std::map: keys come out sorted
    for (const auto& [id, day] : m) o[std::to_string(id)] = day;
    return o;
}

}  // namespace

Tracker::Tracker(const Config& config) : path_(config.tracker_file) {
    std::ifstream file(path_);
    if (!file) return;
    try {
        const json j = json::parse(file);
        read_ids(j, "cards", cards_);
        read_ids(j, "fields", fields_);
        if (const auto m = j.find("missing"); m != j.end() && m->is_object()) {
            read_missing(*m, "cards", missing_cards_);
            read_missing(*m, "fields", missing_fields_);
        }
    } catch (const std::exception& e) {
        std::cerr << "Warning: " << path_.string() << " is unreadable (" << e.what() << "); starting a new one.\n";
    }
}

bool Tracker::is_downloaded(const DownloadItem& item) const {
    return (item.is_field ? fields_ : cards_).count(item.id) != 0;
}

bool Tracker::is_recently_missing(const DownloadItem& item) const {
    const auto& m = item.is_field ? missing_fields_ : missing_cards_;
    const auto it = m.find(item.id);
    return it != m.end() && today() - it->second < MISSING_RETRY_DAYS;
}

void Tracker::mark_downloaded(const DownloadItem& item) {
    (item.is_field ? fields_ : cards_).insert(item.id);
    (item.is_field ? missing_fields_ : missing_cards_).erase(item.id);
}

void Tracker::mark_missing(const DownloadItem& item) {
    (item.is_field ? fields_ : cards_).erase(item.id);
    (item.is_field ? missing_fields_ : missing_cards_)[item.id] = today();
}

void Tracker::forget(const DownloadItem& item) {
    (item.is_field ? fields_ : cards_).erase(item.id);
    (item.is_field ? missing_fields_ : missing_cards_).erase(item.id);
}

void Tracker::save() const {
    json j;
    j["cards"] = sorted_array(cards_);
    j["fields"] = sorted_array(fields_);
    j["missing"] = {{"cards", sorted_object(missing_cards_)}, {"fields", sorted_object(missing_fields_)}};
    fs::create_directories(path_.parent_path());
    write_file_atomic(path_, j.dump(1) + "\n");
}

}  // namespace ucd
