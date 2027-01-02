# Copyright (c) 2025 Onomondo ApS & sysmocom - s.f.m.c. GmbH. All rights reserved.
# SPDX-License-Identifier: AGPL-3.0-only

add_library(libasn STATIC ${IPA_LIBASN_SRCS})
target_include_directories(libasn PUBLIC ${IPA_INCLUDE_DIR})
target_compile_definitions(libasn PUBLIC ${IPA_LIBASN_DEFS})
target_compile_options(libasn PUBLIC -idirafter${IPA_LIBASN_DIR} PRIVATE -Wall)
if (M32)
  set_target_properties(libasn PROPERTIES COMPILE_FLAGS "-m32" LINK_FLAGS "-m32")
endif()
