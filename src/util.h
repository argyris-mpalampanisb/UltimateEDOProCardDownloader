// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
// Small helpers shared by every module: string parsing and image header reading.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ucd {

namespace fs = std::filesystem;

using IdRange = std::pair<uint32_t, uint32_t>;  // inclusive

std::string_view trim(std::string_view s);
std::string to_lower_ascii(std::string_view s);

// Parses a decimal card ID ("12345678"). Rejects signs, spaces, overflow and 0.
std::optional<uint32_t> parse_id(std::string_view s);

// "123, 456,abc" -> {123, 456} (invalid entries are skipped)
std::vector<uint32_t> parse_id_list(std::string_view s);

// "77711000-77711999,88800001" -> inclusive ranges. Throws std::invalid_argument on bad input.
std::vector<IdRange> parse_ranges(std::string_view spec);

// "Dark Magician (Anime)" -> "Dark Magician". Empty if there is no trailing "(...)" tag.
std::optional<std::string_view> strip_suffix(std::string_view name);

// Header facts of a JPEG or PNG file, read without decoding. width = 0 if unreadable.
struct ImageInfo {
    uint32_t width = 0;
    bool upscaled = false;  // JPEG comment starting with UPSCALED_TAG before the frame header
};
ImageInfo image_info(const fs::path& path);

// Width in pixels of a JPEG or PNG file, read from its header only. 0 if unreadable.
inline uint32_t image_width(const fs::path& path) { return image_info(path).width; }

// Runs fn(0..count-1) on all CPU cores (disk-bound header reads profit a lot on SSDs).
void parallel_for(std::size_t count, const std::function<void(std::size_t)>& fn);

// True if the bytes start like a JPEG or PNG file.
bool looks_like_image(std::string_view data);

// IDs of every "<id>.jpg" / "<id>.png" file directly inside dir (empty if the folder is missing).
std::unordered_set<uint32_t> list_image_ids(const fs::path& dir);

// Writes data to "<path>.part" and renames it over path, so a crash never leaves half a file.
void write_file_atomic(const fs::path& path, std::string_view data);

}  // namespace ucd
