// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.gfx - everything about drawing that does not depend on a particular rendering library:
// the camera, the description of a frame (what to draw, already converted to the numbers a
// GPU can hold), mesh generation, and the interface a rendering library has to implement.
//
// Rendering is immediate-mode: every frame the application describes the whole scene again in
// a SceneFrame and hands it to the Renderer. Nothing about the scene is kept on the GPU between
// frames, so a renderer can be destroyed and another created at any moment.
//
// This module has no GPU dependencies and is built and tested in headless configurations too.
export module stf.gfx;

export import :camera;
export import :lattice;
export import :mesh;
export import :renderer;
export import :scene;
export import :sheet;
export import :shells;
