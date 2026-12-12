# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Argyris Mpalampanis
cmake_minimum_required(VERSION 3.20)
project(ultimate-card-downloader VERSION 1.2.0 LANGUAGES C CXX
        DESCRIPTION "HD card art downloader for EDOPro" HOMEPAGE_URL "https://github.com/argyris-mpalampanisb/UltimateEDOProCardDownloader")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(UCD_STATIC "Link everything statically (portable release builds; needs static libcurl/sqlite3)" OFF)
option(UCD_LTO "Link-time optimization" ON)
option(UCD_NATIVE "Optimize for this machine's CPU only (not portable)" OFF)
option(UCD_TESTS "Build the unit tests" ON)

find_package(Threads REQUIRED)

# --- libcurl + SQLite ---------------------------------------------------------------------
add_library(ucd_deps INTERFACE)
if(UCD_STATIC AND NOT APPLE)
  # pkg-config --static knows every library a static libcurl needs (TLS, nghttp2, zlib, ...)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(CURL REQUIRED libcurl)
  pkg_check_modules(SQLITE REQUIRED sqlite3)
  target_include_directories(ucd_deps INTERFACE ${CURL_STATIC_INCLUDE_DIRS} ${SQLITE_STATIC_INCLUDE_DIRS})
  target_compile_options(ucd_deps INTERFACE ${CURL_STATIC_CFLAGS_OTHER} ${SQLITE_STATIC_CFLAGS_OTHER})
  target_compile_definitions(ucd_deps INTERFACE CURL_STATICLIB)
  target_link_options(ucd_deps INTERFACE -static)
  target_link_libraries(ucd_deps INTERFACE ${CURL_STATIC_LDFLAGS} ${SQLITE_STATIC_LDFLAGS})
else()
  # macOS always uses the system's libcurl and libsqlite3, which every Mac has.
  find_package(CURL 7.84 REQUIRED)
  find_package(SQLite3 REQUIRED)
  # CMake 4.x renamed SQLite::SQLite3 to SQLite3::SQLite3; older versions only have the first.
  if(TARGET SQLite3::SQLite3)
    target_link_libraries(ucd_deps INTERFACE CURL::libcurl SQLite3::SQLite3)
  else()
    target_link_libraries(ucd_deps INTERFACE CURL::libcurl SQLite::SQLite3)
  endif()
endif()
target_link_libraries(ucd_deps INTERFACE Threads::Threads)
if(WIN32)
  target_compile_definitions(ucd_deps INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# --- Optimization -------------------------------------------------------------------------
add_library(ucd_flags INTERFACE)
if(MSVC)
  target_compile_options(ucd_flags INTERFACE /W4 /utf-8 $<$<CONFIG:Release>:/O2>)
else()
  target_compile_options(ucd_flags INTERFACE -Wall -Wextra $<$<CONFIG:Release>:-O2>)
  if(UCD_NATIVE)
    target_compile_options(ucd_flags INTERFACE -march=native)
  endif()
  if(NOT APPLE)
    target_link_options(ucd_flags INTERFACE $<$<CONFIG:Release>:-s>)  # strip: smaller binary
  endif()
endif()
if(UCD_LTO)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT ipo_ok OUTPUT ipo_msg LANGUAGES CXX)
  if(ipo_ok)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
  endif()
endif()

# --- Targets ------------------------------------------------------------------------------
add_library(ucd_core STATIC
  src/api.cpp src/config.cpp src/downloader.cpp src/http.cpp
  src/tracker.cpp src/util.cpp src/variants.cpp)
target_include_directories(ucd_core PUBLIC src)
target_include_directories(ucd_core SYSTEM PUBLIC third_party)
target_link_libraries(ucd_core PUBLIC ucd_deps PRIVATE ucd_flags)

add_executable(ultimate-card-downloader src/main.cpp)
target_compile_definitions(ultimate-card-downloader PRIVATE UCD_VERSION="${PROJECT_VERSION}")
target_link_libraries(ultimate-card-downloader PRIVATE ucd_core ucd_flags)

if(UCD_TESTS)
  enable_testing()
  add_executable(ucd_tests tests/tests.cpp)
  target_link_libraries(ucd_tests PRIVATE ucd_core ucd_flags)
  add_test(NAME unit COMMAND ucd_tests)
endif()

install(TARGETS ultimate-card-downloader RUNTIME DESTINATION bin)
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION share/doc/ultimate-card-downloader)
