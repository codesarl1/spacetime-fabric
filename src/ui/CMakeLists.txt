# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_library(ui
    MODULES
        ui.cppm
        widgets.cppm
        plots.cppm
    SOURCES
        about.cpp
        explain.cpp
        fabric_panel.cpp
        fonts.cpp
        graph_panel.cpp
        markdown.cpp
        panels.cpp
        simulation_panel.cpp
        viewport.cpp
        whatif.cpp
        workspace.cpp
    DEPS
        stf::gfx
        stf::view
    PRIVATE_DEPS
        stf::core
        stf::dynamics
        stf::kernels
        stf::scenario
        stf::sim
        stf::spacetime
        stf::imgui
        stf::implot)

# The typefaces of the build (STF_FONTS), compiled in: a regular cut and a heavier one each.
set(_stf_font_files "")
foreach(_font IN LISTS STF_FONT_LIST)
    list(APPEND _stf_font_files "${_font}-regular=${STF_FONT_${_font}_REGULAR}" "${_font}-heavy=${STF_FONT_${_font}_HEAVY}")
endforeach()
stf_embed_binary("${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_fonts.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_fonts.hpp"
    NAMESPACE stf::ui::embedded
    FILES ${_stf_font_files})
target_sources(stf_ui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_fonts.cpp")
target_include_directories(stf_ui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
