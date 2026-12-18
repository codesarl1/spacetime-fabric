# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Tests of the renderers. They draw pictures and read them back, so they need a GPU (or CPU)
# adapter: every such test case is tagged [gpu] and runs with
#   ctest --preset dev-gpu
#
# What a renderer must draw is the same for every rendering library, so the same sources are
# compiled once for each library in the build (see renderer_under_test.hpp).
foreach(_renderer IN LISTS STF_RENDERER_LIST)
    stf_add_test(stf_gfx_${_renderer}_tests
        PREFIX "${_renderer}: "
        SOURCES
            test_lattice.cpp
            test_renderer.cpp
            test_flat_grid.cpp
            test_sheet.cpp
            test_sheet_grid.cpp
            test_shells.cpp
            test_views.cpp
        DEPS
            stf::renderers
            stf::gfx
            stf::spacetime)
    target_compile_definitions(stf_gfx_${_renderer}_tests PRIVATE STF_TEST_RENDERER="${_renderer}")
    stf_place_dawn_runtime(stf_gfx_${_renderer}_tests) # every renderer of the build is linked in
    target_include_directories(stf_gfx_${_renderer}_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/../gfx") # lattice_support.hpp

    # The same with a window (which appears briefly) and a Dear ImGui frame around the scene.
    stf_add_test(stf_gfx_${_renderer}_window_tests
        PREFIX "${_renderer}: "
        SOURCES
            test_window.cpp
        DEPS
            stf::renderers
            stf::gfx
            stf::imgui
            glfw)
    target_compile_definitions(stf_gfx_${_renderer}_window_tests PRIVATE STF_TEST_RENDERER="${_renderer}")
    stf_place_dawn_runtime(stf_gfx_${_renderer}_window_tests)
endforeach()

# The renderers by name, what is particular to one library, and, where the build has more
# than one, that they draw the same pictures.
set(_sources test_renderers.cpp)
set(_deps stf::renderers stf::gfx stf::spacetime)
if(TARGET stf_gfx_bgfx)
    list(APPEND _sources test_bgfx.cpp)
    list(APPEND _deps stf::gfx_bgfx)
endif()
list(LENGTH STF_RENDERER_LIST _count)
if(_count GREATER 1)
    list(APPEND _sources test_renderers_agree.cpp)
endif()
stf_add_test(stf_renderers_tests SOURCES ${_sources} DEPS ${_deps})
stf_place_dawn_runtime(stf_renderers_tests)
target_include_directories(stf_renderers_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../gfx") # lattice_support.hpp
list(JOIN STF_RENDERER_LIST "," _names)
target_compile_definitions(stf_renderers_tests PRIVATE STF_TEST_RENDERERS="${_names}")
