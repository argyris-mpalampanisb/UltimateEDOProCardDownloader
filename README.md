<div align="center">

# ⚡ EDOPro Ultimate Card Downloader ⚡

### Every card. In HD. In seconds. 🃏✨

**Crisp YGOPRODeck artwork for [EDOPro (Project Ignis)](https://projectignis.github.io/), dropped straight into your `pics` folder. No dragging and dropping.**

[![Release](https://img.shields.io/github/v/release/argyris-mpalampanisb/UltimateEDOProCardDownloader?style=for-the-badge&color=8a2be2)](https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader/releases)
[![License: GPL v3+](https://img.shields.io/badge/License-GPLv3%2B-blue?style=for-the-badge)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](#-build-it-yourself)
<br>
![Windows](https://img.shields.io/badge/Windows-0078D6?style=for-the-badge&logo=windows&logoColor=white)
![macOS](https://img.shields.io/badge/macOS-000000?style=for-the-badge&logo=apple&logoColor=white)
![Linux](https://img.shields.io/badge/Linux-FCC624?style=for-the-badge&logo=linux&logoColor=black)

**177×254 ➜ 813×1185**: that's **21× the pixels** on every card you own.

[🚀 Quick start](#-quick-start) •
[✨ Features](#-features) •
[🎮 Commands](#-commands) •
[🏎️ Under the hood](#️-under-the-hood) •
[🛠️ Build](#-build-it-yourself)

</div>

---

## 🔥 Why you want this

EDOPro ships tiny 177-pixel card images. On a modern screen they're blurry. This tool swaps in the full-size HD artwork
for **every official card, every Field Spell, Rush Duel cards, and even Anime/VG versions**, fast enough that the
coffee isn't ready yet. ☕

> 🏆 **Two downloaders became one.** This is the merge of my
> [Rust downloader](https://github.com/argyris-mpalampanisb/EDO-Pro-Rust-HD-Cards-Downloader) and my
> [C++ downloader](https://github.com/argyris-mpalampanisb/EDO-Pro-HD-Cards-Downloader-CPP): every feature of both,
> rebuilt from scratch to be faster and safer.

## 🚀 Quick start

1. 📦 Grab the build for your system from **[Releases](https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader/releases)**. Nothing else to install.
2. 📂 Unpack it into your **EDOPro folder**.
3. ▶️ Run it and type **`/allcards`**. Done! 🎉

```
$ ./ultimate-card-downloader --all-cards --all-fields
Rush Duel: 2871 cards found in EDOPro's databases.
YGOPRODeck: 14881 card images, 348 Field Spell images.
18100 images to download.
Progress: 9120/18100 (50%)  118 img/s  1473.9 MB  ETA 1m16s
```

| Download | Runs on |
|---|---|
| 🪟 `ultimate-card-downloader-windows-x64.zip` | Windows 10/11, 64-bit (keep the DLLs next to the `.exe`) |
| 🍎 `ultimate-card-downloader-macos-universal.tar.gz` | Apple Silicon **and** Intel Macs |
| 🐧 `ultimate-card-downloader-linux-x64.tar.gz` | **Any** 64-bit Linux distro (fully static) |

> 🍎 macOS: the build isn't signed. The first time, run `xattr -d com.apple.quarantine ultimate-card-downloader`
> (or right-click ➜ Open).

## ✨ Features

| | |
|---|---|
| 🖼️ **Every official card in HD** | 813×1185 artwork for all OCG/TCG cards, plus 624×624 **Field Spell** backgrounds |
| 📁 **Straight into `pics/`** | No more cut-and-paste. Old low-res images are replaced, and images already in HD are skipped |
| ⚡ **Rush Duel art** | YGOPRODeck's API doesn't list Rush cards, so the IDs come from EDOPro's own databases |
| 🎭 **Anime / VG / Manga / reprints** | Official HD art copied onto EDOPro's unofficial versions: by alias, by exact name, or by name without "(Anime)" |
| 🤖 **AI upscales welcome** | Upscaled your low-res pictures? Tag them `UCD-UPSCALED` and they stay until YGOPRODeck has the real scan, which then replaces them |
| 🛡️ **Custom cards are untouchable** | Protected IDs are never overwritten or deleted. Add your own with `--protect` |
| 🃏 **Decks and search** | Download a single deck, a list of IDs, or anything whose name matches `blue-eyes` |
| 🔁 **Remembers everything** | Missing art is asked for again after 30 days, in case YGOPRODeck adds it |
| 🛑 **Ctrl+C friendly** | Stop at any time: everything finished is kept |

## 🎮 Commands

Run it with no options for the **interactive mode**:

| Command | What it does |
|---|---|
| `/allcards` | 🖼️ All card art (OCG/TCG + Rush Duel), then variant art |
| `/allfields` | 🌄 All Field Spell art |
| `/deck <name>` | 🃏 One deck (`deck/<name>.ydk`, or any path) |
| `/ids <123,456>` | 🔢 Specific card IDs |
| `/variants` | 🎭 Copy HD art to Anime/VG/reprint versions that have no picture (their own art is kept) |
| `/restorevariants` | ↩️ Undo earlier variant copies and bring back each card's own art |
| `/clean` | 🧹 Re-download everything and replace old images (custom cards stay) |
| *any text* | 🔍 Search by card name, e.g. `dark magician` |
| `/quit` | 👋 Bye! |

Or go fully command-line:

```bash
ultimate-card-downloader --all-cards --all-fields   # 🖼️ everything new + variant art
ultimate-card-downloader -d "My Deck"               # 🃏 one deck
ultimate-card-downloader -i 89631139,46986414       # 🔢 specific IDs
ultimate-card-downloader --variants                 # 🎭 only variant art
ultimate-card-downloader --restore-variants         # ↩️ undo old variant copies (own art comes back)
ultimate-card-downloader --clean                    # 🧹 fresh start
ultimate-card-downloader --rate 20                  # 🐢 at most 20 requests per second
ultimate-card-downloader --protect 88800000-88800999  # 🛡️ protect your own custom cards
ultimate-card-downloader -e /path/to/EDOPro         # 📂 run it from anywhere
ultimate-card-downloader --help                     # 📖 everything else
```

## 🏎️ Under the hood

| | Old downloaders | ⚡ Ultimate |
|---|---|---|
| **Download engine** | One thread per image, or async tasks | One libcurl event loop with **HTTP/2 multiplexing**, no thread per image |
| **Card list** | 2 requests, 21 MB of JSON | **1 gzip request, ~3 MB** (Field Spells picked from the same list) |
| **"Do I already have it?"** | A tracker file that could lie | **The image itself decides**: headers read on every CPU core, ~30 ms for 25,000 images |
| **Failed downloads** | Marked as done and never retried | **Retried with back-off**, and again on the next run |
| **Rate limits** | None | **Pauses and slows down by itself** on HTTP 429/403, plus an optional `--rate` cap |
| **Broken files** | Possible (half-written files, error pages saved as `.jpg`) | **Impossible**: only real JPEG/PNG data, written to a temp file and then renamed |
| **Disk writes** | Inside the download loop | On their **own writer thread** |
| **Ctrl+C** | Progress lost | **Clean stop**, everything finished is kept |

<details>
<summary>📜 <b>Nerdy details</b></summary>

- `--clean` also empties `expansions/pics` (the folder older downloaders used; protected cards are kept). EDOPro
  prefers that folder over `pics`, so old copies there would hide your new images. Normal runs delete an old copy
  there whenever they download a newer one.
- The download state lives in `expansions/.hd_tracker.json`, compatible with the older downloaders.
- Every variant-art copy is listed in `variant_art_log.csv` next to the images.
- Variant art only fills cards that have **no picture at all**. A card's own lower-res picture (the original anime
  art, or an alternate artwork YGOPRODeck doesn't have) is its real artwork and is kept. `--variants-replace-own`
  replaces those too, saving each original to `pics/variant_originals/` first.
- `--restore-variants` undoes copies made by older versions (or by `--variants-replace-own`): a picture that is
  byte-identical to the art it would be copied from gets its saved original back; without one, the copy is moved to
  `pics/variant_copies/` (nothing is deleted) and EDOPro downloads the card's own picture again.
- YGOPRODeck allows 20 API requests per second. This tool makes **one** API request per run (or one per search);
  the images come from their image server.
- HTTPS certificates: on Linux the usual certificate bundles are found automatically (even by the static build),
  then EDOPro's own `cacert.pem`. `SSL_CERT_FILE` / `CURL_CA_BUNDLE` override it. Windows uses the system store.
- Custom card IDs `77711000-77713999` and `77715000-77719999` are protected by default (the author's own sets; no official card
  uses them; `77714xxx` is skipped because the official "Yasha, the Skeletal Mayakashi" is `77714963`).
- More protected IDs can go in `expansions/protected_ids.txt` (one ID or `start-end` range per line, `#` comments),
  e.g. your own HD remakes of anime cards. They are never downloaded over, deleted by `--clean` or replaced by
  variant copies.
- **AI-upscaled pictures:** an upscale of EDOPro's 177-pixel image is wide enough to pass as HD, so it needs a tag:
  a JPEG comment (COM segment) that starts with `UCD-UPSCALED`, e.g. `UCD-UPSCALED Real_HAT_GAN_sharper`. Tagged
  pictures are queued every run like low-res ones: a real scan from YGOPRODeck replaces them (its text is real; an
  upscaler invents letters it can't read), and a 404 leaves the upscale in place (remembered for 30 days as usual).
  Adding the tag never re-encodes the image: insert `FF FE <length> UCD-UPSCALED ...` right after the `FF D8` start
  marker. Untagged pictures 400 px or wider still count as HD and are skipped.

</details>

## 🛠️ Build it yourself

You need a C++20 compiler, CMake 3.20+, libcurl 7.84+ and SQLite 3. The JSON and command-line libraries are
already in `third_party/`.

```bash
# 🎩 Fedora:         sudo dnf install gcc-c++ cmake ninja-build libcurl-devel sqlite-devel
# 🍥 Debian/Ubuntu:  sudo apt install g++ cmake ninja-build libcurl4-openssl-dev libsqlite3-dev
# 🍎 macOS:          xcode-select --install && brew install cmake
# 🪟 Windows:        MSYS2 UCRT64: pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,curl,sqlite3,pkgconf}

cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build        # ✅ unit tests
```

🔧 `-DUCD_NATIVE=ON` tunes the build for your own CPU. `-DUCD_STATIC=ON` links everything statically.
🐧 For the fully static Linux binary, build inside Alpine:

```bash
docker run --rm -v "$PWD":/src -w /src alpine:3 sh ci/build-linux-static.sh
```

🏷️ **Releases:** GitHub Actions builds all three platforms. Bump the version in `CMakeLists.txt`, then:

```bash
git tag v1.0.0 && git push origin v1.0.0
```

## 💬 Questions, bugs, ideas?

Open an [issue](https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader/issues). I'm happy to help!
Fork it, mod it, share it. A little credit ("based on argyris mpalampanis's repo") is always appreciated. 🙂

## 📜 License

Copyright (C) 2026 Argyris Mpalampanis

This program is free software: you can redistribute it and/or modify it under the terms of the
[GNU General Public License](LICENSE) as published by the Free Software Foundation, either version 3 of the License,
or (at your option) any later version.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

Bundled libraries keep their own licences: see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<div align="center">

**Yu-Gi-Oh!** is a trademark of Konami. This project isn't affiliated with Konami, YGOPRODeck or Project Ignis.
<br>Made with ❤️ and way too many Blue-Eyes. 🐉

</div>
