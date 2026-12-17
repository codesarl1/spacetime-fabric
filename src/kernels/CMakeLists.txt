# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_library(kernels
    MODULES
        kernels.cppm
    SOURCES
        eigen.cpp
        registry.cpp
        scalar.cpp
    DEPS
        stf::core
        Eigen3::Eigen)

# The kernel set the application uses unless told otherwise at run time.
target_compile_definitions(stf_kernels PRIVATE STF_DEFAULT_KERNEL_SET="${STF_SIMD}")

# Kernel sets written with SIMD libraries. Their implementations are ordinary source files
# (see simd_abi.hpp); simd_glue.cpp is the unit of the module that offers them.
if(STF_ENABLE_HIGHWAY OR STF_ENABLE_XSIMD)
    target_sources(stf_kernels PRIVATE simd_glue.cpp)
    # simd_kernels.inc, and for Highway the source file that includes itself.
    # (For building it here only: an installed copy's interface needs none of it.)
    target_include_directories(stf_kernels PRIVATE "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>")
endif()
if(STF_ENABLE_HIGHWAY)
    target_sources(stf_kernels PRIVATE highway_kernels.cpp)
    target_compile_definitions(stf_kernels PRIVATE STF_HAVE_HIGHWAY=1)
    target_link_libraries(stf_kernels PRIVATE hwy)
endif()
if(STF_ENABLE_XSIMD)
    target_sources(stf_kernels PRIVATE xsimd_kernels.cpp)
    target_compile_definitions(stf_kernels PRIVATE STF_HAVE_XSIMD=1)
    target_link_libraries(stf_kernels PRIVATE stf::xsimd)
endif()
