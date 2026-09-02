# Copyright (c) 2025 Onomondo ApS & sysmocom - s.f.m.c. GmbH. All rights reserved.
# SPDX-License-Identifier: AGPL-3.0-only

cmake_minimum_required(VERSION 3.20.0 FATAL_ERROR)
project(ipa VERSION 0.0.2 LANGUAGES C) # x-release-please-version

option(ENABLE_SANITIZE "Compile with address sanitizer enabled" OFF)
option(SHOW_ASN_OUTPUT "Show ASN.1 decoded output in the log" OFF)
option(ASN_EMIT_DEBUG "Enable built-in debug output of asn1c" OFF)
option(MEM_EMIT_DEBUG "Enable debug output for heap memory usage" OFF)
option(USE_SYSTEM_HEAP "Use malloc/free instead of the ipa_port_* functions" ON)
option(M32 "Compile for 32 bit mode" OFF)
option(ENABLE_FUZZ "Build tests/fuzz as libFuzzer binaries (clang)" OFF)

if (ENABLE_SANITIZE)
  add_compile_options(-fsanitize=address)
  add_link_options(-fsanitize=address)
endif()

if (ENABLE_FUZZ)
  add_compile_options(-fsanitize=fuzzer-no-link,address)
  add_link_options(-fsanitize=address)
endif()

if(SHOW_ASN_OUTPUT)
  add_definitions(-DSHOW_ASN_OUTPUT)
endif()

if(ASN_EMIT_DEBUG)
  add_definitions(-DASN_EMIT_DEBUG)
endif()

# MEM_EMIT_DEBUG links the tracking port in src/ipa/mem.c instead.
if(USE_SYSTEM_HEAP AND NOT MEM_EMIT_DEBUG)
  add_definitions(-DIPA_USE_SYSTEM_HEAP)
endif()

if(TARGET zephyr_interface)
  # Built inside a Zephyr application that add_subdirectory()s this tree; the
  # platform port supplies http/scard, so only the libraries are built.
  zephyr_library()
  if(USE_SYSTEM_HEAP AND NOT MEM_EMIT_DEBUG)
    # Global: the platform port includes mem.h too.
    zephyr_compile_definitions(IPA_USE_SYSTEM_HEAP)
  endif()
  add_subdirectory_ifdef(CONFIG_ONOMONDO_IPA src)
  zephyr_include_directories(include)
else()
  add_subdirectory(src)
  include(CTest)
  add_subdirectory(tests)
endif()
