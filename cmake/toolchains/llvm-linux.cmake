# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Toolchain: upstream LLVM with libc++ on Linux (packages from apt.llvm.org or the distribution:
# clang, libc++-dev, libc++abi-dev, clang-tools for clang-scan-deps).
#
# Built and tested by CI on GitHub's Ubuntu 24.04 machines, with LLVM from apt.llvm.org.

if(DEFINED ENV{STF_LLVM_ROOT})
    set(_stf_llvm_hints "$ENV{STF_LLVM_ROOT}/bin")
else()
    set(_stf_llvm_hints "")
endif()

find_program(STF_CLANG NAMES clang-23 clang HINTS ${_stf_llvm_hints} REQUIRED)
find_program(STF_CLANGXX NAMES clang++-23 clang++ HINTS ${_stf_llvm_hints} REQUIRED)
find_program(STF_CLANG_SCAN_DEPS NAMES clang-scan-deps-23 clang-scan-deps HINTS ${_stf_llvm_hints} REQUIRED)

set(CMAKE_C_COMPILER "${STF_CLANG}")
set(CMAKE_CXX_COMPILER "${STF_CLANGXX}")
set(CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS "${STF_CLANG_SCAN_DEPS}" CACHE FILEPATH "C++ module dependency scanner")

# Same standard library as on macOS, so the usable C++23 library subset is identical.
set(CMAKE_CXX_FLAGS_INIT "-stdlib=libc++")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-stdlib=libc++")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-stdlib=libc++")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-stdlib=libc++")

# STF_STATIC_RUNTIME: LLVM's C++ library linked into the programs and libraries, for programs
# given to others (most Linux systems do not have libc++). Its licence asks nothing of code
# compiled into a program (the LLVM exception to Apache 2.0).
if(STF_STATIC_RUNTIME)
    foreach(_kind EXE SHARED MODULE)
        string(APPEND CMAKE_${_kind}_LINKER_FLAGS_INIT " -static-libstdc++")
    endforeach()
endif()
