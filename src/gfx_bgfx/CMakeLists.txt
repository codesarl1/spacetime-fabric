# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The shaders are compiled when the program is built, once for each shader language the
# GPU APIs in this build take, and the results are compiled into the library.
include(BgfxShaders)

set(_shaders "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
stf_compile_bgfx_shaders("${CMAKE_CURRENT_BINARY_DIR}/generated/bgfx_shaders.hpp"
    ARRAY bgfx_shaders
    APIS ${STF_BGFX_API_LIST}
    VARYING "${_shaders}/varying.def.sc"
    INCLUDE_DIRS
        "${STF_BGFX_SOURCE_DIR}/src" # bgfx_shader.sh
        "${_shaders}"
    DEPENDS
        "${STF_BGFX_SOURCE_DIR}/src/bgfx_shader.sh"
        "${_shaders}/frame.sh"
        "${_shaders}/lattice.sh"
        "${_shaders}/lines.sh"
        "${_shaders}/sheet_field.sh"
        "${_shaders}/sheet_grid.sh"
    VERTEX
        "${_shaders}/vs_blit.sc"
        "${_shaders}/vs_flat_grid.sc"
        "${_shaders}/vs_lattice.sc"
        "${_shaders}/vs_line.sc"
        "${_shaders}/vs_line_on_sheet.sc"
        "${_shaders}/vs_sheet.sc"
        "${_shaders}/vs_shell.sc"
        "${_shaders}/vs_sphere.sc"
        "${_shaders}/vs_ui.sc"
    FRAGMENT
        "${_shaders}/fs_blit.sc"
        "${_shaders}/fs_flat_grid.sc"
        "${_shaders}/fs_line.sc"
        "${_shaders}/fs_sheet.sc"
        "${_shaders}/fs_shell.sc"
        "${_shaders}/fs_sphere.sc"
        "${_shaders}/fs_ui.sc")

stf_add_library(gfx_bgfx
    MODULES
        gfx_bgfx.cppm
        renderer.cppm
    SOURCES
        adapters.cpp
        native_window.cpp
        scene.cpp
        setup.cpp
        window.cpp
        ${bgfx_shaders_FILES}
    DEPS
        stf::gfx
    PRIVATE_DEPS
        stf::imgui
        bgfx
        glfw)
target_include_directories(stf_gfx_bgfx PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

# Which of GLFW's ways to a window on Linux there are handles to ask for.
if(UNIX AND NOT APPLE)
    if(GLFW_BUILD_X11)
        target_compile_definitions(stf_gfx_bgfx PRIVATE STF_GLFW_HAS_X11=1)
    endif()
    if(GLFW_BUILD_WAYLAND)
        target_compile_definitions(stf_gfx_bgfx PRIVATE STF_GLFW_HAS_WAYLAND=1)
    endif()
endif()
