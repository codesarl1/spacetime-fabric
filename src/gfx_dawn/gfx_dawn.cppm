// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.gfx_dawn - the renderer built on Dawn, Google's implementation of WebGPU.
//
// Dawn draws through the operating system's own graphics interface: Metal on macOS, Direct3D
// 12 or 11 on Windows, Vulkan or OpenGL on Linux. Which of those are compiled in is decided by
// the build (STF_GPU_APIS); which one is used is decided here at run time.
module;

#include <expected>
#include <memory>
#include <string>
#include <vector>

struct GLFWwindow;

export module stf.gfx_dawn;

import stf.gfx;

export namespace stf::gfx {

/// The adapters this build can use, best first. `options.api` restricts the list to one API
/// and `options.software` to CPU adapters.
[[nodiscard]] std::vector<AdapterInfo> list_dawn_adapters(const RendererOptions& options = {});

/// Creates a renderer on the best adapter that matches `options`.
///
/// With a window, the renderer presents to it and draws the user interface: a Dear ImGui
/// context must be current, and the renderer installs its side of ImGui's binding into it
/// until it is destroyed. Without a window (nullptr) it only draws and reads back the scene.
[[nodiscard]] std::expected<std::unique_ptr<Renderer>, std::string>
create_dawn_renderer(GLFWwindow* window, const RendererOptions& options = {});

} // namespace stf::gfx
