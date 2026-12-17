// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.gfx_bgfx - the renderer built on bgfx.
//
// bgfx has a back end of its own for each graphics interface: Metal on macOS, Direct3D 12 or
// 11 on Windows, Vulkan or OpenGL on Linux and Windows. Which of those are compiled in is
// decided by the build (STF_GPU_APIS); which one is used is decided here at run time. Its
// shaders are written in bgfx's shader language and compiled, for each of those interfaces,
// when the program is built.
//
// bgfx keeps its state in the process, not in an object: there can be one bgfx renderer at a
// time. Creating a second one while the first exists fails with a message that says so.
module;

#include <expected>
#include <memory>
#include <string>
#include <vector>

struct GLFWwindow;

export module stf.gfx_bgfx;

import stf.gfx;

export namespace stf::gfx {

/// The adapters this build can use, best first. `options.api` restricts the list to one API
/// and `options.software` to CPU adapters.
///
/// bgfx tells the vendor and a number for a GPU, not its name or kind, and only for the GPU
/// it would use: the list has one entry for each API. It is made by starting bgfx once for
/// each, the first time it is asked for (or the first time a renderer is created).
[[nodiscard]] std::vector<AdapterInfo> list_bgfx_adapters(const RendererOptions& options = {});

/// Creates a renderer on the best adapter that matches `options`.
///
/// With a window, the renderer presents to it and draws the user interface: a Dear ImGui
/// context must be current, and the renderer installs its side of ImGui's binding into it
/// until it is destroyed. Without a window (nullptr) it only draws and reads back the scene.
[[nodiscard]] std::expected<std::unique_ptr<Renderer>, std::string>
create_bgfx_renderer(GLFWwindow* window, const RendererOptions& options = {});

} // namespace stf::gfx
