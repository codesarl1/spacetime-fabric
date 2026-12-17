// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.spacetime - the gravitational field as geometry: the metric of spacetime around the
// bodies, what it does to clocks and to neighbouring free particles, and how it is turned into
// the "fabric" that is drawn.
//
// The metric is the first post-Newtonian one recommended by the International Astronomical
// Union for the solar system (IAU 2000 Resolutions B1.3 and B1.5; Soffel et al. 2003,
// AJ 126:2687), in barycentric harmonic coordinates (ct, x, y, z) with signature (-,+,+,+):
//
//   g_00 = -1 + 2 w / c^2 - 2 beta w^2 / c^4
//   g_0i = -2 (1 + gamma) w_i / c^3
//   g_ij = (1 + 2 gamma w / c^2) delta_ij
//
// where w is the scalar potential (Newtonian potential plus corrections of order 1/c^2) and
// w_i the vector potential of the moving masses. beta = gamma = 1 is general relativity. The
// bodies of stf.dynamics move on the geodesics of this metric; a test checks that.
export module stf.spacetime;

export import :fabric;
export import :field;
export import :metric;
export import :shells;
