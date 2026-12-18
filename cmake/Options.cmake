# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Build switches. Every alternative integration is a switch so configurations can be compared,
# and so that a lean build compiles nothing it does not use.

set(STF_CXX_STANDARD 23 CACHE STRING "C++ standard for Spacetime Fabric's own targets")
set_property(CACHE STF_CXX_STANDARD PROPERTY STRINGS 23 26)

# Dawn, except on Windows, where it is bgfx (see below).
if(WIN32)
    set(_stf_default_renderers bgfx)
else()
    set(_stf_default_renderers dawn)
endif()
set(STF_RENDERERS "${_stf_default_renderers}" CACHE STRING
    "Rendering libraries to build: a ;-list of 'dawn' and 'bgfx', or 'none' for a headless build")
set(STF_GPU_APIS "auto" CACHE STRING
    "Native GPU APIs compiled into the rendering library: 'auto' (all this system has), 'native' (its own alone: Metal, Direct3D 12 or Vulkan) or a ;-list of metal, d3d12, d3d11, vulkan, opengl, opengles")
option(STF_BUNDLE_SOFTWARE_RENDERER
    "Build a CPU renderer (SwiftShader) into Dawn instead of relying on the OS-provided one" OFF)

set(STF_FONTS "plex;b612" CACHE STRING
    "Typefaces compiled into the interface: a ;-list of 'plex' (IBM Plex Sans) and 'b612' (B612), the first being the default; or 'none' for Dear ImGui's built-in one alone")

set(STF_EFFECTS "figures" CACHE STRING
    "What the motion can take into account beyond point masses, compiled in: a ;-list of 'figures' (the shapes of the Earth and the Sun), or 'none' for point masses alone")

set(STF_SIMD "eigen" CACHE STRING "Kernel implementation the application uses by default")
set_property(CACHE STF_SIMD PROPERTY STRINGS scalar eigen highway xsimd)
option(STF_ENABLE_HIGHWAY "Also build the Google Highway kernel variant" OFF)
option(STF_ENABLE_XSIMD "Also build the xsimd kernel variant" OFF)

option(STF_C_API_SHARED
    "Also build the engine's C interface as a shared library (libstf), for programs in other languages" ON)

option(STF_AUTOMATION
    "Build what lets another program drive Spacetime Fabric (JSON-RPC 2.0 and MCP; fetches nlohmann/json)" ON)

option(STF_STATIC_RUNTIME
    "Link the C++ runtime into the programs (Linux: LLVM's libc++; Windows: Microsoft's), so that they run where it is not installed" OFF)
option(STF_BUILD_TESTS "Build the test suites" ON)
option(STF_SANITIZE "Build Spacetime Fabric targets with AddressSanitizer and UBSan" OFF)
option(STF_OPTIMIZE_DEBUG
    "Lightly optimise (-O1) Spacetime Fabric targets in Debug builds: tests several times faster, debugging a little less exact" OFF)
option(STF_WARNINGS_AS_ERRORS "Treat warnings in Spacetime Fabric targets as errors" ON)

set(STF_DEPS_CACHE "${CMAKE_SOURCE_DIR}/.deps" CACHE PATH
    "Directory where dependency sources are downloaded once and shared by every build tree")

# ---------------------------------------------------------------------------------------------
# Validation and derived variables
# ---------------------------------------------------------------------------------------------

if(NOT STF_CXX_STANDARD MATCHES "^(23|26)$")
    message(FATAL_ERROR "STF_CXX_STANDARD must be 23 or 26, got '${STF_CXX_STANDARD}'")
endif()

# Renderers -> STF_RENDERER_LIST (possibly empty), STF_HAS_RENDERER
string(TOLOWER "${STF_RENDERERS}" _stf_renderers)
if(_stf_renderers STREQUAL "none" OR _stf_renderers STREQUAL "")
    set(STF_RENDERER_LIST "")
else()
    set(STF_RENDERER_LIST ${_stf_renderers})
    list(REMOVE_DUPLICATES STF_RENDERER_LIST)
    foreach(_r IN LISTS STF_RENDERER_LIST)
        if(NOT _r MATCHES "^(dawn|bgfx)$")
            message(FATAL_ERROR "STF_RENDERERS: unknown renderer '${_r}' (expected dawn, bgfx or none)")
        endif()
    endforeach()
    # On Windows bgfx comes first, the one used unless another is asked for. Dawn translates its
    # shaders for Direct3D when the program starts and compiles them there: with DXC, which the
    # build puts beside the programs for Direct3D 12, in a fifth of a second; with FXC, which is
    # all Direct3D 11 has and what Direct3D 12 falls back to without DXC, in minutes. bgfx
    # compiles its shaders when the program is built.
    if(WIN32 AND "bgfx" IN_LIST STF_RENDERER_LIST)
        list(REMOVE_ITEM STF_RENDERER_LIST bgfx)
        list(PREPEND STF_RENDERER_LIST bgfx)
    endif()
endif()
if(STF_RENDERER_LIST)
    set(STF_HAS_RENDERER ON)
else()
    set(STF_HAS_RENDERER OFF)
endif()

# Typefaces -> STF_FONT_LIST (possibly empty). They belong to the interface: a headless build has none.
string(TOLOWER "${STF_FONTS}" _stf_fonts)
if(_stf_fonts STREQUAL "none" OR _stf_fonts STREQUAL "" OR NOT STF_HAS_RENDERER)
    set(STF_FONT_LIST "")
else()
    set(STF_FONT_LIST ${_stf_fonts})
    list(REMOVE_DUPLICATES STF_FONT_LIST)
    foreach(_font IN LISTS STF_FONT_LIST)
        if(NOT _font MATCHES "^(plex|b612)$")
            message(FATAL_ERROR "STF_FONTS: unknown typeface '${_font}' (expected plex, b612 or none)")
        endif()
    endforeach()
endif()

# GPU APIs -> STF_GPU_API_LIST. Only APIs that exist on this OS may be requested, so a build
# never carries code for an API it cannot use.
if(APPLE)
    set(_stf_os_apis metal)
elseif(WIN32)
    set(_stf_os_apis d3d12 d3d11 vulkan opengl)
else()
    set(_stf_os_apis vulkan opengl opengles)
endif()

string(TOLOWER "${STF_GPU_APIS}" _stf_gpu_apis)
if(_stf_gpu_apis STREQUAL "auto" OR _stf_gpu_apis STREQUAL "")
    set(STF_GPU_API_LIST ${_stf_os_apis})
elseif(_stf_gpu_apis STREQUAL "native")
    list(GET _stf_os_apis 0 STF_GPU_API_LIST) # the first of the automatic order: the system's own
else()
    set(STF_GPU_API_LIST ${_stf_gpu_apis})
    list(REMOVE_DUPLICATES STF_GPU_API_LIST)
    foreach(_api IN LISTS STF_GPU_API_LIST)
        if(NOT _api IN_LIST _stf_os_apis)
            list(JOIN _stf_os_apis ", " _stf_os_apis_text)
            message(FATAL_ERROR
                "STF_GPU_APIS: '${_api}' is not available on this operating system "
                "(available here: ${_stf_os_apis_text})")
        endif()
    endforeach()
endif()

# Effects beyond point masses -> STF_EFFECT_LIST (possibly empty).
string(TOLOWER "${STF_EFFECTS}" _stf_effects)
if(_stf_effects STREQUAL "none" OR _stf_effects STREQUAL "")
    set(STF_EFFECT_LIST "")
else()
    set(STF_EFFECT_LIST ${_stf_effects})
    list(REMOVE_DUPLICATES STF_EFFECT_LIST)
    foreach(_effect IN LISTS STF_EFFECT_LIST)
        if(NOT _effect MATCHES "^(figures)$")
            message(FATAL_ERROR "STF_EFFECTS: unknown effect '${_effect}' (expected figures or none)")
        endif()
    endforeach()
endif()

# SIMD: selecting a library variant as the default implies building it.
if(NOT STF_SIMD MATCHES "^(scalar|eigen|highway|xsimd)$")
    message(FATAL_ERROR "STF_SIMD must be scalar, eigen, highway or xsimd, got '${STF_SIMD}'")
endif()
if(STF_SIMD STREQUAL "highway")
    set(STF_ENABLE_HIGHWAY ON CACHE BOOL "Also build the Google Highway kernel variant" FORCE)
elseif(STF_SIMD STREQUAL "xsimd")
    set(STF_ENABLE_XSIMD ON CACHE BOOL "Also build the xsimd kernel variant" FORCE)
endif()

# The kernel sets this build has, in the order the engine lists them.
set(STF_KERNEL_SETS scalar eigen)
if(STF_ENABLE_HIGHWAY)
    list(APPEND STF_KERNEL_SETS highway)
endif()
if(STF_ENABLE_XSIMD)
    list(APPEND STF_KERNEL_SETS xsimd)
endif()

function(stf_print_configuration)
    list(JOIN STF_RENDERER_LIST ", " _renderers)
    if(NOT _renderers)
        set(_renderers "none (headless)")
    endif()
    list(JOIN STF_GPU_API_LIST ", " _apis)
    message(STATUS "Spacetime Fabric ${PROJECT_VERSION}")
    message(STATUS "  compiler        : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
    message(STATUS "  C++ standard    : ${STF_CXX_STANDARD}")
    message(STATUS "  build type      : ${CMAKE_BUILD_TYPE}")
    message(STATUS "  renderers       : ${_renderers}")
    if(STF_HAS_RENDERER)
        message(STATUS "  GPU APIs        : ${_apis}")
        message(STATUS "  CPU renderer    : ${STF_BUNDLE_SOFTWARE_RENDERER}")
        list(JOIN STF_FONT_LIST ", " _fonts)
        if(NOT _fonts)
            set(_fonts "none (Dear ImGui's built-in one)")
        endif()
        message(STATUS "  typefaces       : ${_fonts}")
    endif()
    list(JOIN STF_EFFECT_LIST ", " _effects)
    if(NOT _effects)
        set(_effects "none (point masses alone)")
    endif()
    message(STATUS "  effects         : ${_effects}")
    message(STATUS "  SIMD default    : ${STF_SIMD} (highway=${STF_ENABLE_HIGHWAY}, xsimd=${STF_ENABLE_XSIMD})")
    message(STATUS "  automation      : ${STF_AUTOMATION}")
    message(STATUS "  static runtime  : ${STF_STATIC_RUNTIME}")
    if(STF_SANITIZE AND NOT STF_SANITIZERS_USED)
        message(STATUS "  sanitizers      : not on Windows (LLVM's need the release C runtime)")
    else()
        message(STATUS "  sanitizers      : ${STF_SANITIZE}")
    endif()
    message(STATUS "  optimised Debug : ${STF_OPTIMIZE_DEBUG}")
    message(STATUS "  tests           : ${STF_BUILD_TESTS}")
endfunction()
