// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What the vertex shaders hand to the fragment shaders, and what they read from the vertex
// and instance buffers. One list for all shaders; each names what it uses.

vec3 v_normal    : NORMAL    = vec3(0.0, 0.0, 1.0);
vec3 v_relative  : TEXCOORD0 = vec3(0.0, 0.0, 0.0);
vec4 v_color0    : COLOR0    = vec4(1.0, 1.0, 1.0, 1.0);
float v_emissive : TEXCOORD1 = 0.0;
vec2 v_local     : TEXCOORD2 = vec2(0.0, 0.0);
vec2 v_texcoord0 : TEXCOORD3 = vec2(0.0, 0.0);
float v_ball     : TEXCOORD4 = 0.0;

vec3 a_position  : POSITION;
vec3 a_normal    : NORMAL;
vec2 a_texcoord0 : TEXCOORD0;
vec4 a_color0    : COLOR0;
vec4 i_data0     : TEXCOORD31;
vec4 i_data1     : TEXCOORD30;
vec4 i_data2     : TEXCOORD29;
vec4 i_data3     : TEXCOORD28;
