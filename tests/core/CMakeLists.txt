# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_test(stf_core_tests
    SOURCES
        test_compensated_sum.cpp
        test_constants.cpp
        test_credits.cpp
        test_time.cpp
        test_types.cpp
    DEPS
        stf::core)

# What the build contains, for the test of the notices.
set(_stf_has_dawn OFF)
set(_stf_has_bgfx OFF)
if("dawn" IN_LIST STF_RENDERER_LIST)
    set(_stf_has_dawn ON)
endif()
if("bgfx" IN_LIST STF_RENDERER_LIST)
    set(_stf_has_bgfx ON)
endif()
target_compile_definitions(stf_core_tests PRIVATE
    STF_TEST_HIGHWAY=$<BOOL:${STF_ENABLE_HIGHWAY}>
    STF_TEST_XSIMD=$<BOOL:${STF_ENABLE_XSIMD}>
    STF_TEST_AUTOMATION=$<BOOL:${STF_AUTOMATION}>
    STF_TEST_RENDERER=$<BOOL:${STF_HAS_RENDERER}>
    STF_TEST_DAWN=$<BOOL:${_stf_has_dawn}>
    STF_TEST_BGFX=$<BOOL:${_stf_has_bgfx}>)
