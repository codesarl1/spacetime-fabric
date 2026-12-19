# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Writes THIRD_PARTY_NOTICES.txt into the build tree: for every open-source component whose
# code is compiled into this build's programs and libraries, its name, version, licence,
# home page, and the full text of its licence as its authors ship it. Which components those
# are follows the build switches, so the file lists exactly what the build contains.
#
# The file is compiled into the engine (stf::third_party_notices(), shown by
# `spacetime_fabric --credits`, `stf credits` and the About window) and installed beside the
# programs, which is what the licences of these components ask of a binary distribution.
#
# Sets STF_THIRD_PARTY_NOTICES to the path of the file.

set(STF_THIRD_PARTY_NOTICES "${PROJECT_BINARY_DIR}/generated/THIRD_PARTY_NOTICES.txt")

set(_stf_notices "")
set(_stf_rule "================================================================================")

# stf_notice(<name> <version> <licence> <url> <what it is used for> <licence file>...)
function(stf_notice name version licence url role)
    set(_text "${_stf_notices}${_stf_rule}\n${name} ${version}\n")
    string(APPEND _text "Licence: ${licence}\n${url}\nUsed for: ${role}\n${_stf_rule}\n\n")
    foreach(_file IN LISTS ARGN)
        if(NOT EXISTS "${_file}")
            message(FATAL_ERROR "Credits: the licence file of ${name} is missing: ${_file}")
        endif()
        file(READ "${_file}" _licence)
        string(APPEND _text "${_licence}\n")
    endforeach()
    set(_stf_notices "${_text}\n" PARENT_SCOPE)
endfunction()

set(_stf_notices "THIRD-PARTY SOFTWARE NOTICES

Spacetime Fabric ${PROJECT_VERSION} contains code from the open-source projects below, and is
in that sense a work derived from them. Each is the work of its authors and is used, as
published, under its own licence, whose full text follows its entry. None of them endorses
Spacetime Fabric. Spacetime Fabric's own code is under the Mozilla Public License 2.0
(LICENSE).

This list is made when the program is built and names only what that build contains.

")

stf_notice("Eigen" "5.0.1" "MPL-2.0 (compiled with EIGEN_MPL2_ONLY)" "https://eigen.tuxfamily.org"
    "vectors, matrices and linear algebra throughout the engine. Its source code is available at the address above."
    "${eigen_SOURCE_DIR}/COPYING.MPL2")
if(STF_ENABLE_HIGHWAY)
    stf_notice("Highway" "1.4.0" "Apache-2.0 or BSD-3-Clause, used under BSD-3-Clause" "https://github.com/google/highway"
        "one of the implementations of the inner loops (SIMD)."
        "${highway_SOURCE_DIR}/LICENSE")
endif()
if(STF_ENABLE_XSIMD)
    stf_notice("xsimd" "14.3.0" "BSD-3-Clause" "https://github.com/xtensor-stack/xsimd"
        "one of the implementations of the inner loops (SIMD)."
        "${xsimd_SOURCE_DIR}/LICENSE")
endif()
if(STF_AUTOMATION)
    stf_notice("JSON for Modern C++ (nlohmann/json)" "3.12.0" "MIT" "https://github.com/nlohmann/json"
        "reading and writing the JSON messages by which another program drives a session."
        "${nlohmann_json_SOURCE_DIR}/LICENSE.MIT")
endif()
if(STF_HAS_RENDERER)
    stf_notice("GLFW" "3.5.1" "Zlib" "https://www.glfw.org"
        "the window, the keyboard and the mouse."
        "${glfw_SOURCE_DIR}/LICENSE.md")
    stf_notice("Dear ImGui" "1.93.1 (docking)" "MIT" "https://github.com/ocornut/imgui"
        "the panels, menus and controls of the interface."
        "${imgui_SOURCE_DIR}/LICENSE.txt")
    stf_notice("ImPlot" "1.1" "MIT" "https://github.com/epezent/implot"
        "the plots in the panels."
        "${implot_SOURCE_DIR}/LICENSE")
    stf_notice("stb (stb_image_write)" "" "MIT or public domain (Unlicense), used under MIT" "https://github.com/nothings/stb"
        "writing screenshots as PNG files."
        "${stb_SOURCE_DIR}/LICENSE")
    foreach(_font IN LISTS STF_FONT_LIST)
        if(_font STREQUAL "plex")
            stf_notice("IBM Plex Sans (typeface)" "" "SIL Open Font License 1.1" "https://github.com/IBM/plex"
                "the text of the interface." "${STF_FONT_plex_LICENSE}")
        elseif(_font STREQUAL "b612")
            stf_notice("B612 (typeface)" "" "SIL Open Font License 1.1" "https://github.com/polarsys/b612"
                "the text of the interface." "${STF_FONT_b612_LICENSE}")
        endif()
    endforeach()
endif()
if("dawn" IN_LIST STF_RENDERER_LIST)
    stf_notice("Dawn (with Tint)" "v20261211.183201" "BSD-3-Clause" "https://dawn.googlesource.com/dawn"
        "drawing with the GPU through WebGPU (one of the two renderers)."
        "${dawn_SOURCE_DIR}/LICENSE")
    if(STF_DXC_DLLS)
        stf_notice("DirectX Shader Compiler (DXC)" "${STF_DXC_VERSION}" "University of Illinois/NCSA (the LLVM Release License), with the licences its own notices name"
            "https://github.com/microsoft/DirectXShaderCompiler"
            "compiling Dawn's shaders for Direct3D 12 on Windows. It is not compiled into the program: dxcompiler.dll beside it is as Microsoft builds it. Its source code is available at the address above."
            "${STF_DXC_LICENSE}")
    endif()
    stf_notice("Abseil" "(the version Dawn pins)" "Apache-2.0" "https://abseil.io"
        "used inside Dawn."
        "${dawn_SOURCE_DIR}/third_party/abseil-cpp/LICENSE")
    stf_notice("WebGPU headers" "(the version Dawn pins)" "BSD-3-Clause" "https://github.com/webgpu-native/webgpu-headers"
        "the definition of the WebGPU interface, used by Dawn."
        "${dawn_SOURCE_DIR}/third_party/webgpu-headers/LICENSE")
    stf_notice("SPIR-V Headers" "(the version Dawn pins)" "MIT-style (Khronos)" "https://github.com/KhronosGroup/SPIRV-Headers"
        "definitions used inside Dawn."
        "${dawn_SOURCE_DIR}/third_party/spirv-headers/LICENSE")
    # What Dawn builds in for Vulkan (see RendererDependencies.cmake).
    if(_dawn_vulkan)
        stf_notice("SPIR-V Tools" "(the version Dawn pins)" "Apache-2.0" "https://github.com/KhronosGroup/SPIRV-Tools"
            "checking and optimising the shaders Dawn makes for Vulkan."
            "${dawn_SOURCE_DIR}/third_party/spirv-tools/LICENSE")
        stf_notice("Vulkan Headers" "(the version Dawn pins)" "Apache-2.0 or MIT" "https://github.com/KhronosGroup/Vulkan-Headers"
            "the definition of the Vulkan interface, used by Dawn."
            "${dawn_SOURCE_DIR}/third_party/vulkan-headers/LICENSE.txt")
        file(GLOB _stf_vulkan_utility_licence
            "${dawn_SOURCE_DIR}/third_party/vulkan-utility-libraries/src/LICENSE*")
        if(NOT _stf_vulkan_utility_licence)
            message(FATAL_ERROR "Credits: the licence file of the Vulkan Utility Libraries is missing")
        endif()
        list(GET _stf_vulkan_utility_licence 0 _stf_vulkan_utility_licence)
        stf_notice("Vulkan Utility Libraries" "(the version Dawn pins)" "Apache-2.0"
            "https://github.com/KhronosGroup/Vulkan-Utility-Libraries"
            "used inside Dawn for Vulkan." "${_stf_vulkan_utility_licence}")
    endif()
endif()
if("bgfx" IN_LIST STF_RENDERER_LIST)
    stf_notice("bgfx" "v1.175.9682-625" "BSD-2-Clause" "https://github.com/bkaradzic/bgfx"
        "drawing with the GPU (one of the two renderers). Copyright Branimir Karadzic."
        "${STF_BGFX_SOURCE_DIR}/LICENSE")
    stf_notice("bx" "(the version bgfx pins)" "BSD-2-Clause" "https://github.com/bkaradzic/bx"
        "the base library of bgfx." "${bx_SOURCE_DIR}/LICENSE")
    stf_notice("bimg" "(the version bgfx pins)" "BSD-2-Clause" "https://github.com/bkaradzic/bimg"
        "the image library of bgfx." "${bimg_SOURCE_DIR}/LICENSE")
    stf_notice("ASTC Encoder" "(the version bimg pins)" "Apache-2.0" "https://github.com/ARM-software/astc-encoder"
        "used inside bimg." "${bimg_SOURCE_DIR}/3rdparty/astc-encoder/LICENSE.txt")
endif()

# Written as it is (no substitution of variables in the licence texts), and only copied over
# the file in place when it differs, so that nothing is rebuilt needlessly.
file(WRITE "${STF_THIRD_PARTY_NOTICES}.new" "${_stf_notices}")
file(COPY_FILE "${STF_THIRD_PARTY_NOTICES}.new" "${STF_THIRD_PARTY_NOTICES}" ONLY_IF_DIFFERENT)
file(REMOVE "${STF_THIRD_PARTY_NOTICES}.new")
