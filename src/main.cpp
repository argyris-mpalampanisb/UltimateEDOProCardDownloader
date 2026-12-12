// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
// EDOPro Ultimate Card Downloader: HD card art from YGOPRODeck for EDOPro (Project Ignis).
#include <CLI11.hpp>

#include <future>
#include <iostream>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "api.h"
#include "config.h"
#include "downloader.h"
#include "http.h"
#include "tracker.h"
#include "variants.h"

#ifndef UCD_VERSION
#define UCD_VERSION "dev"
#endif

using namespace ucd;

namespace {

struct Session {
    Config& config;
    Tracker& tracker;
    bool force;
    std::optional<CardDb> db;  // loaded on first use
    VariantOptions variant_options{};

    const CardDb& card_db() {
        if (!db) db = load_card_db(config);
        return *db;
    }
};

struct Collected {
    std::vector<DownloadItem> items;
    std::unordered_set<uint32_t> listed;  // IDs YGOPRODeck's API knows
};

// All OCG/TCG card art, Field Spell art and/or Rush Duel art. The card list download and the
// local database read run at the same time.
Collected collect(Session& s, bool cards, bool fields) {
    auto api_lists = std::async(std::launch::async, api::fetch_all);
    std::vector<uint32_t> rush;
    if (cards) {
        try {
            rush = rush_ids(s.config, s.card_db());
            std::cout << "Rush Duel: " << rush.size() << " cards found in EDOPro's databases.\n";
        } catch (const std::exception& e) {
            std::cerr << "Warning: skipping Rush Duel images (" << e.what() << ")\n";
        }
    }
    const auto lists = api_lists.get();
    Collected c;
    c.listed.insert(lists.cards.begin(), lists.cards.end());
    if (cards) {
        for (const auto id : lists.cards) c.items.push_back({id, false});
        for (const auto id : rush) c.items.push_back({id, false});
    }
    if (fields) {
        for (const auto id : lists.fields) c.items.push_back({id, true});
    }
    std::cout << "YGOPRODeck: " << lists.cards.size() << " card images, " << lists.fields.size()
              << " Field Spell images.\n";
    return c;
}

void run_variants(Session& s) {
    std::cout << "Copying official HD art to Anime/VG/reprint variants without a picture...\n";
    try {
        const auto r = apply_variant_art(s.config, s.card_db(), s.variant_options);
        std::cout << "Variant art: " << r.copied << " images copied (" << r.by_alias << " by alias, " << r.by_name
                  << " by name)";
        if (r.kept_own) std::cout << ", " << r.kept_own << " cards kept their own artwork";
        if (r.backed_up) std::cout << ", " << r.backed_up << " own pictures saved to " << VARIANT_ORIGINALS_DIR << "/";
        std::cout << ".\n";
    } catch (const std::exception& e) {
        std::cerr << "Variant art failed: " << e.what() << "\n";
    }
}

void run_restore(Session& s) {
    std::cout << "Undoing earlier variant-art copies...\n";
    try {
        const auto r = restore_variant_originals(s.config, s.card_db());
        std::cout << "Restored " << r.restored << " original pictures; " << r.moved_aside << " copies moved to "
                  << VARIANT_COPIES_DIR << "/ (EDOPro downloads those cards' own art again).\n";
    } catch (const std::exception& e) {
        std::cerr << "Restore failed: " << e.what() << "\n";
    }
}

// Selects, downloads and records. Returns false if Ctrl+C stopped it.
bool download(Session& s, const std::vector<DownloadItem>& items, bool force,
              const std::unordered_set<uint32_t>* listed = nullptr) {
    const auto sel = select_downloads(s.config, s.tracker, items, force);
    std::cout << sel.to_download.size() << " images to download";
    if (sel.upscaled) std::cout << " (" << sel.upscaled << " are AI upscales: replaced only if the real scan exists)";
    if (sel.already_hd) std::cout << ", " << sel.already_hd << " already in HD";
    if (sel.known_missing) std::cout << ", " << sel.known_missing << " not on YGOPRODeck (checked again later)";
    if (sel.protected_ids) std::cout << ", " << sel.protected_ids << " protected custom cards skipped";
    std::cout << ".\n";
    if (sel.to_download.empty()) {
        s.tracker.save();
        std::cout << "Everything is up to date!\n";
        return true;
    }

    clear_interrupt();
    const auto r = download_all(s.config, sel.to_download);
    record(s.tracker, sel.to_download, r, listed);

    std::printf("Done in %.1f s: %zu downloaded (%.1f MB)", r.seconds, r.ok, static_cast<double>(r.bytes) / 1e6);
    if (r.not_found) std::printf(", %zu not on YGOPRODeck", r.not_found);
    if (r.failed) std::printf(", %zu failed (retried next run)", r.failed);
    if (r.cancelled) std::printf(", %zu not started", r.cancelled);
    std::printf(".\n");
    std::fflush(stdout);
    return !interrupted();
}

void download_everything(Session& s, bool cards, bool fields, bool force, bool variants) {
    const auto c = collect(s, cards, fields);
    if (download(s, c.items, force, &c.listed) && variants) run_variants(s);
}

void clean(Session& s) {
    const auto [removed, kept] = s.config.clear_legacy_pics();
    if (removed || kept) {
        std::cout << "expansions/pics: " << removed << " old images removed, " << kept << " protected kept.\n";
    }
    std::cout << "Re-downloading every image into " << s.config.pics_path.string()
              << " (protected custom cards are kept).\n";
    download_everything(s, true, true, true, true);
}

std::vector<DownloadItem> to_items(const std::vector<uint32_t>& ids) {
    std::vector<DownloadItem> items;
    for (const auto id : ids) items.push_back({id, false});
    return items;
}

void print_help() {
    std::cout << "Commands:\n"
                 "  /allcards       all card art (OCG/TCG + Rush Duel), then variant art\n"
                 "  /allfields      all Field Spell art\n"
                 "  /deck <name>    the cards of a deck (deck/<name>.ydk, or a path)\n"
                 "  /ids <1,2,3>    specific card IDs\n"
                 "  /variants       copy HD art to Anime/VG/reprint variants without a picture\n"
                 "  /restorevariants undo earlier variant copies (bring back their own art)\n"
                 "  /clean          re-download everything, replacing old images\n"
                 "  /help, /quit\n"
                 "  anything else   search card names (e.g. \"blue-eyes\")\n";
}

void interactive(Session& s) {
    std::cout << "=== EDOPro Ultimate Card Downloader " << UCD_VERSION << " ===\n"
              << "Images go to " << s.config.pics_path.string() << "\n";
    print_help();
    std::string line;
    for (;;) {
        std::cout << "\n> " << std::flush;
        if (!std::getline(std::cin, line)) break;
        const std::string input(trim(line));
        if (input.empty()) continue;
        if (input == "/quit" || input == "/exit") break;
        try {
            if (input == "/help") print_help();
            else if (input == "/clean") clean(s);
            else if (input == "/variants") run_variants(s);
            else if (input == "/restorevariants") run_restore(s);
            else if (input == "/allcards") download_everything(s, true, false, s.force, true);
            else if (input == "/allfields") download_everything(s, false, true, s.force, false);
            else if (input.rfind("/deck ", 0) == 0) {
                const std::string name(trim(input.substr(6)));
                if (auto path = s.config.find_deck(name)) download(s, api::parse_deck(*path), s.force);
                else std::cerr << "Deck not found: " << name << " (looked in deck/ and expansions/decks/)\n";
            } else if (input.rfind("/ids ", 0) == 0) {
                const auto items = to_items(parse_id_list(input.substr(5)));
                if (items.empty()) std::cout << "No valid IDs.\n";
                else download(s, items, s.force);
            } else if (input.front() == '/') {
                std::cout << "Unknown command. Type /help.\n";
            } else {
                const auto items = api::search(input);
                if (items.empty()) std::cout << "No cards found.\n";
                else download(s, items, s.force);
            }
        } catch (const std::exception& e) {
            std::cerr << "Error: " << e.what() << "\n";
        }
    }
    std::cout << "Bye!\n";
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{"EDOPro Ultimate Card Downloader " UCD_VERSION
                 ": HD card art from YGOPRODeck, saved straight into EDOPro's pics folder.\n"
                 "Run with no options for interactive mode.\n"
                 "Copyright (C) 2026 Argyris Mpalampanis. License GPLv3+: <https://gnu.org/licenses/gpl.html>.\n"
                 "This is free software, and comes with ABSOLUTELY NO WARRANTY."};
    std::string edopro_path = ".";
    bool all_cards = false, all_fields = false, force = false, do_clean = false, variants = false;
    bool replace_own = false, restore_variants = false;
    std::size_t concurrency = 100;
    double rate = 0;
    std::string deck, ids, protect;

    app.add_option("-e,--edopro-path", edopro_path, "EDOPro root folder")->capture_default_str();
    app.add_flag("-a,--all-cards", all_cards, "Download all card art (OCG/TCG + Rush Duel), then variant art");
    app.add_flag("--all-fields", all_fields, "Download all Field Spell art");
    app.add_flag("-f,--force", force, "Download again even if an HD image is already there");
    app.add_flag("--clean", do_clean, "Re-download everything, replacing old images (protected cards are kept)");
    app.add_option("-c,--concurrency", concurrency, "Downloads in flight at once (1-1000)")->capture_default_str();
    app.add_option("-r,--rate", rate, "Max image requests per second (0 = unlimited; slows down by itself on HTTP 429/403)")
        ->capture_default_str()
        ->check(CLI::NonNegativeNumber);
    app.add_option("-d,--deck", deck, "Deck to download: a .ydk path, or a name in deck/");
    app.add_option("-i,--ids", ids, "Card IDs to download, comma-separated");
    app.add_option("-p,--protect", protect,
                   "More custom card IDs/ranges to never overwrite, e.g. \"88800000-88800999,12345678\" "
                   "(77711000-77713999, 77715000-77719999 and the IDs in expansions/protected_ids.txt are always protected)");
    app.add_flag("--variants", variants,
                 "Copy official HD art to Anime/VG/Pre-Errata/reprint variants that have no picture of their own");
    app.add_flag("--variants-replace-own", replace_own,
                 "Variant art also replaces a card's own lower-res picture (saved to variant_originals/ first)");
    app.add_flag("--restore-variants", restore_variants,
                 "Undo earlier variant copies: put saved originals back, move other copies to variant_copies/");
    app.set_version_flag("-V,--version", UCD_VERSION);
    CLI11_PARSE(app, argc, argv);

    try {
        std::vector<IdRange> extra;
        if (!protect.empty()) extra = parse_ranges(protect);
        Config config(edopro_path, concurrency, extra);
        config.rate = rate;

        http::GlobalInit curl_init;
        http::init_tls(config.edopro_path);
        install_interrupt_handler();

        Tracker tracker(config);
        Session s{config, tracker, force, std::nullopt};

        s.variant_options.replace_own = replace_own;
        if (restore_variants) {
            run_restore(s);
            return 0;
        }
        if (do_clean) {
            clean(s);
            return 0;
        }
        const bool any_download = all_cards || all_fields || !deck.empty() || !ids.empty();
        if (!any_download && !variants) {
            interactive(s);
            return 0;
        }
        if (all_cards || all_fields) {
            download_everything(s, all_cards, all_fields, force, all_cards || variants);
        } else if (any_download) {
            std::vector<DownloadItem> items;
            if (!deck.empty()) {
                const auto path = config.find_deck(deck);
                if (!path) throw std::runtime_error("deck not found: " + deck);
                items = api::parse_deck(*path);
            }
            for (const auto& item : to_items(parse_id_list(ids))) items.push_back(item);
            if (download(s, items, force) && variants) run_variants(s);
        } else {
            run_variants(s);
        }
        return interrupted() ? 130 : 0;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
