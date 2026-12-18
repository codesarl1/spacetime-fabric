# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The application: the command line, the window and the frame loop around the modules.
add_executable(spacetime_fabric main.cpp options.cpp pacing.cpp run.cpp startup.cpp)
# The application's own module (stf.app): what its parts share. It is no part of the engine.
target_sources(spacetime_fabric PRIVATE FILE_SET CXX_MODULES FILES app.cppm)
target_link_libraries(spacetime_fabric PRIVATE
    stf::core
    stf::gfx
    stf::kernels
    stf::renderers
    stf::scenario
    stf::sim
    stf::spacetime
    stf::ui
    stf::view
    stf::imgui
    stf::stb_image_write
    glfw)
stf_configure_target(spacetime_fabric)
stf_place_dawn_runtime(spacetime_fabric) # DXC on Windows (cmake/RendererDependencies.cmake)

# Driven by another program (--serve), where the build has what that takes.
if(TARGET stf_control)
    target_link_libraries(spacetime_fabric PRIVATE stf::control)
    target_compile_definitions(spacetime_fabric PRIVATE STF_HAS_AUTOMATION=1)
endif()
