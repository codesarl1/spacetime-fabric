# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

stf_add_test(stf_icon_tests
    SOURCES
        test_icon.cpp
    DEPS
        stf::icon)
target_compile_definitions(stf_icon_tests PRIVATE STF_ICON_DRAWING="${PROJECT_SOURCE_DIR}/docs/icon.svg")
