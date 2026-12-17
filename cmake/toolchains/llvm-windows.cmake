# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Toolchain: upstream LLVM on Windows (LLVM installer), using Microsoft's standard library and
# Windows SDK, which come with the Visual Studio Build Tools.
#
# Built and tested by CI on GitHub's Windows machines, with LLVM from Chocolatey.

if(DEFINED ENV{STF_LLVM_ROOT})
    set(_stf_llvm_hints "$ENV{STF_LLVM_ROOT}/bin")
else()
    set(_stf_llvm_hints "C:/Program Files/LLVM/bin")
endif()

# The GNU-style drivers (clang, clang++) are used rather than clang-cl so that the same
# compiler flags work on every platform.
find_program(STF_CLANG NAMES clang HINTS ${_stf_llvm_hints} REQUIRED)
find_program(STF_CLANGXX NAMES clang++ HINTS ${_stf_llvm_hints} REQUIRED)
find_program(STF_CLANG_SCAN_DEPS NAMES clang-scan-deps HINTS ${_stf_llvm_hints} REQUIRED)

set(CMAKE_C_COMPILER "${STF_CLANG}")
set(CMAKE_CXX_COMPILER "${STF_CLANGXX}")
set(CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS "${STF_CLANG_SCAN_DEPS}" CACHE FILEPATH "C++ module dependency scanner")

# STF_STATIC_RUNTIME: Microsoft's C and C++ runtime linked into the programs and libraries, for
# programs given to others (a Windows without the Visual C++ Redistributable lacks the DLLs).
# Every target, the libraries we use included, must use the same one.
if(STF_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
