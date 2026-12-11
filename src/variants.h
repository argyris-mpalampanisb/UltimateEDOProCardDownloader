// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
// EDOPro's own card databases (.cdb): Rush Duel card IDs, and HD art for Anime / VG / Manga /
// Pre-Errata / reprint cards copied from the official card they are based on.
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "config.h"

namespace ucd {

struct CardRow {
    int64_t ot = 0;
    uint32_t alias = 0;
    int64_t type = 0;
    std::string name;
};

using CardDb = std::unordered_map<uint32_t, CardRow>;

// expansions/*.cdb and repositories/*/*.cdb, later files overriding earlier ones (sorted by path).
CardDb load_card_db(const Config& config);

// Rush Duel main prints (no alias, no tokens, not protected). YGOPRODeck's API lists no Rush
// cards, but its image server has art for many of them, so these are downloaded directly.
std::vector<uint32_t> rush_ids(const Config& config, const CardDb& db);

// Folders (inside pics/ and expansions/pics/) for a card's own pictures replaced by --variants-replace-own,
// and for copies moved aside by --restore-variants.
inline constexpr const char* VARIANT_ORIGINALS_DIR = "variant_originals";
inline constexpr const char* VARIANT_COPIES_DIR = "variant_copies";

struct VariantOptions {
    bool replace_own = false;  // also replace a card's own lower-res picture (saved to variant_originals/ first)
};

struct VariantReport {
    std::size_t copied = 0, by_alias = 0, by_name = 0;
    std::size_t kept_own = 0;   // cards that kept their own (lower-res) artwork
    std::size_t backed_up = 0;  // own pictures saved to variant_originals/ before being replaced
};

// For every card without HD art, copies HD art from (in order) its alias, a card with the same
// name, or a card with the same name minus a "(Anime)"/"(VG)"/... tag. Rush cards only take
// Rush art. Tokens and protected IDs are skipped; HD images are never replaced, and neither is
// a card's own lower-res picture (anime art, alternate art) unless options.replace_own is set.
// Each copy is logged in variant_art_log.csv next to the images.
VariantReport apply_variant_art(const Config& config, const CardDb& db, const VariantOptions& options = {});

struct RestoreReport {
    std::size_t restored = 0;     // originals put back from variant_originals/
    std::size_t moved_aside = 0;  // copies moved to variant_copies/ (EDOPro downloads the card's own art again)
};

// Undoes earlier variant copies: every picture byte-identical to the HD art it would be copied
// from gets its saved original back, or is moved aside when no original was saved.
RestoreReport restore_variant_originals(const Config& config, const CardDb& db);

}  // namespace ucd
