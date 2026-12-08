# Copyright (c) 2026 Onomondo ApS. All rights reserved.
# SPDX-License-Identifier: AGPL-3.0-only

# The tracking port needs glibc's malloc_usable_size().
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  ipa_add_test(mem_debug_test NO_OK SOURCES ${PROJECT_SOURCE_DIR}/src/ipa/mem.c)
  # Always built against the port (-U), whichever heap the build selects.
  target_compile_options(mem_debug_test PRIVATE -UIPA_USE_SYSTEM_HEAP)
  # The failed-realloc check needs NULL from ASan, not an abort.
  set_tests_properties(mem_debug_test PROPERTIES ENVIRONMENT "ASAN_OPTIONS=allocator_may_return_null=1")
endif()
