// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
// Paths inside the EDOPro folder and the protected custom card IDs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <filesystem>
#include <vector>

#include "util.h"

namespace ucd {

// Card IDs that belong to custom cards. Their images are never deleted by --clean and never
// overwritten by a download. 77711000-77713999 and 77715000-77719999: the author's custom sets (no
// official card uses these IDs; official cards sit right next to them, e.g. 77710579, 77714963 and
// 77723643, so 77714xxx is NOT protected by default).
inline constexpr IdRange DEFAULT_PROTECTED[] = {{77711000, 77713999}, {77715000, 77719999}};

// Optional list of more protected IDs, inside the EDOPro folder: one ID or range ("a-b") per line,
// commas allowed, "#" starts a comment. For custom art on official/anime IDs (e.g. HD remakes of
// anime cards) that must survive --clean, --force and variant copies.
inline constexpr const char* PROTECT_FILE = "expansions/protected_ids.txt";

// Images at least this wide are treated as HD (EDOPro's own images are 177 px wide;
// YGOPRODeck's are 813 px, Rush 421 px, Field art 624 px).
inline constexpr uint32_t HD_MIN_WIDTH = 400;

// JPEG comment (COM segment) that marks an AI-upscaled picture, e.g. "UCD-UPSCALED Real_HAT_GAN_sharper".
// Such a picture is wide enough to pass as HD, but the real scan is still fetched when YGOPRODeck
// has it; until then (404) the upscale stays. Upscalers add the tag; a downloaded scan drops it.
inline constexpr std::string_view UPSCALED_TAG = "UCD-UPSCALED";

struct DownloadItem {
    uint32_t id;
    bool is_field;
    bool operator==(const DownloadItem&) const = default;
};

class Config {
public:
    Config(fs::path edopro_path, std::size_t concurrency, const std::vector<IdRange>& extra_protected);

    fs::path edopro_path;
    fs::path pics_path;          // pics: EDOPro's main image folder; downloads go straight here
    fs::path field_pics_path;    // pics/field
    fs::path legacy_pics_path;   // expansions/pics: where older downloaders saved images
    fs::path legacy_field_path;  // expansions/pics/field
    fs::path tracker_file;      // expansions/.hd_tracker.json
    fs::path protect_file;      // expansions/protected_ids.txt (optional)
    std::size_t protect_file_ranges = 0;  // IDs/ranges read from protect_file
    std::size_t concurrency;
    double rate = 0;  // max image requests per second, 0 = unlimited (backs off on HTTP 403/429)
    std::vector<IdRange> protected_ranges;

    bool is_protected(uint32_t id) const;
    void setup_dirs() const;
    // Deletes the images in expansions/pics (EDOPro prefers them over pics/, so stale copies there
    // would hide fresh downloads), keeping protected ones. Returns {removed, kept}.
    std::pair<std::size_t, std::size_t> clear_legacy_pics() const;
    fs::path target_path(const DownloadItem& item) const;
    // Finds a deck by path, by name in deck/, or by name in expansions/decks/.
    std::optional<fs::path> find_deck(const std::string& name_or_path) const;

private:
    void load_protect_file();
    void wipe_dir(const fs::path& dir, std::size_t& removed, std::size_t& kept) const;
};

}  // namespace ucd
