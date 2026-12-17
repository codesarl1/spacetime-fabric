// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Parametrised post-Newtonian (PPN) parameters.
export module stf.core:ppn;

export namespace stf {

/// The two Eddington-Robertson-Schiff parameters that distinguish metric theories of gravity
/// at first post-Newtonian order. General relativity is beta = gamma = 1.
///
///   gamma - how much space curvature unit mass produces
///   beta  - how non-linear the superposition of gravity is
///
/// They are kept as parameters (as JPL does in its ephemeris equations) so that the effect of
/// each can be shown; measured values agree with 1 to about 1e-5 (Cassini, lunar laser ranging).
struct PpnParameters {
    double beta = 1.0;
    double gamma = 1.0;

    friend bool operator==(const PpnParameters&, const PpnParameters&) = default;
};

} // namespace stf
