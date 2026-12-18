# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Tests of the renderer-neutral graphics code. They need no GPU.
stf_add_test(stf_gfx_tests
    SOURCES
        test_camera.cpp
        test_kept_shaders.cpp
        test_lattice.cpp
        test_mesh.cpp
        test_renderer_names.cpp
        test_scene.cpp
        test_sheet.cpp
        test_shells.cpp
    DEPS
        stf::gfx
        stf::spacetime)
