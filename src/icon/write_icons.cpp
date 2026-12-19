// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Writes the icon's files into a directory, for the build: the places that take an icon only
// as a file get them from there.
//
//     stf_write_icons <directory>
//
//     spacetime-fabric.ico         Windows: built into the program
//     spacetime-fabric-<n>.png     Linux: installed for desktops, n pixels square
//     spacetime-fabric.svg         Linux, likewise; and the drawing in docs/icon.svg

#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <print>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

import stf.icon;

namespace {

void write(const std::filesystem::path& path, std::span<const std::uint8_t> bytes) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) {
        throw std::runtime_error(std::format("could not write '{}'", path.string()));
    }
}

void write(const std::filesystem::path& path, std::string_view text) {
    write(path, std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::println(stderr, "usage: stf_write_icons <directory>");
        return 2;
    }
    try {
        const std::filesystem::path directory = argv[1];
        std::filesystem::create_directories(directory);

        std::vector<stf::icon::Image> for_windows;
        for (const int size : stf::icon::windows_sizes) {
            for_windows.push_back(stf::icon::draw(size));
        }
        write(directory / "spacetime-fabric.ico", stf::icon::ico(for_windows));
        for (const int size : stf::icon::linux_sizes) {
            write(directory / std::format("spacetime-fabric-{}.png", size), stf::icon::png(stf::icon::draw(size)));
        }
        write(directory / "spacetime-fabric.svg", stf::icon::svg());
    } catch (const std::exception& error) {
        std::println(stderr, "error: {}", error.what());
        return 1;
    }
    return 0;
}
