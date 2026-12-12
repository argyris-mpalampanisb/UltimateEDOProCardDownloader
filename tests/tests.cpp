// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
// Unit tests for the offline parts (no network). Run with `ctest` or ./ucd_tests.
#include <cstdio>
#include <fstream>
#include <string>

#include "api.h"
#include "config.h"
#include "downloader.h"
#include "tracker.h"
#include "util.h"
#include "variants.h"

#include <sqlite3.h>

using namespace ucd;

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

static void test_strings() {
    CHECK(strip_suffix("Dark Magician (Anime)") == std::string_view("Dark Magician"));
    CHECK(strip_suffix("Puppet Ritual (VG) ") == std::string_view("Puppet Ritual"));
    CHECK(!strip_suffix("Dark Magician"));
    CHECK(!strip_suffix("(Anime)"));
    CHECK(!strip_suffix("A (b (c))"));

    CHECK(parse_id("89631139") == 89631139u);
    CHECK(!parse_id("0"));
    CHECK(!parse_id("-5"));
    CHECK(!parse_id("12a"));
    CHECK(!parse_id("99999999999"));
    CHECK((parse_id_list(" 1, 2,x,,3 ") == std::vector<uint32_t>{1, 2, 3}));

    const auto r = parse_ranges("77711000-77711999, 5");
    CHECK(r.size() == 2 && r[0] == IdRange(77711000, 77711999) && r[1] == IdRange(5, 5));
    bool threw = false;
    try { parse_ranges("9-1"); } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw);
}

static void test_card_list() {
    const auto lists = api::parse_card_list(R"({"data":[
        {"name":"A","type":"Spell Card","race":"Field","card_images":[{"id":10},{"id":11}]},
        {"name":"B","type":"Spell Card","race":"Normal","card_images":[{"id":20}]},
        {"name":"C","type":"Effect Monster","race":"Field","card_images":[{"id":30},{"id":10}]}]})");
    CHECK((lists.cards == std::vector<uint32_t>{10, 11, 20, 30}));
    CHECK((lists.fields == std::vector<uint32_t>{10, 11}));
}

static void test_files(const fs::path& tmp) {
    const fs::path root = tmp / "edopro";
    fs::remove_all(root);
    Config config(root, 100, {{500, 600}});
    CHECK(config.is_protected(77711001) && config.is_protected(77713016) && config.is_protected(550));
    CHECK(!config.is_protected(77714963) && !config.is_protected(77710579));  // official cards
    CHECK(config.target_path({123, false}) == root / "pics" / "123.jpg");
    CHECK(config.target_path({123, true}) == root / "pics" / "field" / "123.jpg");

    // PNG header with width 813
    fs::create_directories(config.legacy_pics_path);
    std::string png("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\x03\x2d\0\0\x04\xa1", 24);
    write_file_atomic(config.legacy_pics_path / "1.jpg", png);
    CHECK(image_width(config.legacy_pics_path / "1.jpg") == 813);
    CHECK(looks_like_image(png) && !looks_like_image("<html>"));
    write_file_atomic(config.legacy_pics_path / "77711001.jpg", "x");
    write_file_atomic(config.legacy_pics_path / "notes.txt", "x");
    CHECK((list_image_ids(config.legacy_pics_path) == std::unordered_set<uint32_t>{1, 77711001}));

    const auto [removed, kept] = config.clear_legacy_pics();
    CHECK(removed == 1 && kept == 1);

    // expansions/protected_ids.txt: comments, blank lines, commas, ranges; a bad line names file:line
    write_file_atomic(root / PROTECT_FILE, "# custom art\n100000140  # Dark Tuner\n\n513000004, 600000-600009\r\n");
    Config with_file(root, 100, {});
    CHECK(with_file.protect_file_ranges == 3);
    CHECK(with_file.is_protected(100000140) && with_file.is_protected(513000004) && with_file.is_protected(600005));
    CHECK(with_file.is_protected(77712016) && !with_file.is_protected(100000141));
    write_file_atomic(root / PROTECT_FILE, "1\nabc\n");
    bool bad = false;
    try { Config broken(root, 100, {}); } catch (const std::runtime_error& e) {
        bad = std::string(e.what()).find("protected_ids.txt:2") != std::string::npos;
    }
    CHECK(bad);
    fs::remove(root / PROTECT_FILE);
    CHECK(fs::exists(config.legacy_pics_path / "77711001.jpg") && fs::exists(config.legacy_pics_path / "notes.txt"));

    // Deck lookup + parsing
    fs::create_directories(root / "deck");
    std::ofstream(root / "deck" / "Test.ydk") << "#created by x\n#main\n89631139\n89631139\r\n!side\n46986414 \n";
    const auto deck = config.find_deck("Test");
    CHECK(deck.has_value());
    if (deck) CHECK((api::parse_deck(*deck) == std::vector<DownloadItem>{{89631139, false}, {46986414, false}}));

    // Tracker: old format loads, missing entries round-trip
    fs::create_directories(config.tracker_file.parent_path());
    std::ofstream(config.tracker_file) << R"({"cards":[1,2],"fields":[3]})";
    {
        Tracker t(config);
        CHECK(t.is_downloaded({1, false}) && t.is_downloaded({3, true}) && !t.is_downloaded({3, false}));
        t.mark_missing({2, false});
        t.save();
    }
    Tracker t(config);
    CHECK(!t.is_downloaded({2, false}) && t.is_recently_missing({2, false}));

    // AI upscales: a JPEG comment starting with UPSCALED_TAG marks them; they are queued for the real scan
    const auto jpeg = [](uint16_t width, std::string_view comment) {
        std::string j("\xFF\xD8", 2);
        if (!comment.empty()) {
            const auto len = static_cast<uint16_t>(comment.size() + 2);
            j += std::string("\xFF\xFE", 2) + char(len >> 8) + char(len & 0xFF) + std::string(comment);
        }
        j += std::string("\xFF\xC0\x00\x11\x08\x04\xA1", 7) + char(width >> 8) + char(width & 0xFF);
        j.append(16, '\0');
        return j;
    };
    fs::create_directories(config.pics_path);
    write_file_atomic(config.pics_path / "5.jpg", jpeg(813, ""));
    write_file_atomic(config.pics_path / "6.jpg", jpeg(813, "UCD-UPSCALED Real_HAT_GAN_sharper"));
    write_file_atomic(config.pics_path / "7.jpg", jpeg(177, ""));
    write_file_atomic(config.pics_path / "8.jpg", jpeg(813, "made with some editor"));
    CHECK(image_width(config.pics_path / "6.jpg") == 813);
    CHECK(image_info(config.pics_path / "6.jpg").upscaled && !image_info(config.pics_path / "8.jpg").upscaled);
    const std::vector<DownloadItem> items{{5, false}, {6, false}, {7, false}, {8, false}};
    const auto sel = select_downloads(config, t, items, false);
    CHECK(sel.already_hd == 2 && sel.upscaled == 1);
    CHECK((sel.to_download == std::vector<DownloadItem>{{6, false}, {7, false}}));
    fs::remove_all(root);
}

// Variant art: own pictures are kept, --variants-replace-own saves them first, --restore-variants undoes copies
static void test_variants(const fs::path& tmp) {
    const fs::path root = tmp / "edopro-variants";
    fs::remove_all(root);
    fs::create_directories(root / "expansions");
    sqlite3* db = nullptr;
    CHECK(sqlite3_open((root / "expansions" / "t.cdb").string().c_str(), &db) == SQLITE_OK);
    sqlite3_exec(db,
                 "CREATE TABLE datas(id integer primary key,ot,alias,setcode,type,atk,def,level,race,attribute,category);"
                 "CREATE TABLE texts(id integer primary key,name,desc);"
                 "INSERT INTO datas VALUES(100,3,0,0,17,0,0,0,0,0,0),(101,3,100,0,17,0,0,0,0,0,0),"
                 "(102,3,100,0,17,0,0,0,0,0,0);"
                 "INSERT INTO texts VALUES(100,'A',''),(101,'A',''),(102,'A','');",
                 nullptr, nullptr, nullptr);
    sqlite3_close(db);
    Config config(root, 100, {});
    const auto png = [](unsigned w) {
        std::string s("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\0\0\0\x04\xa1", 24);
        s[18] = static_cast<char>(w >> 8);
        s[19] = static_cast<char>(w & 0xff);
        return s;
    };
    const auto hd = png(813) + "main art", own = png(177) + "alternate art";
    const auto pic = [&](uint32_t id) { return config.pics_path / (std::to_string(id) + ".jpg"); };
    const auto read = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    fs::create_directories(config.pics_path);
    write_file_atomic(pic(100), hd);
    write_file_atomic(pic(101), own);
    const auto cards = load_card_db(config);

    auto r = apply_variant_art(config, cards);  // default: only cards without a picture
    CHECK(r.copied == 1 && r.kept_own == 1 && read(pic(102)) == hd && read(pic(101)) == own);

    r = apply_variant_art(config, cards, VariantOptions{true});  // replace own, saving it first
    const auto saved = config.pics_path / VARIANT_ORIGINALS_DIR / "101.jpg";
    CHECK(r.copied == 1 && r.backed_up == 1 && read(pic(101)) == hd && read(saved) == own);

    const auto rr = restore_variant_originals(config, cards);
    CHECK(rr.restored == 1 && rr.moved_aside == 1);
    CHECK(read(pic(101)) == own && !fs::exists(saved) && read(pic(100)) == hd);
    CHECK(!fs::exists(pic(102)) && read(config.pics_path / VARIANT_COPIES_DIR / "102.jpg") == hd);
    fs::remove_all(root);
}

int main() {
    test_strings();
    test_card_list();
    test_files(fs::temp_directory_path() / ("ucd-tests-" + std::to_string(today())));
    test_variants(fs::temp_directory_path());
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("All tests passed.");
    return 0;
}
