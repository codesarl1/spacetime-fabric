# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Tests of the panels. They are drawn for real, in a window (which appears briefly), so every
# test case is tagged [gpu] and runs with
#   ctest --preset dev-gpu
#
# Once for each rendering library in the build: each has its own way of drawing Dear ImGui.
foreach(_renderer IN LISTS STF_RENDERER_LIST)
    stf_add_test(stf_ui_${_renderer}_tests
        PREFIX "${_renderer}: "
        SOURCES
            test_explain.cpp
            test_preferences_panel.cpp
            test_view_controls.cpp
            test_whatif_panel.cpp
            test_workspace.cpp
        DEPS
            stf::ui
            stf::view
            stf::renderers
            stf::gfx
            stf::sim
            stf::spacetime
            stf::scenario
            stf::kernels
            stf::dynamics
            stf::core
            stf::imgui
            stf::implot
            glfw)
    target_compile_definitions(stf_ui_${_renderer}_tests PRIVATE STF_TEST_RENDERER="${_renderer}")
    stf_place_dawn_runtime(stf_ui_${_renderer}_tests)
endforeach()
