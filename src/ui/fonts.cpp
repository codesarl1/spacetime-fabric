// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The typefaces of the interface: those compiled into the program (see STF_FONTS and
// cmake/RendererDependencies.cmake) and Dear ImGui's own.
module;

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "embedded_fonts.hpp"

module stf.ui;

import :widgets;

namespace stf::ui {

namespace {

// Every typeface is used at this size [pixels on a standard display], so that choosing
// another changes the letters and not the layout.
constexpr float base_size = 15.0F;

struct Typeface {
    std::string_view name;  // what --font and STF_FONTS call it
    std::string_view title; // what it is called
    // How large it is drawn within the base size: typefaces differ in how much of their
    // nominal size their letters fill, and this makes them look equally large.
    float fill;
};
// Dear ImGui's own: a face of fixed-width letters drawn for 13 pixels.
constexpr Typeface classic{"classic", "Dear ImGui's own (Proggy)", 13.0F / base_size};
constexpr std::array<Typeface, 2> known = {
    Typeface{"plex", "IBM Plex Sans", 1.0F},
    Typeface{"b612", "B612", 0.9F},
};

// The file with that key among those compiled in, or nothing.
std::span<const unsigned char> embedded_file(std::string_view face, std::string_view cut) {
    const std::string key = std::string(face) + "-" + std::string(cut);
    for (const embedded::EmbeddedFile& file : embedded::files()) {
        if (file.key == key) {
            return file.bytes;
        }
    }
    return {};
}

// The typefaces of this build: those of `known` whose files are compiled in, in the order
// the build lists them, then the classic one.
const std::vector<Typeface>& typefaces() {
    static const std::vector<Typeface> list = [] {
        std::vector<Typeface> found;
        for (const embedded::EmbeddedFile& file : embedded::files()) {
            for (const Typeface& face : known) {
                if (file.key == std::string(face.name) + "-regular") {
                    found.push_back(face);
                }
            }
        }
        found.push_back(classic);
        return found;
    }();
    return list;
}

// What the current Dear ImGui context has loaded, in the order of typefaces().
struct Loaded {
    ImFont* regular = nullptr;
    ImFont* heavy = nullptr; // for headings; the regular one if the typeface has no heavier cut
};
std::vector<Loaded> loaded;
std::size_t in_use = 0;

ImFont* add_cut(ImFontAtlas& fonts, const Typeface& face, std::string_view cut) {
    const std::span<const unsigned char> bytes = embedded_file(face.name, cut);
    if (bytes.empty()) {
        return nullptr;
    }
    ImFontConfig config;
    // The bytes are the program's own and outlive every atlas. Dear ImGui takes a pointer to
    // non-const because it may be asked to free it; here it is told not to, and it only reads.
    config.FontDataOwnedByAtlas = false;
    config.ExtraSizeScale = face.fill;
    std::snprintf(config.Name, sizeof(config.Name), "%.*s %.*s", static_cast<int>(face.title.size()), face.title.data(),
                  static_cast<int>(cut.size()), cut.data());
    return fonts.AddFontFromMemoryTTF(const_cast<unsigned char*>(bytes.data()), static_cast<int>(bytes.size()), 0.0F,
                                      &config);
}

} // namespace

std::span<const std::string_view> font_names() noexcept {
    static const std::vector<std::string_view> names = [] {
        std::vector<std::string_view> list;
        for (const Typeface& face : typefaces()) {
            list.push_back(face.name);
        }
        return list;
    }();
    return names;
}

std::string_view font_title(std::string_view name) noexcept {
    const auto face = std::ranges::find(typefaces(), name, &Typeface::name);
    return face != typefaces().end() ? face->title : std::string_view();
}

std::string_view current_font() noexcept {
    return typefaces()[std::min(in_use, typefaces().size() - 1)].name;
}

bool set_font(std::string_view name) {
    const auto face = std::ranges::find(typefaces(), name, &Typeface::name);
    if (face == typefaces().end()) {
        return false;
    }
    in_use = static_cast<std::size_t>(face - typefaces().begin());
    if (in_use < loaded.size()) {
        ImGui::GetIO().FontDefault = loaded[in_use].regular; // from the next frame on
    }
    return true;
}

ImFont* heading_font() {
    return in_use < loaded.size() ? loaded[in_use].heavy : nullptr;
}

// Loads every typeface of the build into the current context and puts `name` to use, or the
// first if there is no such typeface. Called by apply_style.
void load_fonts(std::string_view name) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    loaded.clear();
    for (const Typeface& face : typefaces()) {
        Loaded cuts;
        if (face.name == classic.name) {
            ImFontConfig config;
            config.PixelSnapH = true;
            config.ExtraSizeScale = face.fill;
            cuts.regular = io.Fonts->AddFontDefault(&config);
        } else {
            cuts.regular = add_cut(*io.Fonts, face, "regular");
            cuts.heavy = add_cut(*io.Fonts, face, "heavy");
        }
        if (cuts.heavy == nullptr) {
            cuts.heavy = cuts.regular;
        }
        loaded.push_back(cuts);
    }
    ImGui::GetStyle().FontSizeBase = base_size;
    if (!set_font(name)) {
        set_font(typefaces().front().name);
    }
}

} // namespace stf::ui
