# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The renderers of this build behind one door: see renderers.cppm.
set(_renderer_libraries "")
set(_have_dawn 0)
set(_have_bgfx 0)
set(_bgfx_first 0)
if("dawn" IN_LIST STF_RENDERER_LIST)
    list(APPEND _renderer_libraries stf::gfx_dawn)
    set(_have_dawn 1)
endif()
if("bgfx" IN_LIST STF_RENDERER_LIST)
    list(APPEND _renderer_libraries stf::gfx_bgfx)
    set(_have_bgfx 1)
    list(GET STF_RENDERER_LIST 0 _first)
    if(_first STREQUAL "bgfx")
        set(_bgfx_first 1)
    endif()
endif()

stf_add_library(renderers
    MODULES
        renderers.cppm
    SOURCES
        renderers.cpp
    DEPS
        stf::gfx
    PRIVATE_DEPS
        ${_renderer_libraries})
target_compile_definitions(stf_renderers PRIVATE
    STF_HAVE_DAWN=${_have_dawn}
    STF_HAVE_BGFX=${_have_bgfx}
    STF_BGFX_FIRST=${_bgfx_first})
