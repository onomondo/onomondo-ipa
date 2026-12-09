# Copyright (c) 2025 Onomondo ApS & sysmocom - s.f.m.c. GmbH. All rights reserved.
# SPDX-License-Identifier: AGPL-3.0-only

add_subdirectory(libasn)
add_subdirectory(libipa)

if(NOT TARGET zephyr_interface)
  # Generated code.
  target_compile_options(libasn PRIVATE -Wno-error)

  add_library(http STATIC http.c)
  add_library(scard STATIC scard.c)

  target_include_directories(http PUBLIC ${CMAKE_SOURCE_DIR}/include)
  target_include_directories(scard PUBLIC ${CMAKE_SOURCE_DIR}/include)

  if(MEM_EMIT_DEBUG)
    add_library(mem STATIC mem.c)
    target_include_directories(mem PUBLIC ${CMAKE_SOURCE_DIR}/include)
    target_link_libraries(libasn PUBLIC mem)
    if(M32)
      set_target_properties(mem PROPERTIES COMPILE_FLAGS "-m32" LINK_FLAGS "-m32")
    endif()
  endif()

  if(NOT USE_SYSTEM_HEAP AND NOT MEM_EMIT_DEBUG)
    message(WARNING "USE_SYSTEM_HEAP=OFF: the ipa tool and the tests link only if ipa_port_* are provided (see include/onomondo/ipa/mem.h)")
  endif()

  include_directories(include /usr/include/PCSC)
  add_executable(ipa main.c)
  set_property(TARGET ipa PROPERTY C_STANDARD 99)
  target_compile_options(ipa PRIVATE -Wall)

  target_include_directories(ipa PUBLIC ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(ipa libipa http scard pcsclite curl)

  if (M32)
    set_target_properties(http PROPERTIES COMPILE_FLAGS "-m32" LINK_FLAGS "-m32")
    set_target_properties(scard PROPERTIES COMPILE_FLAGS "-m32" LINK_FLAGS "-m32")
    set_target_properties(ipa PROPERTIES COMPILE_FLAGS "-m32" LINK_FLAGS "-m32")
  endif()
endif()
