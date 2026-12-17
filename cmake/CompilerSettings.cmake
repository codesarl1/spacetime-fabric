# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Compiler configuration for Spacetime Fabric's own targets.
#
# Nothing here is applied globally: third-party libraries keep their own language standard and
# warning settings. Our targets opt in through stf_configure_target().

if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
    message(FATAL_ERROR
        "Apple's clang cannot build this project: it ships with C++20 modules disabled and "
        "without clang-scan-deps. Use upstream LLVM (`brew install llvm ninja`) through a "
        "preset: cmake --preset dev")
elseif(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    message(WARNING
        "Spacetime Fabric is developed and tested with upstream Clang. "
        "${CMAKE_CXX_COMPILER_ID} is not a supported compiler yet; expect to fix things.")
endif()

# Only our own targets are scanned for module dependencies (see stf_configure_target).
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    # clang-cl: GNU-style flags have to be forwarded with /clang:
    set(_stf_warnings /W4)
    set(_stf_werror /WX)
    set(_stf_fp_flags /clang:-ffp-contract=off)
    set(_stf_debug_optimization /clang:-O1)
else()
    set(_stf_warnings
        -Wall -Wextra -Wpedantic
        -Wshadow -Wconversion -Wdouble-promotion
        -Wimplicit-fallthrough -Wnon-virtual-dtor -Woverloaded-virtual
        -Wnull-dereference -Wunused)
    set(_stf_werror -Werror)
    # Accuracy rule: results must not depend on whether the compiler decides to fuse a
    # multiply and an add. No implicit FMA contraction, and never -ffast-math.
    set(_stf_fp_flags -ffp-contract=off)
    set(_stf_debug_optimization -O1)
endif()

set(_stf_sanitizer_flags -fsanitize=address,undefined -fno-omit-frame-pointer
    -fno-sanitize-recover=undefined)

# Sanitizer flags only. Used for third-party code that exchanges standard containers with our
# sanitized code (Catch2), so that container annotations stay consistent.
function(stf_apply_sanitizers target)
    if(STF_SANITIZE AND NOT CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        get_target_property(_type ${target} TYPE)
        if(_type STREQUAL "INTERFACE_LIBRARY")
            return()
        endif()
        target_compile_options(${target} PRIVATE ${_stf_sanitizer_flags})
        target_link_options(${target} PUBLIC ${_stf_sanitizer_flags})
        # Microsoft's standard library marks the memory of its containers (strings, vectors,
        # optionals) for AddressSanitizer, and the linker refuses objects that disagree on it;
        # the libraries we use are not built with the sanitizer, so the marking is left out (the
        # sanitizer still checks everything else).
        if(CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
            target_compile_definitions(${target} PRIVATE _DISABLE_STL_ANNOTATION)
        endif()
    endif()
endfunction()

# Standard, module scanning, warnings, floating-point rules and sanitizers for one of our targets.
function(stf_configure_target target)
    target_compile_features(${target} PUBLIC cxx_std_${STF_CXX_STANDARD})
    set_target_properties(${target} PROPERTIES
        CXX_STANDARD ${STF_CXX_STANDARD}
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        CXX_SCAN_FOR_MODULES ON)
    # The warnings are for building it here. A program outside this build that imports an
    # installed module compiles its interface again, with the options recorded for it: the
    # floating-point rule has to be among those, our warnings must not be (they would be
    # held against that program's own command line).
    target_compile_options(${target} PRIVATE "$<BUILD_INTERFACE:${_stf_warnings}>" ${_stf_fp_flags})
    if(STF_OPTIMIZE_DEBUG)
        # Unoptimised code with the sanitizers' checks is a hundred times slower than a
        # release build (Eigen's expressions most of all, which are made to be inlined). The
        # first level of optimisation gives most of that back and keeps the checks, the
        # assertions and usable stack traces. It does not change results: the rules above hold
        # at every level. Third-party libraries are left as their build type has them.
        target_compile_options(${target} PRIVATE "$<BUILD_INTERFACE:$<$<CONFIG:Debug>:${_stf_debug_optimization}>>")
    endif()
    if(STF_WARNINGS_AS_ERRORS)
        target_compile_options(${target} PRIVATE "$<BUILD_INTERFACE:${_stf_werror}>")
    endif()
    # Microsoft's C library calls standard functions such as std::getenv unsafe and offers
    # replacements of its own, which other platforms do not have; the standard ones are used.
    if(CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC" OR MSVC)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    stf_apply_sanitizers(${target})
endfunction()
