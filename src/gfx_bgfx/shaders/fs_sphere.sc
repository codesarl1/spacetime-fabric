// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

$input v_normal, v_relative, v_color0, v_emissive

#include "frame.sh"

void main()
{
	vec3 normal = normalize(v_normal);
	vec3 to_viewer = towards_viewer(v_relative);
	// Without a light in the scene, bodies are lit from the camera.
	vec3 to_light = to_viewer;
	if (u_light.w > 0.5)
	{
		to_light = normalize(u_light.xyz - v_relative);
	}
	vec3 base = to_linear(v_color0.rgb);
	float ambient = 0.06; // keeps night sides from vanishing against the background
	vec3 lit = base * (ambient + (1.0 - ambient) * max(dot(normal, to_light), 0.0));
	// A glowing body: full brightness at the centre of its disc, darker towards the limb.
	vec3 glowing = base * (0.6 + 0.4 * max(dot(normal, to_viewer), 0.0));
	gl_FragColor = vec4(to_srgb(mix(lit, glowing, v_emissive)), 1.0);
}
