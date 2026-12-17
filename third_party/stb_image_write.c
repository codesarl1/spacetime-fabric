/*
 * Copyright (c) 2026 Jaydeep Saravaiya
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

/* Compiles the implementation of stb_image_write, a single-header PNG encoder.
 * The header itself is downloaded at a pinned commit; see cmake/RendererDependencies.cmake. */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
