// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <algorithm>
#include <array>
#include <expected>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct GLFWwindow;

module stf.renderers;

import stf.gfx;
#if STF_HAVE_DAWN
import stf.gfx_dawn;
#endif
#if STF_HAVE_BGFX
import stf.gfx_bgfx;
#endif

namespace stf::gfx {

namespace {

// In the order of STF_RENDERER_LIST: that of STF_RENDERERS, with bgfx first on Windows.
constexpr std::array<std::string_view, STF_HAVE_DAWN + STF_HAVE_BGFX> names = {
#if STF_HAVE_DAWN && STF_HAVE_BGFX && STF_BGFX_FIRST
    "bgfx",
    "dawn",
#else
#  if STF_HAVE_DAWN
    "dawn",
#  endif
#  if STF_HAVE_BGFX
    "bgfx",
#  endif
#endif
};

std::string known_names() {
    std::string text;
    for (const std::string_view name : names) {
        text += text.empty() ? "" : ", ";
        text += name;
    }
    return text;
}

} // namespace

std::span<const std::string_view> renderer_names() noexcept {
    return names;
}

bool has_renderer(std::string_view name) noexcept {
    return std::ranges::find(names, name) != names.end();
}

std::vector<AdapterInfo> list_adapters(std::string_view renderer, [[maybe_unused]] const RendererOptions& options) {
#if STF_HAVE_DAWN
    if (renderer == "dawn") {
        return list_dawn_adapters(options);
    }
#endif
#if STF_HAVE_BGFX
    if (renderer == "bgfx") {
        return list_bgfx_adapters(options);
    }
#endif
    return {};
}

std::expected<std::unique_ptr<Renderer>, std::string> create_renderer(std::string_view renderer,
                                                                      [[maybe_unused]] GLFWwindow* window,
                                                                      [[maybe_unused]] const RendererOptions& options) {
#if STF_HAVE_DAWN
    if (renderer == "dawn") {
        return create_dawn_renderer(window, options);
    }
#endif
#if STF_HAVE_BGFX
    if (renderer == "bgfx") {
        return create_bgfx_renderer(window, options);
    }
#endif
    return std::unexpected(std::format("this build has no renderer named '{}' (it has: {})", renderer, known_names()));
}

} // namespace stf::gfx
