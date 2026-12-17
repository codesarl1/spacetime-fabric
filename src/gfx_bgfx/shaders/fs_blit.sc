// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input v_texcoord0

#include <bgfx_shader.sh>

SAMPLER2D(s_scene, 0);

void main()
{
	gl_FragColor = vec4(texture2D(s_scene, v_texcoord0).rgb, 1.0);
}
