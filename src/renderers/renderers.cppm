// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf.renderers - the rendering libraries this build was made with, by name.
//
// Each rendering library has a module of its own (stf.gfx_dawn, stf.gfx_bgfx) that is only
// there if the build asked for it (STF_RENDERERS). This module is always there in a build
// with a renderer, and is what the application and the tests go through: they name a
// renderer and get the stf.gfx interface back.
module;

#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct GLFWwindow;

export module stf.renderers;

import stf.gfx;

export namespace stf::gfx {

/// Names of the rendering libraries compiled in, e.g. "dawn" and "bgfx". The first is the one
/// used when none is asked for: the first named in STF_RENDERERS, or bgfx on Windows.
[[nodiscard]] std::span<const std::string_view> renderer_names() noexcept;

/// Whether a rendering library of that name is compiled in.
[[nodiscard]] bool has_renderer(std::string_view name) noexcept;

/// The adapters that renderer can use, best first; see RendererOptions. Empty if there is no
/// renderer of that name.
[[nodiscard]] std::vector<AdapterInfo> list_adapters(std::string_view renderer, const RendererOptions& options = {});

/// Creates the renderer of that name on the best adapter that matches `options`.
///
/// With a window, the renderer presents to it and draws the user interface: a Dear ImGui
/// context must be current, and the renderer installs its side of ImGui's binding into it
/// until it is destroyed. Without a window (nullptr) it only draws and reads back the scene.
[[nodiscard]] std::expected<std::unique_ptr<Renderer>, std::string>
create_renderer(std::string_view renderer, GLFWwindow* window, const RendererOptions& options = {});

} // namespace stf::gfx
