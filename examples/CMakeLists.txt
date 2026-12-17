# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Programs that use the engine of Spacetime Fabric from outside its own build: against an
# installed copy, as anyone else's would be.
#
#   cmake --install build/release --prefix <prefix>
#   cmake -S examples -B build/examples -G Ninja -DCMAKE_PREFIX_PATH=<prefix> \
#         -DCMAKE_CXX_COMPILER=<the clang++ Spacetime Fabric was built with>
#   cmake --build build/examples
#
# The C++ one imports the engine's modules, which the compiler that built the library has to
# compile again here: that needs Ninja and the same Clang. The C one needs a C compiler only
# (and, for the static library, a C++ linker).
cmake_minimum_required(VERSION 3.30)
project(spacetime_fabric_examples LANGUAGES C CXX)

find_package(SpacetimeFabric 0.1 REQUIRED)

# From C++, as modules.
add_executable(clocks cpp/clocks.cpp)
target_link_libraries(clocks PRIVATE stf::engine)
set_target_properties(clocks PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES ON)

# From C, with the static library, and with the shared one if it was installed.
add_executable(moon c/moon.c)
target_link_libraries(moon PRIVATE stf::c)
if(TARGET stf::c_shared)
    add_executable(moon_shared c/moon.c)
    target_link_libraries(moon_shared PRIVATE stf::c_shared)
endif()
if(UNIX AND NOT APPLE)
    target_link_libraries(moon PRIVATE m)
    if(TARGET moon_shared)
        target_link_libraries(moon_shared PRIVATE m)
    endif()
endif()
