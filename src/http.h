// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
// libcurl setup shared by the API client and the image downloader.
#pragma once

#include <curl/curl.h>

#include <string>

#include "util.h"

namespace ucd::http {

inline constexpr const char* USER_AGENT = "edopro-ultimate-card-downloader/1.0";

// curl_global_init / curl_global_cleanup for the lifetime of main().
struct GlobalInit {
    GlobalInit();
    ~GlobalInit();
    GlobalInit(const GlobalInit&) = delete;
    GlobalInit& operator=(const GlobalInit&) = delete;
};

// Finds trusted CA certificates once. Static builds can't rely on the path compiled into
// libcurl (it differs between distros), so well-known bundle locations are probed, then
// EDOPro's own cacert.pem, then the operating system's store.
void init_tls(const fs::path& edopro_path);

// Common options: user agent, TLS, HTTP/2, timeouts, redirects, compression.
void apply_common_options(CURL* curl, bool compressed);

// Blocking GET that returns the body. Throws std::runtime_error on failure or non-200 status.
std::string get(const std::string& url);

std::string url_encode(std::string_view s);

}  // namespace ucd::http
