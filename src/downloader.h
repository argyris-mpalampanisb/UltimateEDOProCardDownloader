// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
// Concurrent image downloads: one libcurl multi handle (HTTP/2 multiplexing over a few
// connections, no thread per image) plus one writer thread for the disk.
#pragma once

#include <cstdint>
#include <vector>

#include "config.h"
#include "tracker.h"

namespace ucd {

enum class Outcome : uint8_t { Pending, Ok, NotFound, Failed, Cancelled };

struct DownloadReport {
    std::size_t ok = 0, not_found = 0, failed = 0, cancelled = 0;
    uint64_t bytes = 0;
    double seconds = 0;
    std::vector<Outcome> outcomes;  // one per requested item, same order
};

struct Selection {
    std::vector<DownloadItem> to_download;
    std::size_t already_hd = 0;     // HD image already on disk
    std::size_t upscaled = 0;       // AI upscales (UPSCALED_TAG) queued to look for the real scan
    std::size_t known_missing = 0;  // YGOPRODeck had no image recently
    std::size_t protected_ids = 0;  // custom cards, never touched
};

// Picks what needs downloading. An image is skipped when an HD copy is already in pics/
// (or expansions/pics/); EDOPro's own low-resolution images are replaced. AI upscales (UPSCALED_TAG)
// are queued too: the real scan replaces them, a 404 leaves them alone.
Selection select_downloads(const Config& config, Tracker& tracker, const std::vector<DownloadItem>& items,
                           bool force);

// Downloads into pics/ and pics/field/, replacing old files. Protected IDs are never written.
DownloadReport download_all(const Config& config, const std::vector<DownloadItem>& items);

// Records each outcome in the tracker and saves it. Successes are remembered; 404s are
// remembered for Tracker::MISSING_RETRY_DAYS unless the ID is in `listed` (cards YGOPRODeck's
// API knows about), whose 404s are retried next run. Failures are always retried.
void record(Tracker& tracker, const std::vector<DownloadItem>& items, const DownloadReport& report,
            const std::unordered_set<uint32_t>* listed = nullptr);

// Ctrl+C: the first press stops cleanly (finished images are kept and tracked), the second quits.
void install_interrupt_handler();
bool interrupted();
void clear_interrupt();

}  // namespace ucd
