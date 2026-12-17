// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.sim - running a scenario: the simulation with its fixed physics step, the record of
// where the bodies have been, and the pacing that ties simulated time to real time.
//
// Nothing here needs a window or a GPU; the application drives the same classes each frame.
export module stf.sim;

export import :history;
export import :pacer;
export import :simulation;
