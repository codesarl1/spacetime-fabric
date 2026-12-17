// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The tests of what a renderer draws are compiled once for each rendering library in the
// build, with STF_TEST_RENDERER set to its name ("dawn", "bgfx"): every library is held to
// the same pictures.
#pragma once

#ifndef STF_TEST_RENDERER
#  error "STF_TEST_RENDERER must name the rendering library these tests are compiled for"
#endif

// The tag of the test cases of that library, e.g. [gfx_dawn].
#define STF_RENDERER_TAG "[gfx_" STF_TEST_RENDERER "]"
