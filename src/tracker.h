// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
// Remembers which images were downloaded and which YGOPRODeck doesn't have (HTTP 404).
// File: expansions/.hd_tracker.json, compatible with the older Rust/C++ downloaders
// ({"cards": [...], "fields": [...]}); the "missing" section is new.
#pragma once

#include <unordered_map>
#include <unordered_set>

#include "config.h"

namespace ucd {

class Tracker {
public:
    // YGOPRODeck adds art over time, so images it didn't have are asked for again after this long.
    static constexpr int64_t MISSING_RETRY_DAYS = 30;

    explicit Tracker(const Config& config);

    bool is_downloaded(const DownloadItem& item) const;
    // True if YGOPRODeck answered 404 for this image less than MISSING_RETRY_DAYS ago.
    bool is_recently_missing(const DownloadItem& item) const;

    void mark_downloaded(const DownloadItem& item);
    void mark_missing(const DownloadItem& item);
    void forget(const DownloadItem& item);

    void save() const;  // atomic write

private:
    std::unordered_set<uint32_t> cards_, fields_;
    std::unordered_map<uint32_t, int64_t> missing_cards_, missing_fields_;  // id -> day number
    fs::path path_;
};

int64_t today();  // days since 1970-01-01

}  // namespace ucd
