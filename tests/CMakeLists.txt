# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

include(Catch)

add_subdirectory(portability)
add_subdirectory(core)
add_subdirectory(kernels)
add_subdirectory(dynamics)
add_subdirectory(scenario)
add_subdirectory(spacetime)
add_subdirectory(sim)
add_subdirectory(capi)
add_subdirectory(cli)
add_subdirectory(gfx)
add_subdirectory(view)
if(TARGET stf_control)
    add_subdirectory(control)
endif()
add_subdirectory(integration)
add_subdirectory(bench)
add_subdirectory(package)

if(TARGET stf_renderers)
    add_subdirectory(renderers)
endif()
if(TARGET stf_ui)
    add_subdirectory(ui)
endif()
if(TARGET stf_icon)
    add_subdirectory(icon)
endif()
if(TARGET spacetime_fabric)
    add_subdirectory(app)
endif()
