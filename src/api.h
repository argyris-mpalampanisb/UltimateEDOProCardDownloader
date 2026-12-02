// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
// YGOPRODeck card lists and .ydk deck parsing.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "config.h"

namespace ucd::api {

struct CardLists {
    std::vector<uint32_t> cards;   // every image ID (one card can have several artworks)
    std::vector<uint32_t> fields;  // image IDs of Field Spells (cropped art)
};

// One request for the full card list (gzip, ~3 MB). Field Spells are picked out of the same
// response, so no second request is needed. YGOPRODeck lists no Rush Duel cards.
CardLists fetch_all();

// Parses a full API response (exposed for tests).
CardLists parse_card_list(std::string_view json);

// Cards whose name contains the text (YGOPRODeck "fname" search).
std::vector<DownloadItem> search(const std::string& name);

std::vector<DownloadItem> parse_deck(const fs::path& path);

}  // namespace ucd::api
