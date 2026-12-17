# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Toolchain entry point used by every preset: upstream LLVM on whichever OS is hosting the build.
#
# One compiler family everywhere keeps the supported C++ feature set identical across
# platforms. Only the macOS branch has been exercised so far; Linux and Windows are covered by
# CI once the repository is pushed.

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    include("${CMAKE_CURRENT_LIST_DIR}/llvm-homebrew.cmake")
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    include("${CMAKE_CURRENT_LIST_DIR}/llvm-linux.cmake")
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
    include("${CMAKE_CURRENT_LIST_DIR}/llvm-windows.cmake")
else()
    message(FATAL_ERROR "No LLVM toolchain description for host '${CMAKE_HOST_SYSTEM_NAME}'")
endif()
