# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Third-party dependencies.
#
# Every dependency is compiled from source as a static library (or is header-only), pinned to a
# release tag *and* the commit that tag pointed to when it was chosen. Sources are downloaded
# once into STF_DEPS_CACHE and shared by all build trees. A dependency is only downloaded when a
# build switch needs it.

find_package(Git REQUIRED)

# stf_fetch(<name> GIT_REPOSITORY <url> [GIT_TAG <tag>] GIT_COMMIT <sha>)
#
# Makes the sources of <name> available and sets <name>_SOURCE_DIR in the caller's scope.
# With GIT_TAG the checkout is a shallow clone of that tag, rejected if the tag no longer points
# at the pinned commit. Without it (for projects that do not tag releases) the pinned commit is
# fetched directly.
function(stf_fetch name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "GIT_REPOSITORY;GIT_TAG;GIT_COMMIT" "")
    if(NOT ARG_GIT_REPOSITORY OR NOT ARG_GIT_COMMIT)
        message(FATAL_ERROR "stf_fetch(${name}): GIT_REPOSITORY and GIT_COMMIT are required")
    endif()
    if(NOT ARG_GIT_TAG)
        string(SUBSTRING "${ARG_GIT_COMMIT}" 0 12 ARG_GIT_TAG) # label for messages only
        set(_by_commit ON)
    else()
        set(_by_commit OFF)
    endif()

    string(SUBSTRING "${ARG_GIT_COMMIT}" 0 12 _short)
    set(_src "${STF_DEPS_CACHE}/${name}-${_short}")
    set(_marker "${_src}/.stf-fetched")

    if(NOT EXISTS "${_marker}")
        message(STATUS "Downloading ${name} ${ARG_GIT_TAG}")
        file(REMOVE_RECURSE "${_src}")
        file(MAKE_DIRECTORY "${STF_DEPS_CACHE}")
        if(_by_commit)
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" init --quiet "${_src}"
                COMMAND_ERROR_IS_FATAL ANY)
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" -C "${_src}" fetch --quiet --depth 1
                        "${ARG_GIT_REPOSITORY}" "${ARG_GIT_COMMIT}"
                RESULT_VARIABLE _rc
                ERROR_VARIABLE _err)
            if(_rc EQUAL 0)
                execute_process(
                    COMMAND "${GIT_EXECUTABLE}" -C "${_src}" -c advice.detachedHead=false
                            checkout --quiet FETCH_HEAD
                    RESULT_VARIABLE _rc
                    ERROR_VARIABLE _err)
            endif()
        else()
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" -c advice.detachedHead=false clone --quiet --depth 1
                        --branch "${ARG_GIT_TAG}" "${ARG_GIT_REPOSITORY}" "${_src}"
                RESULT_VARIABLE _rc
                ERROR_VARIABLE _err)
        endif()
        if(NOT _rc EQUAL 0)
            file(REMOVE_RECURSE "${_src}")
            message(FATAL_ERROR "Could not download ${name} ${ARG_GIT_TAG} from ${ARG_GIT_REPOSITORY}:\n${_err}")
        endif()
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${_src}" rev-parse HEAD
            OUTPUT_VARIABLE _head
            OUTPUT_STRIP_TRAILING_WHITESPACE)
        if(NOT _head STREQUAL ARG_GIT_COMMIT)
            file(REMOVE_RECURSE "${_src}")
            message(FATAL_ERROR
                "${name}: ${ARG_GIT_TAG} resolved to ${_head}, but ${ARG_GIT_COMMIT} is pinned. "
                "If a tag was moved upstream, review the change before updating the pin.")
        endif()
        file(WRITE "${_marker}" "${ARG_GIT_TAG} ${ARG_GIT_COMMIT}\n")
    endif()

    set(${name}_SOURCE_DIR "${_src}" PARENT_SCOPE)
endfunction()

# stf_fetch_file(<variable> <name> URL <url> SHA256 <hash>)
#
# Makes one file available, for a dependency that is a file or two out of a large repository,
# and sets <variable> to its path in the caller's scope. The file is downloaded once into
# STF_DEPS_CACHE under a directory named by its hash, and is rejected unless it has that
# hash: point the URL at a pinned commit, and the hash pins the bytes.
function(stf_fetch_file variable name)
    cmake_parse_arguments(PARSE_ARGV 2 ARG "" "URL;SHA256" "")
    if(NOT ARG_URL OR NOT ARG_SHA256)
        message(FATAL_ERROR "stf_fetch_file(${name}): URL and SHA256 are required")
    endif()
    string(SUBSTRING "${ARG_SHA256}" 0 12 _short)
    set(_path "${STF_DEPS_CACHE}/files-${_short}/${name}")
    if(EXISTS "${_path}")
        file(SHA256 "${_path}" _found)
        if(NOT _found STREQUAL ARG_SHA256)
            file(REMOVE "${_path}") # damaged or tampered with: fetch it again
        endif()
    endif()
    if(NOT EXISTS "${_path}")
        message(STATUS "Downloading ${name}")
        file(DOWNLOAD "${ARG_URL}" "${_path}.part" STATUS _status TLS_VERIFY ON)
        list(GET _status 0 _code)
        if(NOT _code EQUAL 0)
            list(GET _status 1 _why)
            file(REMOVE "${_path}.part")
            message(FATAL_ERROR "Could not download ${name} from ${ARG_URL}: ${_why}")
        endif()
        file(SHA256 "${_path}.part" _found)
        if(NOT _found STREQUAL ARG_SHA256)
            file(REMOVE "${_path}.part")
            message(FATAL_ERROR
                "${name}: what ${ARG_URL} sent has the SHA-256 ${_found}, but ${ARG_SHA256} is pinned. "
                "If the file was changed upstream, review the change before updating the pin.")
        endif()
        file(RENAME "${_path}.part" "${_path}")
    endif()
    set(${variable} "${_path}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------------------------
# Eigen (MPL-2.0) - vectors, small matrices, decompositions. Header-only, so we define the
# target ourselves instead of running Eigen's own build (which adds tests and docs targets).
# ---------------------------------------------------------------------------------------------
stf_fetch(eigen
    GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
    GIT_TAG 5.0.1
    GIT_COMMIT bc3b39870ecb690a623a3f49149a358b95c5781d)

add_library(stf_eigen INTERFACE)
add_library(Eigen3::Eigen ALIAS stf_eigen)
# (Installed with the engine, whose interfaces are written with it: see cmake/Install.cmake.)
target_include_directories(stf_eigen SYSTEM INTERFACE
    "$<BUILD_INTERFACE:${eigen_SOURCE_DIR}>" "$<INSTALL_INTERFACE:include/stf/eigen3>")
set_target_properties(stf_eigen PROPERTIES EXPORT_NAME eigen)
target_compile_definitions(stf_eigen INTERFACE EIGEN_MPL2_ONLY)

# ---------------------------------------------------------------------------------------------
# Highway (Apache-2.0 or BSD-3-Clause) - SIMD with the instruction set chosen at run time.
# Only its core library is built: no tests, examples or contributed algorithms.
# ---------------------------------------------------------------------------------------------
if(STF_ENABLE_HIGHWAY)
    stf_fetch(highway
        GIT_REPOSITORY https://github.com/google/highway.git
        GIT_TAG 1.4.0
        GIT_COMMIT 2607d3b5b0113992fe84d3848859eae13b3b52c1)

    # Highway declares its switches as cache entries, which would replace plain variables.
    set(HWY_ENABLE_TESTS OFF CACHE INTERNAL "")
    set(HWY_ENABLE_EXAMPLES OFF CACHE INTERNAL "")
    set(HWY_ENABLE_CONTRIB OFF CACHE INTERNAL "")
    set(HWY_ENABLE_INSTALL OFF CACHE INTERNAL "")
    # Highway asks whether atomics need a library by compiling a test as C++11, which
    # Microsoft's standard library refuses; on Windows they never need one.
    if(CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC" OR MSVC)
        set(ATOMICS_LOCK_FREE_INSTRUCTIONS TRUE CACHE INTERNAL "")
    endif()
    block()
        set(CMAKE_POLICY_DEFAULT_CMP0077 NEW) # let the plain variable below override option()
        set(BUILD_SHARED_LIBS OFF)
        if(NOT POLICY CMP0218) # (newer CMake ignores this variable)
            set(CMAKE_WARN_DEPRECATED OFF) # its build file asks for an old CMake policy; not ours to fix
        endif()
        add_subdirectory("${highway_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_deps/highway" EXCLUDE_FROM_ALL SYSTEM)
    endblock()
endif()

# ---------------------------------------------------------------------------------------------
# xsimd (BSD-3-Clause) - SIMD with the instruction set fixed by the compiler flags. Header-only.
# ---------------------------------------------------------------------------------------------
if(STF_ENABLE_XSIMD)
    stf_fetch(xsimd
        GIT_REPOSITORY https://github.com/xtensor-stack/xsimd.git
        GIT_TAG 14.3.0
        GIT_COMMIT e88a72831858123924f7118f345dfe5d70d95991)

    add_library(stf_xsimd INTERFACE)
    add_library(stf::xsimd ALIAS stf_xsimd)
    target_include_directories(stf_xsimd SYSTEM INTERFACE "$<BUILD_INTERFACE:${xsimd_SOURCE_DIR}/include>")
    set_target_properties(stf_xsimd PROPERTIES EXPORT_NAME xsimd)
endif()

# ---------------------------------------------------------------------------------------------
# nlohmann/json (MIT) - JSON, for the messages of the automation module. Header-only; the one
# header that holds all of it is used.
# ---------------------------------------------------------------------------------------------
if(STF_AUTOMATION)
    stf_fetch(nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.12.0
        GIT_COMMIT 55f93686c01528224f448c19128836e7df245f72)

    add_library(stf_json INTERFACE)
    add_library(stf::json ALIAS stf_json)
    target_include_directories(stf_json SYSTEM INTERFACE "$<BUILD_INTERFACE:${nlohmann_json_SOURCE_DIR}/single_include>")
endif()

# ---------------------------------------------------------------------------------------------
# Catch2 (BSL-1.0) - test framework and micro-benchmarks.
# ---------------------------------------------------------------------------------------------
if(STF_BUILD_TESTS)
    stf_fetch(catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.16.1
        GIT_COMMIT 08092139210881f01a34e60c5f2fd6afa0ea4024)

    block()
        # Build Catch2 with the same standard as the tests that use it, so both sides agree on
        # which standard-library types Catch2 can print.
        set(CMAKE_CXX_STANDARD ${STF_CXX_STANDARD})
        set(CMAKE_CXX_STANDARD_REQUIRED ON)
        set(CMAKE_CXX_EXTENSIONS OFF)
        set(CATCH_INSTALL_DOCS OFF)
        set(CATCH_INSTALL_EXTRAS OFF)
        add_subdirectory("${catch2_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_deps/catch2" EXCLUDE_FROM_ALL SYSTEM)
    endblock()
    stf_apply_sanitizers(Catch2)
    stf_apply_sanitizers(Catch2WithMain)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()

# ---------------------------------------------------------------------------------------------
# Windowing, UI and rendering libraries - only in builds with a renderer.
# ---------------------------------------------------------------------------------------------
if(STF_HAS_RENDERER)
    include(RendererDependencies)
endif()
