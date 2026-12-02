# Third-party software

EDOPro Ultimate Card Downloader is licensed under the GNU General Public License v3.0 or later (see `LICENSE`).
It includes or links the following software, all under licences compatible with GPLv3:

| Component | Used for | Licence | Where |
|---|---|---|---|
| [nlohmann/json](https://github.com/nlohmann/json) 3.11.3 | JSON parsing | MIT | `third_party/nlohmann/json.hpp` (licence in the file header) |
| [CLI11](https://github.com/CLIUtils/CLI11) 2.4.2 | Command-line options | BSD-3-Clause | `third_party/CLI11.hpp` (licence in the file header) |
| [libcurl](https://curl.se/libcurl/) | HTTP/2 downloads | curl licence (MIT-style) | linked; bundled in release builds |
| [SQLite](https://sqlite.org/) | Reading EDOPro's card databases | Public domain | linked; bundled in release builds |
| [OpenSSL](https://www.openssl.org/) 3 | HTTPS (Linux and Windows release builds) | Apache-2.0 | bundled in release builds |
| nghttp2, zlib, brotli, zstd, libpsl, libidn2, libunistring | libcurl's own dependencies | MIT / zlib / MIT / BSD-3-Clause / MIT / LGPL-3.0+ (or GPL-2.0+) / LGPL-3.0+ (or GPL-2.0+) | bundled in release builds |

Card images are downloaded from [YGOPRODeck](https://ygoprodeck.com/) and are not part of this program.
Yu-Gi-Oh! is a trademark of Konami; this project is not affiliated with Konami, YGOPRODeck or Project Ignis.
