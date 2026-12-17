# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Toolchain: upstream LLVM installed by Homebrew on macOS (`brew install llvm ninja`).
#
# Apple's own clang ships with C++20 modules switched off and without clang-scan-deps, so it
# cannot build this project. Homebrew's LLVM installs beside it and does not replace it.
#
# Standard library: LLVM's (newer) libc++ headers, linked against the libc++ that ships with
# macOS. This is the compiler's default and the only safe choice here:
#
#   * Every process that uses Metal or Cocoa loads the system libc++. Linking a second copy,
#     statically or as Homebrew's dylib, puts two libc++ in one process under the same
#     `std::__1` names; the dynamic linker then merges their weak symbols and the two copies
#     corrupt each other. (Tried: AddressSanitizer reported a bad free inside std::locale on
#     the very first test run.)
#   * libc++'s availability annotations stay enabled, so using a feature the system library
#     cannot provide is a compile error rather than a crash. Do NOT define
#     _LIBCPP_DISABLE_AVAILABILITY.
#
# The resulting binaries depend only on the operating system, not on Homebrew.

if(DEFINED ENV{STF_LLVM_ROOT})
    set(STF_LLVM_ROOT "$ENV{STF_LLVM_ROOT}")
elseif(EXISTS "/opt/homebrew/opt/llvm/bin/clang++")
    set(STF_LLVM_ROOT "/opt/homebrew/opt/llvm") # Apple Silicon
elseif(EXISTS "/usr/local/opt/llvm/bin/clang++")
    set(STF_LLVM_ROOT "/usr/local/opt/llvm") # Intel
else()
    message(FATAL_ERROR
        "Upstream LLVM was not found. Install it with `brew install llvm ninja`, "
        "or set the STF_LLVM_ROOT environment variable to an LLVM installation prefix.")
endif()

set(CMAKE_C_COMPILER "${STF_LLVM_ROOT}/bin/clang")
set(CMAKE_CXX_COMPILER "${STF_LLVM_ROOT}/bin/clang++")
set(CMAKE_OBJC_COMPILER "${STF_LLVM_ROOT}/bin/clang")
set(CMAKE_OBJCXX_COMPILER "${STF_LLVM_ROOT}/bin/clang++")
set(CMAKE_AR "${STF_LLVM_ROOT}/bin/llvm-ar" CACHE FILEPATH "Archiver")
set(CMAKE_RANLIB "${STF_LLVM_ROOT}/bin/llvm-ranlib" CACHE FILEPATH "Ranlib")
set(CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS "${STF_LLVM_ROOT}/bin/clang-scan-deps"
    CACHE FILEPATH "C++ module dependency scanner")

# The oldest macOS the programs run on (unless told otherwise): 26, the first whose C++ library
# reads floating-point numbers with std::from_chars, which the scenario and Horizons readers
# use. Every Mac with Apple silicon can run it.
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET AND NOT DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
    set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING "Oldest macOS the programs run on" FORCE)
endif()
