# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The engine in plain C: one header (include/stf/stf.h) and one library to link.
#
#   stf::c         static. Whoever links it links the C++ runtime as well, which CMake sees
#                  to for a target of a build that has C++ enabled.
#   stf::c_shared  libstf, shared (STF_C_API_SHARED). Needs nothing but itself: for programs
#                  in C built by other means, and for any language that loads C libraries.
set(_stf_c_include "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>" "$<INSTALL_INTERFACE:include>")

set(_stf_c_sources field.cpp library.cpp simulation.cpp support.cpp)

add_library(stf_c STATIC ${_stf_c_sources})
add_library(stf::c ALIAS stf_c)
target_include_directories(stf_c PUBLIC ${_stf_c_include})
target_compile_definitions(stf_c PRIVATE STF_BUILDING)
target_link_libraries(stf_c PRIVATE stf::engine Eigen3::Eigen)
set_target_properties(stf_c PROPERTIES EXPORT_NAME c)
stf_configure_target(stf_c)

if(STF_C_API_SHARED)
    # A shared library is made of the engine's static ones: they, and what they are built
    # on, have to be compiled so that they can go into one. (Only they: the renderers and
    # what those are built on stay as they are.)
    set(_stf_into_shared stf_core stf_kernels stf_dynamics stf_scenario stf_spacetime stf_sim stf_engine)
    if(TARGET hwy)
        list(APPEND _stf_into_shared hwy)
    endif()
    set_target_properties(${_stf_into_shared} PROPERTIES POSITION_INDEPENDENT_CODE ON)

    add_library(stf_c_shared SHARED ${_stf_c_sources})
    add_library(stf::c_shared ALIAS stf_c_shared)
    set_target_properties(stf_c_shared PROPERTIES
        OUTPUT_NAME stf
        EXPORT_NAME c_shared
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    target_include_directories(stf_c_shared PUBLIC ${_stf_c_include})
    target_compile_definitions(stf_c_shared PRIVATE STF_BUILDING PUBLIC STF_SHARED)
    target_link_libraries(stf_c_shared PRIVATE stf::engine Eigen3::Eigen)
    # Only the functions of the header are to be seen from outside: not the engine's own,
    # which come in from static libraries with the visibility they were compiled with.
    if(APPLE)
        target_link_options(stf_c_shared PRIVATE "LINKER:-exported_symbol,_stf_*")
    elseif(UNIX)
        target_link_options(stf_c_shared PRIVATE "LINKER:--exclude-libs,ALL")
    endif()
    stf_configure_target(stf_c_shared)
endif()
