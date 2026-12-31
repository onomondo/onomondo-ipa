# Copyright (c) 2025 Onomondo ApS & sysmocom - s.f.m.c. GmbH. All rights reserved.
# SPDX-License-Identifier: AGPL-3.0-only

enable_testing()

# The port stubs and main() ignore their parameters.
add_compile_options(-Wno-unused-parameter)

# ipa_add_test(<name> [ERR] [NO_OK] [LIBS <lib>...] [SOURCES <src>...] [ARGS <arg>...]) builds <name>.c and
# SOURCES and runs it with ARGS in a fresh <name>.run directory. Its stdout must match <name>.ok, unless NO_OK;
# with ERR, its stderr must match <name>.err.
function(ipa_add_test name)
  cmake_parse_arguments(ARG "ERR;NO_OK" "" "LIBS;SOURCES;ARGS" ${ARGN})
  add_executable(${name} ${name}.c ${ARG_SOURCES})
  set_property(TARGET ${name} PROPERTY C_STANDARD 99)
  target_compile_options(${name} PRIVATE -Wall -UNDEBUG) # the checks are assert()s
  target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/src/ipa/libipa)
  target_link_libraries(${name} PRIVATE ${ARG_LIBS})
  if(M32)
    set_target_properties(${name} PROPERTIES COMPILE_FLAGS "-m32" LINK_FLAGS "-m32")
  endif()
  string(JOIN " " args ${ARG_ARGS})
  set(cmd "rm -rf ${name}.run && mkdir ${name}.run && cd ${name}.run && '$<TARGET_FILE:${name}>' ${args} > ${name}.out")
  set(dump "${name}.out")
  if(ARG_ERR)
    string(APPEND cmd " 2> ${name}.err")
    string(APPEND dump " ${name}.err")
  endif()
  string(APPEND cmd " || { cat ${dump}; exit 1; }")
  if(NOT ARG_NO_OK)
    string(APPEND cmd " && diff -u --strip-trailing-cr '${CMAKE_CURRENT_SOURCE_DIR}/${name}.ok' ${name}.out")
  endif()
  if(ARG_ERR)
    string(APPEND cmd " && diff -u --strip-trailing-cr '${CMAKE_CURRENT_SOURCE_DIR}/${name}.err' ${name}.err")
  endif()
  add_test(NAME ${name} COMMAND sh -c "${cmd}")
endfunction()

add_subdirectory(activation_code)
add_subdirectory(utils)
add_subdirectory(bpp_segments)
add_subdirectory(euicc_transceive)
add_subdirectory(tlv)
add_subdirectory(fuzz)
add_subdirectory(euicc_setup)
add_subdirectory(mem)
