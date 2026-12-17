// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The engine under one name: everything of Spacetime Fabric that computes, and nothing that
// draws. A program that displays the result itself (or not at all) imports this and links
// stf::engine.
//
//   stf.core       constants, time, vectors and arrays of them
//   stf.kernels    the inner loops, in each of their implementations
//   stf.dynamics   the laws of gravity, the integrators, what is conserved, orbits
//   stf.scenario   bodies, built-in scenarios, scenario files
//   stf.spacetime  the metric and its potentials, the mappings of the sheet and the lattice,
//                  the shells
//   stf.sim        a scenario being simulated, step by step
export module stf.engine;

export import stf.core;
export import stf.dynamics;
export import stf.kernels;
export import stf.scenario;
export import stf.sim;
export import stf.spacetime;
