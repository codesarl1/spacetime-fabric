# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The application: the command line, the window and the frame loop around the modules.
add_executable(spacetime_fabric icon.cpp main.cpp options.cpp pacing.cpp run.cpp startup.cpp)
# The application's own module (stf.app): what its parts share. It is no part of the engine.
target_sources(spacetime_fabric PRIVATE FILE_SET CXX_MODULES FILES app.cppm)
target_link_libraries(spacetime_fabric PRIVATE
    stf::core
    stf::gfx
    stf::icon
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

# The icon. On macOS the program shows it in the Dock while it runs, through the Objective-C
# runtime (icon.cpp).
if(APPLE)
    target_link_libraries(spacetime_fabric PRIVATE objc)
endif()
# On Windows it is built into the program, where Explorer and the taskbar find it, and GLFW
# gives it to the window (a resource named GLFW_ICON). The resource is compiled by the
# compiler's own resource compiler and linked in as it is.
if(WIN32)
    get_filename_component(_stf_compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    find_program(STF_LLVM_RC NAMES llvm-rc HINTS "${_stf_compiler_dir}" REQUIRED)
    set(_stf_rc "${CMAKE_CURRENT_BINARY_DIR}/generated/spacetime_fabric.rc")
    set(_stf_res "${CMAKE_CURRENT_BINARY_DIR}/generated/spacetime_fabric.res")
    file(CONFIGURE OUTPUT "${_stf_rc}" CONTENT "GLFW_ICON ICON \"${STF_ICON_FILES_DIR}/spacetime-fabric.ico\"\n")
    add_custom_command(OUTPUT "${_stf_res}"
        COMMAND "${STF_LLVM_RC}" -no-preprocess -fo "${_stf_res}" "${_stf_rc}"
        DEPENDS "${_stf_rc}" "${STF_ICON_FILES_DIR}/spacetime-fabric.ico"
        COMMENT "Building the icon into the program"
        VERBATIM)
    add_custom_target(stf_app_resources DEPENDS "${_stf_res}")
    add_dependencies(stf_app_resources stf_icon_files)
    add_dependencies(spacetime_fabric stf_app_resources)
    target_link_libraries(spacetime_fabric PRIVATE "${_stf_res}")
    set_property(TARGET spacetime_fabric APPEND PROPERTY LINK_DEPENDS "${_stf_res}")
endif()
