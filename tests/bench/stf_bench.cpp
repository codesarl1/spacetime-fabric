// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf_bench: every kernel set of this build timed side by side, on the same inputs.
//
// It answers one question: is an integration (Eigen, Highway, xsimd) worth having? The output
// is a set of Markdown tables, as recorded in docs/BENCHMARKS.md.
//
// How it measures. A cell is one piece of work with one kernel set. The work is repeated in
// batches long enough to time well; the batches of the different kernel sets take turns, so
// that whatever else the machine is doing falls on all of them alike; and the fastest batch
// counts, because everything that disturbs a measurement makes it slower.
//
// Before timing, each kernel set's results are compared with the scalar reference's: there is
// no point in knowing how fast a wrong answer is. The program fails if they are not the same
// to within what the tests allow.

#include <Eigen/Core>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <functional>
#include <limits>
#include <print>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;

namespace {

using stf::Vec3;
using stf::Vec3Array;
using stf::kernels::KernelSet;
using Clock = std::chrono::steady_clock;

struct Settings {
    double batch_seconds = 0.025; // how long one timed batch lasts, at least
    int batches = 11;             // how many batches each cell gets
    bool quick = false;
};

// ---------------------------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------------------------

// One cell: does the work `count` times.
using Work = std::function<void(std::size_t count)>;

double seconds_for(const Work& work, std::size_t count) {
    const Clock::time_point start = Clock::now();
    work(count);
    return std::chrono::duration<double>(Clock::now() - start).count();
}

// Seconds for doing each of `works` once: the fastest of several batches each.
std::vector<double> measure(std::span<const Work> works, const Settings& settings) {
    // How many repetitions make a batch long enough.
    std::vector<std::size_t> counts;
    for (const Work& work : works) {
        std::size_t count = 1;
        double elapsed = seconds_for(work, count);
        while (elapsed < settings.batch_seconds && count < (std::size_t{1} << 40)) {
            // Aim a little past the target; at least double, in case the clock was too coarse.
            const double wanted = 1.2 * settings.batch_seconds / std::max(elapsed, 1e-9) * static_cast<double>(count);
            count = std::max(2 * count, static_cast<std::size_t>(wanted));
            elapsed = seconds_for(work, count);
        }
        counts.push_back(count);
    }

    std::vector<double> best(works.size(), std::numeric_limits<double>::infinity());
    for (int batch = 0; batch < settings.batches; ++batch) {
        for (std::size_t k = 0; k < works.size(); ++k) {
            best[k] = std::min(best[k], seconds_for(works[k], counts[k]) / static_cast<double>(counts[k]));
        }
    }
    return best;
}

std::string format_time(double seconds) {
    if (seconds < 1e-6) {
        return std::format("{:.1f} ns", seconds * 1e9);
    }
    if (seconds < 1e-3) {
        return std::format("{:.2f} µs", seconds * 1e6);
    }
    return std::format("{:.2f} ms", seconds * 1e3);
}

// ---------------------------------------------------------------------------------------------
// Tables
// ---------------------------------------------------------------------------------------------

void print_heading(std::string_view title, std::string_view first_column) {
    std::println("\n### {}\n", title);
    std::print("| {} |", first_column);
    for (const KernelSet& set : stf::kernels::available()) {
        std::print(" {} |", set.name);
    }
    std::print("\n|---|");
    for (std::size_t k = 0; k < stf::kernels::available().size(); ++k) {
        std::print("---:|");
    }
    std::println("");
}

// One row: the time of each kernel set and how many times faster than the first (scalar) it is.
void print_row(std::string_view label, std::span<const double> seconds, double per = 1.0) {
    std::print("| {} |", label);
    for (std::size_t k = 0; k < seconds.size(); ++k) {
        if (k == 0) {
            std::print(" {} |", format_time(seconds[k] / per));
        } else {
            std::print(" {} ({:.2f}×) |", format_time(seconds[k] / per), seconds[0] / seconds[k]);
        }
    }
    std::println("");
}

// ---------------------------------------------------------------------------------------------
// Inputs
// ---------------------------------------------------------------------------------------------

struct Bodies {
    std::vector<double> gm;
    Vec3Array position;
    Vec3Array velocity;

    [[nodiscard]] std::size_t size() const { return gm.size(); }
    [[nodiscard]] stf::kernels::BodyView view() const {
        return {.gm = gm, .position = position.view(), .velocity = velocity.view()};
    }
};

// A star with planets: one heavy body, the rest spread over an astronomical unit with orbital
// speeds. The same for every kernel set.
Bodies random_system(std::size_t count) {
    std::mt19937_64 generator(20261215 + count);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    std::uniform_real_distribution<double> exponent(12.0, 17.0);
    Bodies bodies;
    for (std::size_t i = 0; i < count; ++i) {
        bodies.gm.push_back(i == 0 ? stf::constants::de440::gm_sun : std::pow(10.0, exponent(generator)));
        bodies.position.push_back(stf::constants::au * Vec3(unit(generator), unit(generator), unit(generator)));
        bodies.velocity.push_back(3.0e4 * Vec3(unit(generator), unit(generator), unit(generator)));
    }
    return bodies;
}

struct Sources {
    std::vector<double> gm;
    Vec3Array position;
    std::vector<double> radius;

    [[nodiscard]] stf::kernels::SourceView view() const {
        return {.gm = gm, .position = position.view(), .radius = radius};
    }
};

// The bodies of the solar system scenario as sources of the field, with their radii.
Sources solar_system_sources(const stf::Scenario& scenario) {
    Sources sources;
    sources.gm = scenario.gm;
    sources.position = scenario.state.position;
    for (const stf::BodyInfo& body : scenario.bodies) {
        sources.radius.push_back(body.radius);
    }
    return sources;
}

// Points through the inner solar system; one in sixteen inside the Sun, so that the interior
// branch is taken as well.
Vec3Array field_points(const Sources& sources, std::size_t count) {
    std::mt19937_64 generator(977);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    Vec3Array points;
    for (std::size_t i = 0; i < count; ++i) {
        const Vec3 direction(unit(generator), unit(generator), unit(generator));
        if (i % 16 == 0) {
            points.push_back(sources.position[0] + 0.5 * sources.radius[0] * direction);
        } else {
            points.push_back(2.0 * stf::constants::au * direction);
        }
    }
    return points;
}

// ---------------------------------------------------------------------------------------------
// Agreement with the reference
// ---------------------------------------------------------------------------------------------

// The largest difference between two arrays, in units of the rounding error (epsilon) of the
// largest value.
double difference_in_epsilons(std::span<const double> values, std::span<const double> expected) {
    double scale = 0.0;
    double difference = 0.0;
    for (std::size_t i = 0; i < values.size(); ++i) {
        scale = std::max(scale, std::abs(expected[i]));
        difference = std::max(difference, std::abs(values[i] - expected[i]));
    }
    return scale > 0.0 ? difference / (scale * std::numeric_limits<double>::epsilon()) : difference;
}

bool same_bits(std::span<const double> a, std::span<const double> b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size_bytes()) == 0;
}

// The tolerance of tests/kernels for sums taken in another order.
constexpr double allowed_epsilons = 64.0;

// ---------------------------------------------------------------------------------------------
// The benchmarks
// ---------------------------------------------------------------------------------------------

// The forces between N bodies. Returns false if a kernel set disagrees with the reference.
bool bench_forces(const Settings& settings) {
    const auto sets = stf::kernels::available();
    const std::vector<std::size_t> sizes =
        settings.quick ? std::vector<std::size_t>{2, 11} : std::vector<std::size_t>{2, 3, 4, 8, 11, 32, 128, 1024};
    const stf::PpnParameters ppn{};
    const double inverse_c2 = 1.0 / stf::constants::c2;
    bool agree = true;

    struct Case {
        Bodies bodies;
        Vec3Array newtonian;
        std::vector<double> potential;
        Vec3Array correction;
    };
    std::vector<Case> cases;
    for (const std::size_t size : sizes) {
        cases.push_back({.bodies = random_system(size),
                         .newtonian = Vec3Array(size),
                         .potential = std::vector<double>(size),
                         .correction = Vec3Array(size)});
    }

    // Agreement first.
    double worst = 0.0;
    for (Case& c : cases) {
        const std::size_t n = c.bodies.size();
        Vec3Array expected_newtonian(n);
        Vec3Array expected_correction(n);
        std::vector<double> expected_potential(n);
        sets.front().newtonian_gravity(c.bodies.view(), expected_newtonian.view(), expected_potential);
        sets.front().post_newtonian_correction(c.bodies.view(), expected_newtonian.view(), expected_potential, ppn,
                                               inverse_c2, expected_correction.view());
        for (const KernelSet& set : sets) {
            set.newtonian_gravity(c.bodies.view(), c.newtonian.view(), c.potential);
            set.post_newtonian_correction(c.bodies.view(), c.newtonian.view(), c.potential, ppn, inverse_c2,
                                          c.correction.view());
            // The three components together: the scale is that of the largest of them.
            const auto joined = [](const Vec3Array& v) {
                std::vector<double> all(v.x);
                all.insert(all.end(), v.y.begin(), v.y.end());
                all.insert(all.end(), v.z.begin(), v.z.end());
                return all;
            };
            const double difference =
                std::max({difference_in_epsilons(joined(c.newtonian), joined(expected_newtonian)),
                          difference_in_epsilons(joined(c.correction), joined(expected_correction)),
                          difference_in_epsilons(c.potential, expected_potential)});
            worst = std::max(worst, difference);
            if (!(difference <= allowed_epsilons)) {
                std::println("DISAGREEMENT: {} differs from scalar by {:.1f} rounding errors for {} bodies", set.name,
                             difference, n);
                agree = false;
            }
        }
    }

    print_heading("Newtonian gravity between N bodies (one evaluation)", "Bodies");
    for (Case& c : cases) {
        std::vector<Work> works;
        for (const KernelSet& set : sets) {
            works.emplace_back([&c, &set](std::size_t count) {
                for (std::size_t i = 0; i < count; ++i) {
                    set.newtonian_gravity(c.bodies.view(), c.newtonian.view(), c.potential);
                }
            });
        }
        print_row(std::format("{}", c.bodies.size()), measure(works, settings));
    }

    print_heading("Post-Newtonian correction between N bodies (one evaluation)", "Bodies");
    for (Case& c : cases) {
        // The inputs of the correction, from the reference.
        sets.front().newtonian_gravity(c.bodies.view(), c.newtonian.view(), c.potential);
        std::vector<Work> works;
        for (const KernelSet& set : sets) {
            works.emplace_back([&c, &set, ppn, inverse_c2](std::size_t count) {
                for (std::size_t i = 0; i < count; ++i) {
                    set.post_newtonian_correction(c.bodies.view(), c.newtonian.view(), c.potential, ppn, inverse_c2,
                                                  c.correction.view());
                }
            });
        }
        print_row(std::format("{}", c.bodies.size()), measure(works, settings));
    }
    std::println("\nLargest difference from the scalar results: {:.1f} rounding errors of the largest value "
                 "(the sums are taken in another order; the tests allow {:.0f}).",
                 worst, allowed_epsilons);
    return agree;
}

// The field of the solar system's bodies at many points.
bool bench_fields(const Settings& settings) {
    const auto sets = stf::kernels::available();
    const stf::Scenario scenario = stf::make_scenario("solar-system").value();
    const Sources sources = solar_system_sources(scenario);
    const std::vector<std::size_t> sizes =
        settings.quick ? std::vector<std::size_t>{1000} : std::vector<std::size_t>{1000, 100'000};
    bool agree = true;

    struct Case {
        Vec3Array points;
        std::vector<double> potential;
        Vec3Array gradient;
        stf::SymTensorArray tidal;
    };
    std::vector<Case> cases;
    for (const std::size_t size : sizes) {
        cases.push_back({.points = field_points(sources, size),
                         .potential = std::vector<double>(size),
                         .gradient = Vec3Array(size),
                         .tidal = stf::SymTensorArray(size)});
    }

    for (Case& c : cases) {
        const std::size_t n = c.points.size();
        std::vector<double> expected_potential(n);
        Vec3Array expected_gradient(n);
        stf::SymTensorArray expected_tidal(n);
        sets.front().field_potential(sources.view(), c.points.view(), expected_potential);
        sets.front().field_gradient(sources.view(), c.points.view(), expected_gradient.view());
        sets.front().field_tidal(sources.view(), c.points.view(), expected_tidal.view());
        for (const KernelSet& set : sets) {
            set.field_potential(sources.view(), c.points.view(), c.potential);
            set.field_gradient(sources.view(), c.points.view(), c.gradient.view());
            set.field_tidal(sources.view(), c.points.view(), c.tidal.view());
            const bool same =
                same_bits(c.potential, expected_potential) && same_bits(c.gradient.x, expected_gradient.x) &&
                same_bits(c.gradient.y, expected_gradient.y) && same_bits(c.gradient.z, expected_gradient.z) &&
                same_bits(c.tidal.xx, expected_tidal.xx) && same_bits(c.tidal.xy, expected_tidal.xy) &&
                same_bits(c.tidal.xz, expected_tidal.xz) && same_bits(c.tidal.yy, expected_tidal.yy) &&
                same_bits(c.tidal.yz, expected_tidal.yz) && same_bits(c.tidal.zz, expected_tidal.zz);
            if (!same) {
                std::println("DISAGREEMENT: the fields of {} are not those of scalar bit for bit at {} points",
                             set.name, n);
                agree = false;
            }
        }
    }

    const std::string of = std::format("of {} bodies, per point", sources.gm.size());
    print_heading(std::format("Potential {}", of), "Points");
    for (Case& c : cases) {
        std::vector<Work> works;
        for (const KernelSet& set : sets) {
            works.emplace_back([&c, &set, &sources](std::size_t count) {
                for (std::size_t i = 0; i < count; ++i) {
                    set.field_potential(sources.view(), c.points.view(), c.potential);
                }
            });
        }
        print_row(std::format("{}", c.points.size()), measure(works, settings), static_cast<double>(c.points.size()));
    }
    print_heading(std::format("Gradient {}", of), "Points");
    for (Case& c : cases) {
        std::vector<Work> works;
        for (const KernelSet& set : sets) {
            works.emplace_back([&c, &set, &sources](std::size_t count) {
                for (std::size_t i = 0; i < count; ++i) {
                    set.field_gradient(sources.view(), c.points.view(), c.gradient.view());
                }
            });
        }
        print_row(std::format("{}", c.points.size()), measure(works, settings), static_cast<double>(c.points.size()));
    }
    print_heading(std::format("Tidal tensor {}", of), "Points");
    for (Case& c : cases) {
        std::vector<Work> works;
        for (const KernelSet& set : sets) {
            works.emplace_back([&c, &set, &sources](std::size_t count) {
                for (std::size_t i = 0; i < count; ++i) {
                    set.field_tidal(sources.view(), c.points.view(), c.tidal.view());
                }
            });
        }
        print_row(std::format("{}", c.points.size()), measure(works, settings), static_cast<double>(c.points.size()));
    }
    if (agree) {
        std::println("\nEvery kernel set gave the scalar results bit for bit.");
    }
    return agree;
}

// What the application does with the kernels: one step of a scenario.
bool bench_steps(const Settings& settings) {
    const auto sets = stf::kernels::available();
    const std::vector<std::string_view> keys =
        settings.quick ? std::vector<std::string_view>{"earth-moon"}
                       : std::vector<std::string_view>{"earth-moon", "sun-earth-moon", "solar-system"};
    bool agree = true;

    print_heading("One step of a scenario (Gauss-Legendre of order 8, post-Newtonian gravity)", "Scenario");
    for (const std::string_view key : keys) {
        const stf::Scenario scenario = stf::make_scenario(key).value();

        struct Run {
            stf::PostNewtonianGravity force;
            stf::GaussLegendre integrator;
            stf::State state;
        };
        std::vector<Run> runs;
        runs.reserve(sets.size());
        for (const KernelSet& set : sets) {
            runs.push_back({.force = stf::PostNewtonianGravity({}, stf::constants::c, &set),
                            .integrator = stf::GaussLegendre(),
                            .state = scenario.state});
        }

        // Agreement: a hundred steps from the same start end at the same place.
        const int trial_steps = settings.quick ? 5 : 100;
        std::vector<stf::State> ends;
        for (Run& run : runs) {
            stf::State state = scenario.state;
            stf::GaussLegendre integrator;
            for (int step = 0; step < trial_steps; ++step) {
                integrator.step(run.force, scenario.gm, state, scenario.suggested_step);
            }
            ends.push_back(state);
        }
        for (std::size_t k = 1; k < ends.size(); ++k) {
            double apart = 0.0;
            double size = 0.0;
            for (std::size_t i = 0; i < ends[k].size(); ++i) {
                apart = std::max(apart, (ends[k].position[i] - ends[0].position[i]).norm());
                size = std::max(size, ends[0].position[i].norm());
            }
            // Rounding differences grow along an orbit; a part in 1e11 after a hundred steps
            // would be far more than they explain.
            if (!(apart <= 1e-11 * size)) {
                std::println("DISAGREEMENT: after {} steps of {}, {} is {:.3e} m from scalar", trial_steps, key,
                             sets[k].name, apart);
                agree = false;
            }
        }

        std::vector<Work> works;
        for (Run& run : runs) {
            works.emplace_back([&run, &scenario](std::size_t count) {
                // From the same start every time, so that every kernel set does the same work.
                run.state = scenario.state;
                run.integrator.reset();
                for (std::size_t i = 0; i < count; ++i) {
                    run.integrator.step(run.force, scenario.gm, run.state, scenario.suggested_step);
                }
            });
        }
        print_row(std::format("{} ({} bodies)", key, scenario.gm.size()), measure(works, settings));
    }
    return agree;
}

constexpr std::string_view usage_text =
    "Usage: stf_bench [options]\n"
    "\n"
    "Times every kernel set of this build on the same work and prints Markdown tables.\n"
    "\n"
    "  --quick            A short run that only shows that everything works\n"
    "  --batch-ms <x>     Each timed batch lasts at least x milliseconds (default 25)\n"
    "  --batches <n>      Batches per measurement; the fastest counts (default 11)\n"
    "  --help             Show this text\n";

} // namespace

int main(int argc, char** argv) {
    Settings settings;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        const auto value_of = [&](std::string_view name) -> const char* {
            if (argument != name) {
                return nullptr;
            }
            return i + 1 < argc ? argv[++i] : "";
        };
        if (argument == "--help" || argument == "-h") {
            std::print("{}", usage_text);
            return 0;
        }
        if (argument == "--quick") {
            settings.quick = true;
            settings.batch_seconds = 0.0005;
            settings.batches = 2;
        } else if (const char* batch = value_of("--batch-ms"); batch != nullptr) {
            double milliseconds = 0.0;
            const std::string_view text = batch;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), milliseconds);
            if (error != std::errc{} || end != text.data() + text.size() || !(milliseconds > 0.0)) {
                std::println(stderr, "error: --batch-ms needs a positive number, got '{}'\n", text);
                std::print(stderr, "{}", usage_text);
                return 2;
            }
            settings.batch_seconds = 1e-3 * milliseconds;
        } else if (const char* batches = value_of("--batches"); batches != nullptr) {
            int number = 0;
            const std::string_view text = batches;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
            if (error != std::errc{} || end != text.data() + text.size() || number < 1) {
                std::println(stderr, "error: --batches needs a positive integer, got '{}'\n", text);
                std::print(stderr, "{}", usage_text);
                return 2;
            }
            settings.batches = number;
        } else {
            std::println(stderr, "error: unknown option '{}'\n", argument);
            std::print(stderr, "{}", usage_text);
            return 2;
        }
    }

    std::println("## Kernel sets of this build\n");
    std::println("| Kernel set | Instructions |");
    std::println("|---|---|");
    for (const KernelSet& set : stf::kernels::available()) {
        std::println("| {}{} | {} |", set.name, set.name == stf::kernels::active().name ? " (default)" : "",
                     set.instructions());
    }
#if defined(__clang__)
    std::println("\nCompiler: Clang {}.{}.{}.", __clang_major__, __clang_minor__, __clang_patchlevel__);
#endif
#if !defined(__OPTIMIZE__)
    std::println("\n**Built without optimisation: these times say nothing about speed.**");
#endif
    std::println("\nEach cell is the fastest of {} batches of at least {:.3g} ms; in brackets, how many times "
                 "faster than scalar.",
                 settings.batches, 1e3 * settings.batch_seconds);

    bool agree = true;
    std::println("\n## Forces between the bodies");
    agree = bench_forces(settings) && agree;
    std::println("\n## The field at points");
    agree = bench_fields(settings) && agree;
    std::println("\n## A whole step");
    agree = bench_steps(settings) && agree;

    if (!agree) {
        std::println(stderr, "error: a kernel set disagreed with the scalar reference (see above)");
        return 1;
    }
    return 0;
}
