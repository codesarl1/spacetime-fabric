# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_test(stf_kernels_tests
    SOURCES
        test_field_kernels.cpp
        test_kernels.cpp
    DEPS
        stf::kernels)

# Lets the tests check what the build switches did: STF_SIMD selects the default kernel set,
# and STF_ENABLE_HIGHWAY and STF_ENABLE_XSIMD each add one.
set(_kernel_sets "scalar,eigen")
if(STF_ENABLE_HIGHWAY)
    string(APPEND _kernel_sets ",highway")
endif()
if(STF_ENABLE_XSIMD)
    string(APPEND _kernel_sets ",xsimd")
endif()
target_compile_definitions(stf_kernels_tests PRIVATE
    STF_EXPECTED_DEFAULT_KERNEL_SET="${STF_SIMD}"
    STF_EXPECTED_KERNEL_SETS="${_kernel_sets}")
