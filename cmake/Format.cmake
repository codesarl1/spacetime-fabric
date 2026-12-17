# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Targets that lay out the project's C and C++ as .clang-format says:
#   format         rewrites the files in place
#   format-check   changes nothing and fails if any file is not laid out so (what CI runs)
# They exist when clang-format is found: next to the compiler first, as the LLVM toolchain
# installs it there, then on the PATH. Dependencies and third_party/ are left alone.

get_filename_component(_stf_compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
find_program(STF_CLANG_FORMAT NAMES clang-format HINTS "${_stf_compiler_dir}"
             DOC "clang-format used by the format and format-check targets")

if(STF_CLANG_FORMAT)
    file(GLOB_RECURSE _stf_format_files CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/src/*.cpp" "${PROJECT_SOURCE_DIR}/src/*.cppm" "${PROJECT_SOURCE_DIR}/src/*.hpp"
        "${PROJECT_SOURCE_DIR}/include/*.h"
        "${PROJECT_SOURCE_DIR}/tests/*.cpp" "${PROJECT_SOURCE_DIR}/tests/*.hpp" "${PROJECT_SOURCE_DIR}/tests/*.c"
        "${PROJECT_SOURCE_DIR}/examples/*.cpp" "${PROJECT_SOURCE_DIR}/examples/*.c")
    add_custom_target(format
        COMMAND "${STF_CLANG_FORMAT}" -i ${_stf_format_files}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        COMMENT "Laying out the C and C++ sources as .clang-format says"
        VERBATIM)
    add_custom_target(format-check
        COMMAND "${STF_CLANG_FORMAT}" --dry-run --Werror ${_stf_format_files}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        COMMENT "Checking that the C and C++ sources are laid out as .clang-format says"
        VERBATIM)
endif()
