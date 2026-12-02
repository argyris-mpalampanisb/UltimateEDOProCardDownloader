// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
#include "api.h"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

#include "http.h"

namespace ucd::api {

namespace {

constexpr const char* API_BASE = "https://db.ygoprodeck.com/api/v7/cardinfo.php";

void sort_unique(std::vector<uint32_t>& v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
}

}  // namespace

CardLists parse_card_list(std::string_view text) {
    const auto j = nlohmann::json::parse(text);
    CardLists out;
    const auto data = j.find("data");
    if (data == j.end() || !data->is_array()) {
        if (auto err = j.find("error"); err != j.end() && err->is_string()) {
            throw std::runtime_error("YGOPRODeck: " + err->get<std::string>());
        }
        return out;
    }
    out.cards.reserve(data->size() + data->size() / 16);
    for (const auto& card : *data) {
        const auto images = card.find("card_images");
        if (images == card.end() || !images->is_array()) continue;
        const bool field = card.value("type", "") == "Spell Card" && card.value("race", "") == "Field";
        for (const auto& img : *images) {
            const auto id_it = img.find("id");
            if (id_it == img.end() || !id_it->is_number_unsigned()) continue;
            const auto id = id_it->get<uint64_t>();
            if (id == 0 || id > UINT32_MAX) continue;
            out.cards.push_back(static_cast<uint32_t>(id));
            if (field) out.fields.push_back(static_cast<uint32_t>(id));
        }
    }
    sort_unique(out.cards);
    sort_unique(out.fields);
    return out;
}

CardLists fetch_all() {
    try {
        return parse_card_list(http::get(API_BASE));
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("failed to fetch the card list: ") + e.what());
    }
}

std::vector<DownloadItem> search(const std::string& name) {
    std::string body;
    try {
        body = http::get(std::string(API_BASE) + "?fname=" + http::url_encode(name));
    } catch (const std::exception& e) {
        // YGOPRODeck answers 400 when nothing matches
        if (std::string_view(e.what()) == "HTTP 400") return {};
        throw;
    }
    std::vector<DownloadItem> items;
    for (const auto id : parse_card_list(body).cards) items.push_back({id, false});
    return items;
}

std::vector<DownloadItem> parse_deck(const fs::path& path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("failed to read deck file: " + path.string());
    std::vector<DownloadItem> items;
    std::string line;
    while (std::getline(file, line)) {
        const auto t = trim(line);
        if (t.empty() || t.front() == '#' || t.front() == '!') continue;
        const auto token = t.substr(0, t.find_first_of(" \t"));
        if (auto id = parse_id(token)) {
            const DownloadItem item{*id, false};
            if (std::find(items.begin(), items.end(), item) == items.end()) items.push_back(item);
        }
    }
    return items;
}

}  // namespace ucd::api
