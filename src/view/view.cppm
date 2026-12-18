// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.view - what is shown: turns the state of the simulation into the description of a
// picture (a gfx::SceneFrame) for a renderer to draw, and holds a running session together
// (simulation, pacing, camera). It decides how things are presented; nothing in here changes
// the physics.
//
// No GPU and no user-interface code, so it is built and tested in headless configurations.
export module stf.view;

export import :settings;
export import :diagnostics;
export import :fabric;
export import :shells;
export import :trails;
export import :scene;
export import :scale;
export import :section;
export import :session;
export import :guide;
export import :whatif;
export import :preferences;
export import :units;
