# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The shaders are compiled into the library as text; Dawn translates them for the GPU API in
# use when the renderer starts.
stf_embed_text("${CMAKE_CURRENT_BINARY_DIR}/generated/dawn_shaders.hpp"
    NAMESPACE stf::embedded
    ARRAY dawn_shaders
    FILES
        frame=${CMAKE_CURRENT_SOURCE_DIR}/shaders/frame.wgsl
        spheres=${CMAKE_CURRENT_SOURCE_DIR}/shaders/spheres.wgsl
        lines=${CMAKE_CURRENT_SOURCE_DIR}/shaders/lines.wgsl
        sheet_field=${CMAKE_CURRENT_SOURCE_DIR}/shaders/sheet_field.wgsl
        sheet=${CMAKE_CURRENT_SOURCE_DIR}/shaders/sheet.wgsl
        lattice=${CMAKE_CURRENT_SOURCE_DIR}/shaders/lattice.wgsl
        shells=${CMAKE_CURRENT_SOURCE_DIR}/shaders/shells.wgsl
        blit=${CMAKE_CURRENT_SOURCE_DIR}/shaders/blit.wgsl)

stf_add_library(gfx_dawn
    MODULES
        gfx_dawn.cppm
        renderer.cppm
    SOURCES
        adapters.cpp
        cache.cpp
        pipelines.cpp
        scene.cpp
        setup.cpp
        window.cpp
    DEPS
        stf::gfx
    PRIVATE_DEPS
        stf::imgui_wgpu
        dawn::webgpu_dawn
        webgpu_glfw
        glfw)
target_include_directories(stf_gfx_dawn PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
