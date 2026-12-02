#!/bin/sh
# Builds a fully static Linux binary (musl, runs on any 64-bit distro).
# Run inside Alpine:  docker run --rm -v "$PWD":/src -w /src alpine:3 sh ci/build-linux-static.sh
set -eu
apk add --no-cache build-base cmake ninja pkgconf linux-headers \
    curl-dev curl-static openssl-libs-static nghttp2-static zlib-static \
    brotli-static zstd-static libpsl-static libidn2-static libunistring-static \
    sqlite-dev sqlite-static >/dev/null
cmake -S . -B build-static -G Ninja -DCMAKE_BUILD_TYPE=Release -DUCD_STATIC=ON
cmake --build build-static
ctest --test-dir build-static --output-on-failure
file build-static/ultimate-card-downloader 2>/dev/null || true
