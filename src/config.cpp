// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
#include "config.h"

#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace ucd {

Config::Config(fs::path path, std::size_t conc, const std::vector<IdRange>& extra_protected)
    : edopro_path(std::move(path)), concurrency(std::clamp<std::size_t>(conc, 1, 1000)) {
    // Note: members are built from the moved-into member, never from the moved-from argument.
    pics_path = edopro_path / "pics";
    field_pics_path = pics_path / "field";
    legacy_pics_path = edopro_path / "expansions" / "pics";
    legacy_field_path = legacy_pics_path / "field";
    tracker_file = edopro_path / "expansions" / ".hd_tracker.json";
    protected_ranges.assign(std::begin(DEFAULT_PROTECTED), std::end(DEFAULT_PROTECTED));
    protected_ranges.insert(protected_ranges.end(), extra_protected.begin(), extra_protected.end());
    protect_file = edopro_path / PROTECT_FILE;
    load_protect_file();
}

void Config::load_protect_file() {
    std::error_code ec;
    if (!fs::is_regular_file(protect_file, ec)) return;
    std::ifstream in(protect_file);
    if (!in) throw std::runtime_error("cannot read " + protect_file.string());
    std::string line;
    std::size_t lineno = 0;
    while (std::getline(in, line)) {
        ++lineno;
        std::string_view spec(line);
        if (const auto hash = spec.find('#'); hash != std::string_view::npos) spec = spec.substr(0, hash);
        try {
            for (const auto& r : parse_ranges(spec)) {
                protected_ranges.push_back(r);
                ++protect_file_ranges;
            }
        } catch (const std::invalid_argument& e) {
            throw std::runtime_error(protect_file.string() + ":" + std::to_string(lineno) + ": " + e.what());
        }
    }
}

bool Config::is_protected(uint32_t id) const {
    return std::any_of(protected_ranges.begin(), protected_ranges.end(),
                       [id](const IdRange& r) { return id >= r.first && id <= r.second; });
}

void Config::setup_dirs() const {
    fs::create_directories(pics_path);
    fs::create_directories(field_pics_path);
}

std::pair<std::size_t, std::size_t> Config::clear_legacy_pics() const {
    std::size_t removed = 0, kept = 0;
    std::error_code ec;
    if (fs::is_directory(legacy_pics_path, ec)) wipe_dir(legacy_pics_path, removed, kept);
    return {removed, kept};
}

void Config::wipe_dir(const fs::path& dir, std::size_t& removed, std::size_t& kept) const {
    std::vector<fs::path> entries;
    for (const auto& e : fs::directory_iterator(dir)) entries.push_back(e.path());
    for (const auto& p : entries) {
        if (fs::is_directory(p)) {
            wipe_dir(p, removed, kept);
            if (fs::is_empty(p)) fs::remove(p);
            continue;
        }
        const auto ext = to_lower_ascii(p.extension().string());
        if (ext != ".jpg" && ext != ".png") continue;  // leave logs and other files alone
        if (auto id = parse_id(p.stem().string()); id && is_protected(*id)) {
            ++kept;
            continue;
        }
        fs::remove(p);
        ++removed;
    }
}

fs::path Config::target_path(const DownloadItem& item) const {
    return (item.is_field ? field_pics_path : pics_path) / (std::to_string(item.id) + ".jpg");
}

std::optional<fs::path> Config::find_deck(const std::string& name_or_path) const {
    std::error_code ec;
    const fs::path given(name_or_path);
    if (fs::is_regular_file(given, ec)) return given;
    const std::string file = given.extension() == ".ydk" ? name_or_path : name_or_path + ".ydk";
    for (const auto& dir : {edopro_path / "deck", edopro_path / "expansions" / "decks"}) {
        if (fs::is_regular_file(dir / file, ec)) return dir / file;
    }
    return std::nullopt;
}

}  // namespace ucd
