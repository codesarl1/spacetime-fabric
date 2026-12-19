# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

add_subdirectory(core)
add_subdirectory(kernels)
add_subdirectory(dynamics)
add_subdirectory(scenario)
add_subdirectory(spacetime)
add_subdirectory(sim)

# The engine as others use it: under one name and in C.
add_subdirectory(engine)
add_subdirectory(capi)

add_subdirectory(gfx)
add_subdirectory(view)

# Driven by a program instead of a person: needs no window either.
if(STF_AUTOMATION)
    add_subdirectory(control)
endif()

# From the command line.
add_subdirectory(cli)

# What needs a window and a GPU: only in builds with a renderer.
if("dawn" IN_LIST STF_RENDERER_LIST)
    add_subdirectory(gfx_dawn)
endif()
if("bgfx" IN_LIST STF_RENDERER_LIST)
    add_subdirectory(gfx_bgfx)
endif()
if(STF_HAS_RENDERER)
    add_subdirectory(renderers)
    add_subdirectory(ui)
    add_subdirectory(icon)
    add_subdirectory(app)
endif()
