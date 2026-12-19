# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Dependencies that exist only in builds with a renderer: windowing, the UI library and the
# rendering library itself. Included from Dependencies.cmake when STF_RENDERERS is not 'none'.

# ---------------------------------------------------------------------------------------------
# GLFW (zlib licence) - windows, input, and the native surface the renderer draws to.
# ---------------------------------------------------------------------------------------------
stf_fetch(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.5.1
    GIT_COMMIT d9d6f0f1f967807ffade6598ea9a631ebaf37a56)

block()
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW) # let the plain variables below override option()
    set(BUILD_SHARED_LIBS OFF)
    set(GLFW_BUILD_DOCS OFF)
    set(GLFW_BUILD_TESTS OFF)
    set(GLFW_BUILD_EXAMPLES OFF)
    set(GLFW_INSTALL OFF)
    add_subdirectory("${glfw_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_deps/glfw" EXCLUDE_FROM_ALL SYSTEM)
endblock()

# ---------------------------------------------------------------------------------------------
# Dear ImGui (MIT), docking branch - immediate-mode UI. It has no build system of its own.
# ---------------------------------------------------------------------------------------------
stf_fetch(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.93.1-docking
    GIT_COMMIT 144727fad6ded3055d388dadc4072c9c25ee1891)

add_library(stf_imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp")
add_library(stf::imgui ALIAS stf_imgui)
target_include_directories(stf_imgui SYSTEM PUBLIC "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends")
target_compile_features(stf_imgui PUBLIC cxx_std_17)
target_link_libraries(stf_imgui PUBLIC glfw)
stf_apply_sanitizers(stf_imgui)

# ---------------------------------------------------------------------------------------------
# Typefaces for the interface (SIL Open Font License 1.1), compiled into the program. Each is
# two files out of a repository of many: a regular cut for text and a heavier one for
# headings. Both have the characters the interface prints (Latin, Greek letters, the signs
# for powers, micro and times) and figures that are all one width, so that numbers do not
# jitter as they change. STF_FONT_<name>_REGULAR, _HEAVY and _LICENSE are the paths.
#
#   plex  IBM Plex Sans 2.0.0 (IBM): a neutral technical sans, a little narrow.
#   b612  B612 1.008 (Airbus, Intactile Design, ENAC, Universite de Toulouse): drawn to be
#         read at a glance on the displays of an aircraft's cockpit; wide and open.
# ---------------------------------------------------------------------------------------------
if("plex" IN_LIST STF_FONT_LIST)
    set(_plex https://raw.githubusercontent.com/IBM/plex/2e90fe366fdc27c12682db13e5aa20ded3d90908)
    stf_fetch_file(STF_FONT_plex_REGULAR IBMPlexSans-Regular.ttf
        URL ${_plex}/packages/plex-sans/fonts/complete/ttf/IBMPlexSans-Regular.ttf
        SHA256 b47ebd72b5ce53b60f909033ff84d6fc12358cc147e2981f8c321ad3f36246b6)
    stf_fetch_file(STF_FONT_plex_HEAVY IBMPlexSans-SemiBold.ttf
        URL ${_plex}/packages/plex-sans/fonts/complete/ttf/IBMPlexSans-SemiBold.ttf
        SHA256 c51119b25f4a296da2b66edf3201b9aa1735091ed7efc1fca0313346f3851a4d)
    stf_fetch_file(STF_FONT_plex_LICENSE IBMPlex-LICENSE.txt
        URL ${_plex}/LICENSE.txt
        SHA256 7e6b2818edbd8f6a01ae80641cc8f16a51080d08fb4e532be3a0b6f74adb07da)
endif()
if("b612" IN_LIST STF_FONT_LIST)
    set(_b612 https://raw.githubusercontent.com/polarsys/b612/7b5a653a6ae2bb05479297fed05ddf8c212d5477)
    stf_fetch_file(STF_FONT_b612_REGULAR B612-Regular.ttf
        URL ${_b612}/fonts/ttf/B612-Regular.ttf
        SHA256 139dce659100a83bf95b48474696e448bee95631ef84fd3d0437ced2bf33cf73)
    stf_fetch_file(STF_FONT_b612_HEAVY B612-Bold.ttf
        URL ${_b612}/fonts/ttf/B612-Bold.ttf
        SHA256 91749541ac7b2c328b58832b7e2c4df809d7e2ba38d62a3a5aa3f8e38b271814)
    stf_fetch_file(STF_FONT_b612_LICENSE B612-OFL.txt
        URL ${_b612}/OFL.txt
        SHA256 a815f65bc72d90494b01842d3171f7cb0f9f935e023d9cc260904d221ef1064a)
endif()

# ---------------------------------------------------------------------------------------------
# ImPlot (MIT) - plots drawn with Dear ImGui, for the diagnostics. No build system of its own.
# ---------------------------------------------------------------------------------------------
stf_fetch(implot
    GIT_REPOSITORY https://github.com/epezent/implot.git
    GIT_TAG v1.1
    GIT_COMMIT 819f200639455a58b6b3d4156b70e4271aeb2d00)

add_library(stf_implot STATIC
    "${implot_SOURCE_DIR}/implot.cpp"
    "${implot_SOURCE_DIR}/implot_items.cpp")
add_library(stf::implot ALIAS stf_implot)
target_include_directories(stf_implot SYSTEM PUBLIC "${implot_SOURCE_DIR}")
target_compile_features(stf_implot PUBLIC cxx_std_17)
target_link_libraries(stf_implot PUBLIC stf_imgui)
stf_apply_sanitizers(stf_implot)

# ---------------------------------------------------------------------------------------------
# stb_image_write (public domain / MIT) - PNG encoder for screenshots. A single header; its
# implementation is compiled once, in third_party/stb_image_write.c. stb does not tag releases.
# ---------------------------------------------------------------------------------------------
stf_fetch(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_COMMIT 21866938dc8288aec83f31bb02e655a0d3847cd7)

add_library(stf_stb_image_write STATIC "${CMAKE_SOURCE_DIR}/third_party/stb_image_write.c")
add_library(stf::stb_image_write ALIAS stf_stb_image_write)
target_include_directories(stf_stb_image_write SYSTEM PUBLIC "${stb_SOURCE_DIR}")

# Compiles every target defined in `directory` and below it without warnings. For libraries
# that are built from their own sources here and are not ours to tidy.
function(stf_quiet_targets directory)
    get_property(_targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_target IN LISTS _targets)
        get_target_property(_type ${_target} TYPE)
        if(NOT _type STREQUAL "INTERFACE_LIBRARY" AND NOT _type STREQUAL "UTILITY")
            target_compile_options(${_target} PRIVATE -w)
        endif()
    endforeach()
    get_property(_subdirectories DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(_subdirectory IN LISTS _subdirectories)
        stf_quiet_targets("${_subdirectory}")
    endforeach()
endfunction()

# stf_place_dawn_runtime(<target>): puts what Dawn loads when a program starts beside a program
# that may draw with it: DXC on Windows (see Dawn below); nothing anywhere else. Programs are
# in the folder of the CMakeLists.txt that makes them, and each folder gets one copy, made
# before the first of its programs is linked.
function(stf_place_dawn_runtime target)
    if(NOT STF_DXC_DLLS)
        return()
    endif()
    file(RELATIVE_PATH _folder "${PROJECT_BINARY_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
    string(MAKE_C_IDENTIFIER "stf_dawn_runtime_${_folder}" _copy)
    if(NOT TARGET ${_copy})
        set(_placed "")
        foreach(_dll IN LISTS STF_DXC_DLLS)
            get_filename_component(_name "${_dll}" NAME)
            list(APPEND _placed "${CMAKE_CURRENT_BINARY_DIR}/${_name}")
        endforeach()
        add_custom_command(OUTPUT ${_placed}
            COMMAND "${CMAKE_COMMAND}" -E copy ${STF_DXC_DLLS} "${CMAKE_CURRENT_BINARY_DIR}"
            DEPENDS ${STF_DXC_DLLS}
            COMMENT "Putting DXC beside the programs in ${_folder}"
            VERBATIM)
        add_custom_target(${_copy} DEPENDS ${_placed})
    endif()
    add_dependencies(${target} ${_copy})
endfunction()

# ---------------------------------------------------------------------------------------------
# Dawn (BSD-3-Clause) - Google's implementation of WebGPU: one rendering API on top of Metal,
# Direct3D 12/11, Vulkan and OpenGL, with shader translation from WGSL. Only the native APIs
# listed in STF_GPU_APIS are compiled in.
# ---------------------------------------------------------------------------------------------
if("dawn" IN_LIST STF_RENDERER_LIST)
    stf_fetch(dawn
        GIT_REPOSITORY https://github.com/google/dawn.git
        GIT_TAG v20261211.183201
        GIT_COMMIT dbdf36e39da2587394fba324559ee99303de585a)

    # Map our API names onto Dawn's switches.
    set(_dawn_metal OFF)
    set(_dawn_d3d12 OFF)
    set(_dawn_d3d11 OFF)
    set(_dawn_vulkan OFF)
    set(_dawn_opengl OFF)
    set(_dawn_opengles OFF)
    foreach(_api IN LISTS STF_GPU_API_LIST)
        if(_api STREQUAL "opengl" AND WIN32)
            # Dawn has no desktop-OpenGL backend on Windows; Direct3D 11 is its fallback there.
            message(STATUS "Dawn: OpenGL is not available on Windows, skipping it for this renderer")
            continue()
        endif()
        set(_dawn_${_api} ON)
    endforeach()
    if(NOT (_dawn_metal OR _dawn_d3d12 OR _dawn_d3d11 OR _dawn_vulkan OR _dawn_opengl OR _dawn_opengles))
        message(FATAL_ERROR "STF_GPU_APIS leaves the Dawn renderer without any GPU API to use")
    endif()
    if(STF_BUNDLE_SOFTWARE_RENDERER)
        message(FATAL_ERROR
            "STF_BUNDLE_SOFTWARE_RENDERER=ON is not wired up yet (SwiftShader build). "
            "Software rendering through the operating system (WARP, Mesa) needs no switch.")
    endif()

    # Dawn's own source dependencies, at the commits its DEPS file pins. Only those needed for
    # the enabled APIs are downloaded, into the Dawn checkout in the dependency cache.
    set(_dawn_deps
        third_party/abseil-cpp
        third_party/jinja2
        third_party/markupsafe
        third_party/spirv-headers/src)
    if(_dawn_vulkan)
        list(APPEND _dawn_deps
            third_party/spirv-tools/src
            third_party/vulkan-headers/src
            third_party/vulkan-utility-libraries/src)
    endif()
    if(_dawn_opengl OR _dawn_opengles)
        list(APPEND _dawn_deps
            third_party/EGL-Registry/src
            third_party/OpenGL-Registry/src)
    endif()

    set(_dawn_deps_missing OFF)
    foreach(_dep IN LISTS _dawn_deps)
        if(NOT EXISTS "${dawn_SOURCE_DIR}/${_dep}/.git")
            set(_dawn_deps_missing ON)
        endif()
    endforeach()
    if(_dawn_deps_missing)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        message(STATUS "Downloading Dawn's dependencies")
        execute_process(
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/fetch_dawn_deps.py"
                    --dawn-dir "${dawn_SOURCE_DIR}" --git "${GIT_EXECUTABLE}" ${_dawn_deps}
            RESULT_VARIABLE _rc)
        if(NOT _rc EQUAL 0)
            message(FATAL_ERROR "Could not download Dawn's dependencies (see the messages above)")
        endif()
    endif()

    block()
        set(BUILD_SHARED_LIBS OFF)
        set(DAWN_BUILD_MONOLITHIC_LIBRARY STATIC) # one static library: webgpu_dawn
        set(DAWN_FETCH_DEPENDENCIES OFF)          # done above, selectively
        set(DAWN_ENABLE_INSTALL OFF)
        set(DAWN_BUILD_SAMPLES OFF)
        set(DAWN_BUILD_TESTS OFF)
        set(DAWN_BUILD_BENCHMARKS OFF)
        set(DAWN_BUILD_PROTOBUF OFF)
        set(DAWN_WERROR OFF)
        # Abseil, inside Dawn, sets its own C runtime on Windows: the DLL unless told otherwise.
        # Every library linked together has to use the same one.
        set(ABSL_MSVC_STATIC_RUNTIME ${STF_STATIC_RUNTIME})
        # Windows: the shader compiler (d3dcompiler_47.dll) and the Vulkan loader from System32,
        # where every Windows 10 and 11 has them. Otherwise Dawn looks for them beside each
        # program, where only its own build folder has a copy: none of ours, nor the package.
        set(DAWN_FORCE_SYSTEM_COMPONENT_LOAD ON)

        set(DAWN_ENABLE_METAL ${_dawn_metal})
        set(DAWN_ENABLE_D3D12 ${_dawn_d3d12})
        set(DAWN_ENABLE_D3D11 ${_dawn_d3d11})
        set(DAWN_ENABLE_VULKAN ${_dawn_vulkan})
        set(DAWN_ENABLE_DESKTOP_GL ${_dawn_opengl})
        set(DAWN_ENABLE_OPENGLES ${_dawn_opengles})
        set(DAWN_ENABLE_NULL OFF) # a backend that renders nothing; only useful for Dawn's tests
        set(DAWN_ENABLE_SWIFTSHADER OFF)
        set(DAWN_USE_GLFW ON)     # webgpu_glfw: creates a surface from a GLFW window

        set(TINT_BUILD_CMD_TOOLS OFF)
        set(TINT_BUILD_TESTS OFF)
        set(TINT_BUILD_BENCHMARKS OFF)
        set(TINT_BUILD_IR_BINARY OFF)
        set(TINT_BUILD_GLSL_VALIDATOR OFF)

        # Dawn can also offer its C++ API as a named module. Left off until we decide to
        # consume it that way; the headers are used instead.
        set(DAWN_SUPPORTS_CXX_MODULES OFF)

        add_subdirectory("${dawn_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_deps/dawn" EXCLUDE_FROM_ALL SYSTEM)
    endblock()

    # Windows: Direct3D 12 compiles Dawn's shaders with DXC, Microsoft's compiler for it, rather
    # than with FXC, the one for Direct3D 11, which takes minutes over the sheet's (DXC a fifth
    # of a second). Dawn's way to DXC is to build it from its sources, an LLVM of its own
    # (DAWN_USE_BUILT_DXC); but what it does with it is load dxcompiler.dll when it makes a
    # device, and Microsoft publishes that, built and signed, with each release of DXC. So Dawn
    # is compiled as if it had built DXC, and the release pinned here goes beside the programs
    # (stf_place_dawn_runtime) and into the package. A program without it beside it tells Dawn
    # to use FXC (src/gfx_dawn/adapters.cpp). Direct3D 11 has only FXC.
    #
    # dxcompiler.dll alone, which is open source (the LLVM Release License): from DXC 1.8.2502 on
    # it signs the shaders it compiles itself, as Direct3D asks, which before only dxil.dll did,
    # a library of Microsoft's own that is not open source. STF_DXC_DIRECTORY may name another
    # DXC (the Windows SDK's Redist/D3D/x64 has one); it is to be 1.8.2502 or newer.
    set(STF_DXC_DLLS "")
    if(WIN32 AND _dawn_d3d12)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64)$")
            set(_dxc_arch x64)
        elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$")
            set(_dxc_arch arm64)
        else()
            set(_dxc_arch "")
        endif()
        set(STF_DXC_DIRECTORY "" CACHE PATH
            "Windows: another DXC for Dawn on Direct3D 12, the folder of its dxcompiler.dll (1.8.2502 or newer); empty: the release this build pins, downloaded")
        set(_dxc_releases "https://github.com/microsoft/DirectXShaderCompiler/releases")
        set(_dxc_directory "${STF_DXC_DIRECTORY}")
        set(STF_DXC_LICENSE "${dawn_SOURCE_DIR}/third_party/directx-shader-compiler/LICENSE")
        if(NOT _dxc_directory AND _dxc_arch)
            stf_fetch_file(_dxc_archive dxc_2026_11_26.zip
                URL "${_dxc_releases}/download/v1.10.2611/dxc_2026_11_26.zip"
                SHA256 c3a3a2ae487b80907671eb2b141749a875fe316f50de228d1bf20eb96374f113)
            # The library for this machine's kind and its licence, taken out of the archive (whose
            # hash stf_fetch_file has just checked) at every configure, which takes a second, and
            # put in place when what is there differs: the copy in the cache is always the one the
            # hash vouches for, however it was changed since.
            set(_dxc_directory "${STF_DEPS_CACHE}/dxc-1.10.2611/${_dxc_arch}")
            set(_dxc_unpacked "${STF_DEPS_CACHE}/dxc-1.10.2611/unpacked")
            file(REMOVE_RECURSE "${_dxc_unpacked}")
            file(ARCHIVE_EXTRACT INPUT "${_dxc_archive}" DESTINATION "${_dxc_unpacked}"
                PATTERNS "bin/${_dxc_arch}/dxcompiler.dll" "LICENSE-LLVM.txt")
            file(MAKE_DIRECTORY "${_dxc_directory}")
            foreach(_dxc_file IN ITEMS "bin/${_dxc_arch}/dxcompiler.dll" "LICENSE-LLVM.txt")
                get_filename_component(_dxc_name "${_dxc_file}" NAME)
                file(SHA256 "${_dxc_unpacked}/${_dxc_file}" _dxc_wanted)
                set(_dxc_have "")
                if(EXISTS "${_dxc_directory}/${_dxc_name}")
                    file(SHA256 "${_dxc_directory}/${_dxc_name}" _dxc_have)
                endif()
                if(NOT _dxc_have STREQUAL _dxc_wanted)
                    file(COPY_FILE "${_dxc_unpacked}/${_dxc_file}" "${_dxc_directory}/${_dxc_name}")
                endif()
            endforeach()
            file(REMOVE_RECURSE "${_dxc_unpacked}")
            set(STF_DXC_LICENSE "${_dxc_directory}/LICENSE-LLVM.txt")
        endif()
        set(STF_DXC_VERSION "")
        if(_dxc_directory AND EXISTS "${_dxc_directory}/dxcompiler.dll")
            # Its version, which the library says of itself.
            file(TO_NATIVE_PATH "${_dxc_directory}/dxcompiler.dll" _dxc_native)
            execute_process(COMMAND powershell -NoProfile -NonInteractive -Command
                    "(Get-Item -LiteralPath '${_dxc_native}').VersionInfo.FileVersion"
                OUTPUT_VARIABLE _dxc_said ERROR_QUIET TIMEOUT 60)
            if(_dxc_said MATCHES "([0-9]+\\.[0-9]+\\.[0-9]+(\\.[0-9]+)?)")
                set(STF_DXC_VERSION "${CMAKE_MATCH_1}")
            endif()
        endif()
        if(NOT (_dxc_directory AND EXISTS "${_dxc_directory}/dxcompiler.dll"))
            message(STATUS "Dawn: no DXC (dxcompiler.dll) in '${_dxc_directory}', see STF_DXC_DIRECTORY; "
                           "Direct3D 12 compiles shaders with FXC, which takes minutes. DXC: ${_dxc_releases}")
        elseif(STF_DXC_VERSION AND STF_DXC_VERSION VERSION_LESS 1.8.2502)
            message(STATUS "Dawn: the DXC in ${_dxc_directory} is ${STF_DXC_VERSION}, which needs dxil.dll "
                           "to sign shaders; 1.8.2502 or newer does not (see STF_DXC_DIRECTORY). Direct3D 12 "
                           "compiles shaders with FXC, which takes minutes. DXC: ${_dxc_releases}")
        else()
            if(NOT STF_DXC_VERSION)
                message(WARNING "Dawn: cannot tell the version of ${_dxc_directory}/dxcompiler.dll; "
                                "if it is older than 1.8.2502, Direct3D 12 will reject the shaders it compiles")
            endif()
            set(STF_DXC_DLLS "${_dxc_directory}/dxcompiler.dll")
            foreach(_target IN ITEMS dawn_native dawn_native_objects dawn_platform)
                target_compile_definitions(${_target} PRIVATE DAWN_USE_BUILT_DXC)
            endforeach()
            message(STATUS "Dawn: Direct3D 12 compiles shaders with DXC ${STF_DXC_VERSION} from ${_dxc_directory}")
        endif()
    endif()
    # Dawn is not ours to tidy either. (At this version it uses names of Metal's that the
    # macOS 27 SDK calls deprecated: eight warnings in a build from nothing.)
    stf_quiet_targets("${dawn_SOURCE_DIR}")

    # ImGui's renderer binding for WebGPU, compiled against Dawn.
    add_library(stf_imgui_wgpu STATIC "${imgui_SOURCE_DIR}/backends/imgui_impl_wgpu.cpp")
    add_library(stf::imgui_wgpu ALIAS stf_imgui_wgpu)
    if(APPLE)
        # On Apple platforms this file includes Cocoa headers, which are Objective-C.
        set_source_files_properties("${imgui_SOURCE_DIR}/backends/imgui_impl_wgpu.cpp"
            PROPERTIES COMPILE_OPTIONS "-xobjective-c++")
    endif()
    target_compile_definitions(stf_imgui_wgpu PUBLIC IMGUI_IMPL_WEBGPU_BACKEND_DAWN)
    target_link_libraries(stf_imgui_wgpu PUBLIC stf_imgui dawn::webgpu_dawn)
    stf_apply_sanitizers(stf_imgui_wgpu)
endif()

# ---------------------------------------------------------------------------------------------
# bgfx (BSD-2-Clause) - a rendering library with back ends of its own for Metal, Direct3D 11
# and 12, Vulkan and OpenGL, and a shader language of its own that its tool shaderc compiles
# when the program is built. bgfx.cmake is its CMake build; bx and bimg are its base and image
# libraries. Those three tag no releases: they are pinned to the commits that this release of
# bgfx.cmake names. Only the back ends for the APIs listed in STF_GPU_APIS are compiled in.
# ---------------------------------------------------------------------------------------------
if("bgfx" IN_LIST STF_RENDERER_LIST)
    stf_fetch(bgfx_cmake
        GIT_REPOSITORY https://github.com/bkaradzic/bgfx.cmake.git
        GIT_TAG v1.175.9682-625
        GIT_COMMIT 9784f157d075413b13612c14c26d4c0893ab9f26)
    stf_fetch(bx
        GIT_REPOSITORY https://github.com/bkaradzic/bx.git
        GIT_COMMIT 65b866cbbfca746c6b58ed65e4ca08d1aee90e2d)
    stf_fetch(bimg
        GIT_REPOSITORY https://github.com/bkaradzic/bimg.git
        GIT_COMMIT 8ac8ecf85671fb4923bf8e4ca53c1af38563298a)
    stf_fetch(bgfx
        GIT_REPOSITORY https://github.com/bkaradzic/bgfx.git
        GIT_COMMIT 61b4c8ba29208d443000a970c15680b58a38b6e4)
    # bgfx.cmake is a project named bgfx, which makes bgfx_SOURCE_DIR mean its own directory
    # further down; this is the name for where bgfx itself is.
    set(STF_BGFX_SOURCE_DIR "${bgfx_SOURCE_DIR}")

    # Map our API names onto bgfx's switches. STF_BGFX_API_LIST is what bgfx ends up with.
    set(STF_BGFX_API_LIST "")
    set(_bgfx_switches "")
    foreach(_api IN LISTS STF_GPU_API_LIST)
        if(_api STREQUAL "metal")
            list(APPEND _bgfx_switches BGFX_CONFIG_RENDERER_METAL=1)
        elseif(_api STREQUAL "d3d12")
            list(APPEND _bgfx_switches BGFX_CONFIG_RENDERER_DIRECT3D12=1)
        elseif(_api STREQUAL "d3d11")
            list(APPEND _bgfx_switches BGFX_CONFIG_RENDERER_DIRECT3D11=1)
        elseif(_api STREQUAL "vulkan")
            list(APPEND _bgfx_switches BGFX_CONFIG_RENDERER_VULKAN=1)
        elseif(_api STREQUAL "opengl")
            list(APPEND _bgfx_switches BGFX_CONFIG_RENDERER_OPENGL=43) # the version bgfx needs: 4.3
        elseif(_api STREQUAL "opengles")
            if("opengl" IN_LIST STF_GPU_API_LIST)
                # One build of bgfx holds OpenGL or OpenGL ES, not both.
                message(STATUS "bgfx: OpenGL ES is left out because OpenGL is compiled in")
                continue()
            endif()
            list(APPEND _bgfx_switches BGFX_CONFIG_RENDERER_OPENGLES=30)
        endif()
        list(APPEND STF_BGFX_API_LIST ${_api})
    endforeach()
    if(NOT STF_BGFX_API_LIST)
        message(FATAL_ERROR "STF_GPU_APIS leaves the bgfx renderer without any GPU API to use")
    endif()
    if(STF_BUNDLE_SOFTWARE_RENDERER)
        message(FATAL_ERROR
            "STF_BUNDLE_SOFTWARE_RENDERER=ON: bgfx has no CPU renderer to bundle. "
            "Software rendering through the operating system (WARP, Mesa) needs no switch.")
    endif()

    block()
        set(CMAKE_POLICY_DEFAULT_CMP0077 NEW) # let the plain variables below override option()
        if(NOT POLICY CMP0218) # (newer CMake ignores this variable)
            set(CMAKE_WARN_DEPRECATED OFF)    # bgfx.cmake's own choice of policies, not ours
        endif()
        set(BUILD_SHARED_LIBS OFF)
        set(BX_DIR "${bx_SOURCE_DIR}")        # the sources fetched above; no download of its own
        set(BIMG_DIR "${bimg_SOURCE_DIR}")
        set(BGFX_DIR "${STF_BGFX_SOURCE_DIR}")
        set(BGFX_LIBRARY_TYPE STATIC)
        set(BGFX_BUILD_EXAMPLES OFF)
        set(BGFX_BUILD_TESTS OFF)
        set(BGFX_INSTALL OFF)
        set(BGFX_CUSTOM_TARGETS OFF)
        set(BGFX_BUILD_TOOLS ON)              # shaderc, which compiles our shaders
        set(BGFX_BUILD_TOOLS_SHADER ON)
        set(BGFX_BUILD_TOOLS_BIN2C OFF)
        set(BGFX_BUILD_TOOLS_GEOMETRY OFF)
        set(BGFX_BUILD_TOOLS_TEXTURE OFF)
        set(BGFX_CONFIG_MULTITHREADED OFF)    # draw on the thread that asks, as the Dawn renderer does
        set(BGFX_CONFIG_VIDEO OFF)            # no video decoding
        set(BGFX_CONFIG_RENDERER_WEBGPU OFF)
        # bgfx.cmake asks git how many commits bgfx has, which a pinned, shallow checkout cannot
        # tell (it warns). Without git it reads the number from bgfx's own version.h.
        set(CMAKE_DISABLE_FIND_PACKAGE_Git TRUE)
        set(GIT_FOUND FALSE)
        add_subdirectory("${bgfx_cmake_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_deps/bgfx" EXCLUDE_FROM_ALL SYSTEM)
    endblock()
    # Naming any back end tells bgfx to leave out all those not named.
    target_compile_definitions(bgfx PRIVATE ${_bgfx_switches})

    # bgfx and what its shader compiler is made of (glslang, SPIRV-Cross, ...) are not ours to
    # tidy: their warnings are left out of our build's output.
    stf_quiet_targets("${bgfx_cmake_SOURCE_DIR}")
    if(APPLE AND TARGET shaderc)
        # It names one of its libraries twice, which Apple's linker remarks on.
        target_link_options(shaderc PRIVATE LINKER:-no_warn_duplicate_libraries)
    endif()
endif()
