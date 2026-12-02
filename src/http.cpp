// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Argyris Mpalampanis
// EDOPro Ultimate Card Downloader: https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader
#include "http.h"

#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <system_error>

namespace ucd::http {

namespace {

std::string g_ca_file;          // empty: use libcurl's own default
bool g_native_ca = false;       // use the operating system's certificate store

size_t append_to_string(char* ptr, size_t size, size_t nmemb, void* userdata) {
    static_cast<std::string*>(userdata)->append(ptr, size * nmemb);
    return size * nmemb;
}

bool readable_file(const fs::path& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0;
}

}  // namespace

GlobalInit::GlobalInit() {
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) throw std::runtime_error("curl_global_init failed");
}

GlobalInit::~GlobalInit() { curl_global_cleanup(); }

void init_tls(const fs::path& edopro_path) {
#ifdef _WIN32
    // Windows: trust the system certificate store (works with both Schannel and OpenSSL).
    g_native_ca = true;
    (void)edopro_path;
#else
    // The usual environment overrides first.
    for (const char* var : {"CURL_CA_BUNDLE", "SSL_CERT_FILE"}) {
        if (const char* v = std::getenv(var); v && readable_file(v)) {
            g_ca_file = v;
            return;
        }
    }
    // Then libcurl's compiled-in default, if that file exists on this machine.
    {
        std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> probe(curl_easy_init(), curl_easy_cleanup);
        char* def = nullptr;
        if (probe && curl_easy_getinfo(probe.get(), CURLINFO_CAINFO, &def) == CURLE_OK && def &&
            readable_file(def)) {
            return;  // default works
        }
    }
    static const char* const bundles[] = {
        "/etc/ssl/certs/ca-certificates.crt",                 // Debian, Ubuntu, Arch, Alpine, Gentoo
        "/etc/pki/tls/certs/ca-bundle.crt",                   // Fedora, RHEL
        "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",  // Fedora, RHEL
        "/etc/ssl/ca-bundle.pem",                             // openSUSE
        "/etc/ssl/cert.pem",                                  // macOS, Alpine, OpenBSD
        "/usr/local/etc/openssl/cert.pem",                    // Homebrew
    };
    for (const char* b : bundles) {
        if (readable_file(b)) {
            g_ca_file = b;
            return;
        }
    }
    // EDOPro ships its own bundle in its root folder.
    if (readable_file(edopro_path / "cacert.pem")) {
        g_ca_file = (edopro_path / "cacert.pem").string();
        return;
    }
    std::cerr << "Warning: no trusted CA certificates found (install your distro's ca-certificates package,\n"
                 "or put EDOPro's cacert.pem in "
              << edopro_path.string() << "). Downloads will fail.\n";
#endif
}

void apply_common_options(CURL* curl, bool compressed) {
    curl_easy_setopt(curl, CURLOPT_USERAGENT, USER_AGENT);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2TLS);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 20L);
    // Abort transfers that stall (below 1 KB/s for 30 s) instead of using a fixed total timeout,
    // which would also cut slow but healthy transfers sharing a busy connection.
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
    // JSON compresses ~7x (21 MB -> 3 MB); JPEGs don't, so images skip it.
    if (compressed) curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    if (!g_ca_file.empty()) curl_easy_setopt(curl, CURLOPT_CAINFO, g_ca_file.c_str());
    if (g_native_ca) curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_NATIVE_CA));
}

std::string get(const std::string& url) {
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl) throw std::runtime_error("curl_easy_init failed");

    std::string body;
    char errbuf[CURL_ERROR_SIZE] = {};
    apply_common_options(curl.get(), true);
    curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, append_to_string);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl.get(), CURLOPT_ERRORBUFFER, errbuf);

    const CURLcode res = curl_easy_perform(curl.get());
    if (res != CURLE_OK) {
        throw std::runtime_error(std::string("network error: ") + (errbuf[0] ? errbuf : curl_easy_strerror(res)));
    }
    long status = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
    if (status != 200) throw std::runtime_error("HTTP " + std::to_string(status));
    return body;
}

std::string url_encode(std::string_view s) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 3);
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0xF];
        }
    }
    return out;
}

}  // namespace ucd::http
