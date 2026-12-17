// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <span>

export module stf.dynamics:clocks;

import stf.core;
import :state;

export namespace stf {

/// How much slower than coordinate time a clock at the centre of each body runs.
///
/// Writes, for each body, 1 - d(tau)/dt = (v^2/2 + w_ext) / c^2, where v is the body's speed
/// and w_ext = sum of GM/r over all the *other* bodies is their gravitational potential at the
/// body's centre. The first term is the slowing of a moving clock (special relativity), the
/// second that of a clock deep in a gravitational field (general relativity).
///
/// The body's own potential is left out. For the Earth this makes tau the geocentric coordinate
/// time TCG, and the long-term mean of the value is the IAU constant L_C (constants::L_C);
/// see IAU 2000 Resolution B1.5 and Soffel et al. 2003, AJ 126:2687. Terms of order 1/c^4,
/// about 1e-16 in the solar system, are neglected.
void clock_rate_offsets(std::span<const double> gm, const State& state, std::span<double> offsets,
                        double inverse_c2 = 1.0 / constants::c2);

} // namespace stf
