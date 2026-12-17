// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf_render_bench: every rendering library of this build timed side by side, on the same
// scenes.
//
// It answers one question: does it matter for speed which rendering library draws? The
// output is a Markdown table, as recorded in docs/RENDERERS.md.
//
// What it draws are the application's own pictures: a scenario is run for a while, as the
// application runs it, and the picture the viewport would show is composed. Each library
// then draws that same picture, without a window, so that neither the display's refresh rate
// nor whether a window is visible has a part in the result.
//
// How it measures. A batch is a number of pictures drawn one straight after the other,
// followed by reading the last one back, which cannot finish before the GPU has drawn them
// all. Two times come out of a batch, both per picture:
//
//   handing over   the time the calls that draw take: what the library and the driver do on
//                  the CPU before the GPU has the work. A library may hold the caller back
//                  here while the GPU is busy, or let the work queue up.
//   drawn          the time until all of it is done, CPU and GPU together. This is the one
//                  that bounds the frame rate.
//
// The batches of the libraries take turns, so that whatever else the machine is doing falls
// on all of them alike, and the fastest batch counts, because everything that disturbs a
// measurement makes it slower.
//
// Before timing, the libraries' pictures of each scene are compared: there is no point in
// knowing how fast a different picture is drawn. The program fails if they differ by more
// than the tests allow.

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <fstream>
#include <limits>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

import stf.core;
import stf.gfx;
import stf.renderers;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.view;

namespace {

struct Settings {
    std::uint32_t width = 1440;
    std::uint32_t height = 900;
    int pictures = 200; // in a batch
    int rounds = 9;     // batches for each library and scene
    std::string save;   // if not empty: the pictures are written to files whose names start with this
    stf::gfx::ShaderMath shader_math = stf::gfx::ShaderMath::exact; // see stf::gfx::RendererOptions
    bool flat_grid = false;                                         // see stf::view::FabricSettings::show_flat_grid
};

// A picture of the application's, by what makes it.
struct Subject {
    std::string_view name;
    std::string_view scenario;
    std::string_view focus = {}; // empty: the scenario's own
    double zoom = 1.0;
    stf::view::FabricForm fabric = stf::view::FabricForm::sheet;
    bool whole_field = false;
};

constexpr Subject subjects[] = {
    {.name = "Earth and Moon on the sheet", .scenario = "earth-moon"},
    {.name = "Earth and Moon, no fabric", .scenario = "earth-moon", .fabric = stf::view::FabricForm::none},
    {.name = "Sun, Earth and Moon: the sheet around the Earth",
     .scenario = "sun-earth-moon",
     .focus = "earth",
     .zoom = 150.0},
    {.name = "Solar system on the sheet, whole field", .scenario = "solar-system", .whole_field = true},
    {.name = "Sun, Earth and Moon: the lattice around the Earth",
     .scenario = "sun-earth-moon",
     .focus = "earth",
     .zoom = 150.0,
     .fabric = stf::view::FabricForm::lattice},
    {.name = "Solar system in the lattice, whole field",
     .scenario = "solar-system",
     .fabric = stf::view::FabricForm::lattice,
     .whole_field = true},
    {.name = "Sun, Earth and Moon: the shells around the Earth",
     .scenario = "sun-earth-moon",
     .focus = "earth",
     .zoom = 150.0,
     .fabric = stf::view::FabricForm::shells},
    {.name = "Solar system in shells, whole field",
     .scenario = "solar-system",
     .fabric = stf::view::FabricForm::shells,
     .whole_field = true},
};

// The application's session showing `subject`, after two seconds of running it.
stf::view::Session session_of(const Subject& subject, const Settings& settings) {
    auto scenario = stf::make_scenario(subject.scenario);
    if (!scenario) {
        std::println(stderr, "error: {}", scenario.error());
        std::exit(1);
    }
    stf::view::Session session(std::move(*scenario));
    if (!subject.focus.empty()) {
        session.focus_on(stf::view::find_body_index(session.simulation().scenario(), subject.focus));
        session.frame_all();
    }
    session.camera().zoom(1.0 / subject.zoom);
    session.settings().fabric.form = subject.fabric;
    session.settings().fabric.show_flat_grid = settings.flat_grid;
    session.settings().fabric.frame =
        subject.whole_field ? stf::view::FieldFrame::barycentric : stf::view::FieldFrame::local;
    for (int frame = 0; frame < 120; ++frame) {
        session.update(1.0 / 60.0); // so that there are trails to draw
    }
    return session;
}

// The picture of `subject` then.
stf::gfx::SceneFrame compose(const Subject& subject, const Settings& settings) {
    return session_of(subject, settings).compose(settings.width, settings.height);
}

// The mean difference of a colour channel between two pictures [levels of 255].
double mean_difference(const stf::gfx::Image& a, const stf::gfx::Image& b) {
    if (a.width != b.width || a.height != b.height || a.rgba.size() != b.rgba.size() || a.rgba.empty()) {
        return 255.0;
    }
    double sum = 0.0;
    for (std::size_t i = 0; i < a.rgba.size(); ++i) {
        sum += std::abs(int{a.rgba[i]} - int{b.rgba[i]});
    }
    return sum / static_cast<double>(a.rgba.size());
}

// Writes a picture as a PPM file, which needs nothing but the bytes.
bool write_ppm(const stf::gfx::Image& image, const std::string& path) {
    std::ofstream file(path, std::ios::binary);
    file << "P6\n" << image.width << " " << image.height << "\n255\n";
    for (std::size_t i = 0; i + 3 < image.rgba.size(); i += 4) {
        file.write(reinterpret_cast<const char*>(&image.rgba[i]), 3);
    }
    return file.good();
}

double seconds_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

struct Timing {
    double handing_over = std::numeric_limits<double>::infinity(); // [s per picture]
    double drawn = std::numeric_limits<double>::infinity();
};

constexpr std::string_view usage_text =
    "Usage: stf_render_bench [options]\n"
    "\n"
    "Times every rendering library of this build on the application's pictures and prints\n"
    "the results as a Markdown table. Needs a GPU (or CPU) adapter, but no window.\n"
    "\n"
    "  --quick            A short run that only shows that everything works\n"
    "  --size <w>x<h>     The size of the pictures [pixels]; 1440x900 unless given\n"
    "  --shader-math <how>  How the GPU carries out the arithmetic of the shaders: exact,\n"
    "                     geometry or fast, as the application's option of that name does\n"
    "  --fast-shader-math The same as --shader-math fast\n"
    "  --flat-grid        Draw the sheets with the flat grid they are compared with, as the\n"
    "                     application does unless told not to; the recorded results are\n"
    "                     without it\n"
    "  --save <prefix>    Also write each library's picture of each scene to a file,\n"
    "                     <prefix><number of the scene>-<renderer>.ppm\n"
    "  --help             Show this text\n";

} // namespace

int main(int argc, char** argv) {
    Settings settings;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            std::print("{}", usage_text);
            return 0;
        }
        if (argument == "--quick") {
            settings.pictures = 3;
            settings.rounds = 2;
        } else if (argument == "--fast-shader-math") {
            settings.shader_math = stf::gfx::ShaderMath::fast;
        } else if (argument == "--shader-math" && i + 1 < argc &&
                   stf::gfx::parse_shader_math(argv[i + 1]).has_value()) {
            settings.shader_math = *stf::gfx::parse_shader_math(argv[++i]);
        } else if (argument == "--flat-grid") {
            settings.flat_grid = true;
        } else if (argument == "--save" && i + 1 < argc) {
            settings.save = argv[++i];
        } else if (argument == "--size" && i + 1 < argc) {
            const std::string_view value = argv[++i];
            const std::size_t cross = value.find('x');
            std::uint32_t width = 0;
            std::uint32_t height = 0;
            const bool parsed =
                cross != std::string_view::npos &&
                std::from_chars(value.data(), value.data() + cross, width).ec == std::errc() &&
                std::from_chars(value.data() + cross + 1, value.data() + value.size(), height).ec == std::errc();
            if (!parsed || width == 0 || height == 0) {
                std::println(stderr, "error: --size needs a width and a height, like 1440x900; got '{}'\n", value);
                std::print(stderr, "{}", usage_text);
                return 2;
            }
            settings.width = width;
            settings.height = height;
        } else {
            std::println(stderr, "error: unknown option '{}'\n", argument);
            std::print(stderr, "{}", usage_text);
            return 2;
        }
    }

    // Every library of the build, each on the adapter it would choose itself.
    const auto names = stf::gfx::renderer_names();
    std::vector<std::unique_ptr<stf::gfx::Renderer>> renderers;
    std::vector<double> created_in; // [s]
    for (const std::string_view name : names) {
        const auto start = std::chrono::steady_clock::now();
        auto renderer = stf::gfx::create_renderer(name, nullptr, {.shader_math = settings.shader_math});
        if (!renderer) {
            std::println(stderr, "error: {}: {}", name, renderer.error());
            return 1;
        }
        created_in.push_back(seconds_since(start));
        renderers.push_back(std::move(*renderer));
    }

    // The first picture of each, which has to wait for whatever a library puts off until it is
    // needed. (In a build with several libraries the first one created also pays for what the
    // process loads once; a build with one library gives each its own figure.)
    std::vector<double> first_picture_in; // [s]
    {
        const stf::gfx::SceneFrame frame = compose(subjects[0], settings);
        for (std::size_t r = 0; r < renderers.size(); ++r) {
            const auto start = std::chrono::steady_clock::now();
            renderers[r]->render_scene(frame);
            if (!renderers[r]->read_scene()) {
                std::println(stderr, "error: {}: the picture could not be read back", names[r]);
                return 1;
            }
            first_picture_in.push_back(seconds_since(start));
        }
    }

    std::println("Pictures of {} x {} pixels; {} in a batch, the fastest of {} batches. Shader arithmetic: {}.{}\n",
                 settings.width, settings.height, settings.pictures, settings.rounds,
                 settings.shader_math == stf::gfx::ShaderMath::exact            ? "exact"
                 : settings.shader_math == stf::gfx::ShaderMath::exact_geometry ? "exact for geometry only"
                                                                                : "as fast as the GPU likes",
                 settings.flat_grid ? " Sheets with their flat grid." : "");
    std::println("| Renderer | Draws through | Created in | First picture after another |");
    std::println("|---|---|---:|---:|");
    for (std::size_t r = 0; r < renderers.size(); ++r) {
        const stf::gfx::AdapterInfo& adapter = renderers[r]->adapter();
        std::println("| {} | {}, {} | {:.0f} ms | {:.0f} ms |", names[r], stf::gfx::to_string(adapter.api),
                     adapter.device, 1.0e3 * created_in[r], 1.0e3 * first_picture_in[r]);
    }
    std::println("");

    std::string header = "| Picture |";
    std::string rule = "|---|";
    for (const std::string_view name : names) {
        header += std::format(" {}: handing over | {}: drawn |", name, name);
        rule += "---:|---:|";
    }
    if (names.size() > 1) {
        header += " Pictures differ by |";
        rule += "---:|";
    }
    std::println("{}", header);
    std::println("{}", rule);

    bool agree = true;
    int number = 0;
    for (const Subject& subject : subjects) {
        ++number;
        const stf::gfx::SceneFrame frame = compose(subject, settings);

        // Once without timing: whatever is made at first use is made, and the pictures are
        // there to be compared.
        std::vector<stf::gfx::Image> pictures;
        for (std::size_t r = 0; r < renderers.size(); ++r) {
            renderers[r]->render_scene(frame);
            auto picture = renderers[r]->read_scene();
            if (!picture) {
                std::println(stderr, "error: {}: {}", names[r], picture.error());
                return 1;
            }
            if (!settings.save.empty()) {
                const std::string path = std::format("{}{}-{}.ppm", settings.save, number, names[r]);
                if (!write_ppm(*picture, path)) {
                    std::println(stderr, "error: could not write '{}'", path);
                    return 1;
                }
            }
            pictures.push_back(std::move(*picture));
        }
        double difference = 0.0;
        for (std::size_t r = 1; r < pictures.size(); ++r) {
            difference = std::max(difference, mean_difference(pictures[0], pictures[r]));
        }

        std::vector<Timing> timings(renderers.size());
        for (int round = 0; round < settings.rounds; ++round) {
            for (std::size_t r = 0; r < renderers.size(); ++r) {
                const auto start = std::chrono::steady_clock::now();
                for (int picture = 0; picture < settings.pictures; ++picture) {
                    renderers[r]->render_scene(frame);
                }
                const double handed_over = seconds_since(start);
                if (!renderers[r]->read_scene()) {
                    std::println(stderr, "error: {}: the picture could not be read back", names[r]);
                    return 1;
                }
                const double drawn = seconds_since(start);
                timings[r].handing_over = std::min(timings[r].handing_over, handed_over / settings.pictures);
                timings[r].drawn = std::min(timings[r].drawn, drawn / settings.pictures);
            }
        }

        std::string row = std::format("| {} |", subject.name);
        for (const Timing& timing : timings) {
            row += std::format(" {:.3f} ms | {:.3f} ms |", 1.0e3 * timing.handing_over, 1.0e3 * timing.drawn);
        }
        if (names.size() > 1) {
            // As the tests of the renderers allow (test_renderers_agree.cpp). Without exact
            // arithmetic each library's shaders are rounded in their own way, and a picture
            // may differ visibly: that is reported, and is not a failure of this program.
            const bool same = difference < 0.01 || settings.shader_math != stf::gfx::ShaderMath::exact;
            agree = agree && same;
            row += std::format(" {:.4f} levels{} |", difference, same ? "" : " DISAGREEMENT");
        }
        std::println("{}", row);
    }

    // What comes before any renderer: the simulation moved on by a sixtieth of a second and
    // the picture put together anew, on the CPU. For the sheet and the lattice that is laying
    // out what the GPU is to evaluate; the shells are found here, corner by corner.
    std::println("\n| Picture | Put together in |");
    std::println("|---|---:|");
    for (const Subject& subject : subjects) {
        stf::view::Session session = session_of(subject, settings);
        double fastest = std::numeric_limits<double>::infinity();
        std::size_t drawn_with = 0;
        for (int round = 0; round < settings.rounds; ++round) {
            const int pictures = std::max(1, settings.pictures / 10);
            const auto start = std::chrono::steady_clock::now();
            for (int picture = 0; picture < pictures; ++picture) {
                session.update(1.0 / 60.0);
                const stf::gfx::SceneFrame frame = session.compose(settings.width, settings.height);
                drawn_with += frame.spheres.size();
            }
            fastest = std::min(fastest, seconds_since(start) / pictures);
        }
        if (drawn_with == 0) {
            std::println(stderr, "error: {}: a picture with nothing in it", subject.name);
            return 1;
        }
        std::println("| {} | {:.3f} ms |", subject.name, 1.0e3 * fastest);
    }

    int errors = 0;
    for (const auto& renderer : renderers) {
        errors += renderer->error_count();
    }
    if (errors > 0) {
        std::println(stderr, "error: the GPU reported {} error(s)", errors);
        return 1;
    }
    return agree ? 0 : 1;
}
