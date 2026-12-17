// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <format>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module stf.view;

import stf.core;
import stf.dynamics;
import stf.scenario;
import stf.sim;

namespace stf::view {

namespace {

using namespace std::string_view_literals;

// The name of a body as it reads in a sentence: "the Moon", "Mercury".
std::string in_a_sentence(std::string_view name, bool at_the_start = false) {
    for (const std::string_view with_article : {"Sun"sv, "Earth"sv, "Moon"sv}) {
        if (name == with_article) {
            return std::string(at_the_start ? "The " : "the ") + std::string(name);
        }
    }
    return std::string(name);
}

std::string three_digits(double value) {
    // The limits are where rounding carries into the next digit: 0.99996 is "1.00", not "1.000".
    const double size = std::abs(value);
    return std::format("{:.{}f}", value,
                       size >= 99.95     ? 0
                       : size >= 9.995   ? 1
                       : size >= 0.9995  ? 2
                       : size >= 0.09995 ? 3
                                         : 4);
}

} // namespace

bool BodyChange::valid(std::size_t count) const noexcept {
    return body >= 0 && around >= 0 && body != around && static_cast<std::size_t>(body) < count &&
           static_cast<std::size_t>(around) < count;
}

BodyChange suggest_change(const Scenario& scenario) {
    const std::size_t count = scenario.gm.size();
    if (count < 2) {
        return {};
    }
    std::size_t heaviest = 0;
    for (std::size_t body = 1; body < count; ++body) {
        if (scenario.gm[body] > scenario.gm[heaviest]) {
            heaviest = body;
        }
    }
    std::optional<std::size_t> chosen;
    for (std::size_t body = 0; body < count && !chosen; ++body) {
        if (body != heaviest && primary_of(scenario, body) != heaviest) {
            chosen = body; // a moon
        }
    }
    for (std::size_t body = 0; body < count && !chosen.has_value(); ++body) {
        if (body == heaviest) {
            continue;
        }
        bool lightest = true;
        for (std::size_t other = 0; other < count; ++other) {
            lightest = lightest && (other == heaviest || !(scenario.gm[other] < scenario.gm[body]));
        }
        if (lightest) {
            chosen = body;
        }
    }
    const std::size_t body = chosen.value_or(heaviest == 0 ? 1 : 0);
    return {.body = static_cast<int>(body), .around = static_cast<int>(primary_of(scenario, body))};
}

Scenario changed(const Scenario& scenario, const BodyChange& change) {
    Scenario result = scenario;
    if (!change.valid(scenario.gm.size())) {
        return result;
    }
    const auto body = static_cast<std::size_t>(change.body);
    const auto around = static_cast<std::size_t>(change.around);
    if (change.mass != 1.0 && change.mass >= 0.0) {
        set_gm(result, body, change.mass * result.gm[body]);
    }
    if (change.distance != 1.0 || change.speed != 1.0) {
        RelativeState relative = relative_state(result, body, around);
        if (change.distance > 0.0) {
            relative.position *= change.distance;
        }
        relative.velocity *= change.speed;
        set_relative_state(result, body, around, relative);
    }
    return result;
}

Forecast forecast(const Scenario& scenario, std::size_t body, std::size_t around) {
    Forecast result;
    const RelativeState relative = relative_state(scenario, body, around);
    const double mu = scenario.gm[body] + scenario.gm[around];
    const double r = relative.position.norm();
    const double v2 = relative.velocity.squaredNorm();
    result.distance = r;
    result.speed = std::sqrt(v2);
    result.touching = scenario.bodies[body].radius + scenario.bodies[around].radius;
    result.farthest = std::numeric_limits<double>::infinity();
    result.period = std::numeric_limits<double>::infinity();
    if (!(mu > 0.0) || !(r > 0.0)) {
        result.fate = Fate::escapes; // nothing holds it
        result.nearest = r;
        return result;
    }
    result.circular_speed = std::sqrt(mu / r);
    result.escape_speed = std::sqrt(2.0 * mu / r);

    // The orbit from its two constants: energy and angular momentum, for a unit of mass.
    const double energy = 0.5 * v2 - mu / r;
    const double turning = relative.position.cross(relative.velocity).squaredNorm(); // h^2
    const double eccentricity = std::sqrt(std::max(0.0, 1.0 + 2.0 * energy * turning / (mu * mu)));
    result.nearest = turning / (mu * (1.0 + eccentricity)); // p / (1 + e)
    const bool approaching = relative.position.dot(relative.velocity) < 0.0;

    if (energy < 0.0) {
        const double a = -mu / (2.0 * energy);
        result.farthest = a * (1.0 + eccentricity);
        result.period = 2.0 * std::numbers::pi * std::sqrt(a * a * a / mu);
        result.fate = result.nearest < result.touching ? Fate::hits : Fate::orbits;
        if (result.fate == Fate::hits && eccentricity > 0.0 && r > result.touching) {
            // Kepler's equation: the time from the nearest point, t = (E - e sin E) / n, where
            // r = a (1 - e cos E). The two touch on the way in, before the nearest point.
            const double rate = 2.0 * std::numbers::pi / result.period;
            const auto since_nearest = [&](double at_distance) {
                const double angle = std::acos(std::clamp((1.0 - at_distance / a) / eccentricity, -1.0, 1.0));
                return (angle - eccentricity * std::sin(angle)) / rate;
            };
            const double now = approaching ? result.period - since_nearest(r) : since_nearest(r);
            result.until_impact = result.period - since_nearest(result.touching) - now;
        }
    } else {
        // Open: it leaves, unless it is coming in on a path that leads into the other first.
        result.fate = approaching && result.nearest < result.touching ? Fate::hits : Fate::escapes;
    }

    // A third body that competes: the one whose tide is strongest where `around` is, if it
    // is the heavier of the two.
    double strongest = 0.0;
    for (std::size_t other = 0; other < scenario.gm.size(); ++other) {
        if (other == body || other == around || !(scenario.gm[other] > scenario.gm[around])) {
            continue;
        }
        const double apart = (scenario.state.position[other] - scenario.state.position[around]).norm();
        const double tide = scenario.gm[other] / (apart * apart * apart);
        if (tide > strongest) {
            strongest = tide;
            result.rival = static_cast<int>(other);
            result.reach = apart * std::cbrt(scenario.gm[around] / (3.0 * scenario.gm[other]));
        }
    }
    return result;
}

std::string describe(const Forecast& forecast, const Scenario& scenario, std::size_t body, std::size_t around) {
    const std::string small = in_a_sentence(scenario.bodies[body].name);
    const std::string big = in_a_sentence(scenario.bodies[around].name);
    // A speed left over from rounding is no speed.
    const bool at_rest = forecast.speed <= 1.0e-9 * forecast.circular_speed;
    std::string words =
        std::format("{} from {}, {}. To stay on a circle there it needs {}; to get away for good, {}.\n\n",
                    describe_length(forecast.distance), big,
                    at_rest ? std::string("at rest relative to it") : "moving at " + describe_speed(forecast.speed),
                    describe_speed(forecast.circular_speed), describe_speed(forecast.escape_speed));
    switch (forecast.fate) {
    case Fate::escapes:
        words += std::format("With that it leaves {} and does not come back.", big);
        break;
    case Fate::hits:
        if (forecast.nearest < 1.0e-3 * forecast.touching) {
            words += std::format(
                "Its path leads straight to {}, and the two touch when their centres are {} apart: it hits {}", big,
                describe_length(forecast.touching), big);
        } else {
            words += std::format("Its path leads to within {} of the centre of {}, and the two touch at {}: it hits {}",
                                 describe_length(forecast.nearest), big, describe_length(forecast.touching), big);
        }
        words +=
            forecast.until_impact ? std::format(", in {}.", format_duration(*forecast.until_impact)) : std::string(".");
        break;
    case Fate::orbits:
        words += std::format("With that it stays in orbit, between {} and {} from {}, once around in {}.",
                             describe_length(forecast.nearest), describe_length(forecast.farthest), big,
                             format_duration(forecast.period));
        if (forecast.rival >= 0) {
            const std::string rival = in_a_sentence(scenario.bodies[static_cast<std::size_t>(forecast.rival)].name);
            if (forecast.farthest > forecast.reach) {
                words += std::format(
                    " But {} holds a satellite against the pull of {} only up to {}: out there {} takes it.", big,
                    rival, describe_length(forecast.reach), rival);
            } else if (forecast.farthest > 0.5 * forecast.reach) {
                words += std::format(
                    " That is more than half of the {} up to which {} holds a satellite against the pull of {}: "
                    "orbits that wide seldom last.",
                    describe_length(forecast.reach), big, rival);
            }
        }
        break;
    }
    words += std::format(
        "\n\nThis is what {} and {} alone would do. The simulation works out what happens with every body in it.",
        small, big);
    return words;
}

std::string describe_mass(double gm) {
    const double kilograms = gm / constants::G;
    if (!(kilograms > 0.0) || !std::isfinite(kilograms)) {
        return "no mass";
    }
    // Three digits and the power of ten, "7.35e22": masses span too many powers for words.
    int exponent = static_cast<int>(std::floor(std::log10(kilograms)));
    double mantissa = kilograms / std::pow(10.0, exponent);
    if (mantissa >= 9.995) { // would print as 10.00
        mantissa /= 10.0;
        ++exponent;
    }
    std::string words = std::format("{:.2f}e{} kg", mantissa, exponent);
    namespace de440 = constants::de440;
    if (gm >= 0.01 * de440::gm_sun) {
        const double suns = gm / de440::gm_sun;
        // Black holes at the centres of galaxies: millions and billions of them.
        std::string count = three_digits(suns);
        if (suns >= 0.9995e9) {
            count = three_digits(suns / 1.0e9) + " billion";
        } else if (suns >= 0.9995e6) {
            count = three_digits(suns / 1.0e6) + " million";
        } else if (suns >= 1000.0) {
            count = std::format("{:.0f}", suns);
        }
        words += std::format(" ({} solar mass{})", count, std::abs(suns - 1.0) < 0.005 ? "" : "es");
    } else if (gm >= 0.0001 * de440::gm_earth) {
        const double earths = gm / de440::gm_earth;
        words +=
            std::format(" ({} Earth mass{})", earths >= 1000.0 ? std::format("{:.0f}", earths) : three_digits(earths),
                        std::abs(earths - 1.0) < 0.005 ? "" : "es");
    }
    return words;
}

std::string describe(const Impact& impact, const Scenario& scenario) {
    // The lighter of the two is the one that is said to have come to the other.
    std::size_t came = impact.first;
    std::size_t to = impact.second;
    if (scenario.gm[came] > scenario.gm[to]) {
        std::swap(came, to);
    }
    return std::format("{} and {} met {} after the start.", in_a_sentence(scenario.bodies[came].name, true),
                       in_a_sentence(scenario.bodies[to].name), format_duration(impact.time));
}

std::span<const BodyTemplate> body_templates() {
    namespace nominal = constants::nominal;
    // of its trail and its name: the hole itself is drawn black
    constexpr std::array<float, 3> hole = {0.62F, 0.48F, 0.85F};
    static const std::array<BodyTemplate, 12> templates = {{
        {"Moon like ours",
         "An 81st of the Earth's mass",
         BodyKind::ordinary,
         constants::de440::gm_moon,
         1.7374e6,
         {0.75F, 0.75F, 0.75F}},
        {"Planet like the Earth",
         "1 Earth mass",
         BodyKind::ordinary,
         nominal::gm_earth,
         nominal::earth_radius,
         {0.35F, 0.6F, 1.0F}},
        {"Planet like Jupiter",
         "318 Earth masses, a thousandth of the Sun's",
         BodyKind::ordinary,
         nominal::gm_jupiter,
         nominal::jupiter_radius,
         {0.85F, 0.7F, 0.55F}},
        {"Red dwarf",
         "0.12 solar masses, like Proxima Centauri",
         BodyKind::star,
         0.12 * nominal::gm_sun,
         0.15 * nominal::solar_radius,
         {1.0F, 0.55F, 0.35F}},
        {"White dwarf",
         "0.6 solar masses in a body not much larger than the Earth",
         BodyKind::white_dwarf,
         0.6 * nominal::gm_sun,
         0.0126 * nominal::solar_radius,
         {0.9F, 0.93F, 1.0F}},
        {"Star like the Sun",
         "1 solar mass",
         BodyKind::star,
         nominal::gm_sun,
         nominal::solar_radius,
         {1.0F, 0.93F, 0.75F}},
        {"Neutron star (pulsar)",
         "1.4 solar masses, 12 km in radius. A pulsar is one whose beam sweeps past us",
         BodyKind::neutron_star,
         1.4 * nominal::gm_sun,
         12.0e3,
         {0.8F, 0.9F, 1.0F}},
        {"Magnetar",
         "A neutron star with a magnetic field of some 10^10 tesla, which gravity does not notice: the same body",
         BodyKind::neutron_star,
         1.4 * nominal::gm_sun,
         12.0e3,
         {0.9F, 0.8F, 1.0F}},
        {"Black hole of a star's mass", "10 solar masses: what the heaviest stars leave behind", BodyKind::black_hole,
         10.0 * nominal::gm_sun, horizon_radius(10.0 * nominal::gm_sun), hole},
        {"Black hole of a galaxy's centre", "4.3 million solar masses, as at the centre of the Milky Way",
         BodyKind::black_hole, 4.3e6 * nominal::gm_sun, horizon_radius(4.3e6 * nominal::gm_sun), hole},
        {"Black hole of a quasar",
         "A billion solar masses. A quasar's light is that of the gas falling in, which is not modelled",
         BodyKind::black_hole, 1.0e9 * nominal::gm_sun, horizon_radius(1.0e9 * nominal::gm_sun), hole},
        // After the bodies, from the lightest to the heaviest, one that is none to gravity.
        {"Spacecraft",
         "No mass to speak of: it goes where the others' pull takes it, and they do not notice it",
         BodyKind::spacecraft,
         0.0,
         1.65,
         {0.93F, 0.93F, 0.98F}},
    }};
    return templates;
}

double suggest_distance(const Scenario& scenario, std::size_t around) {
    if (around >= scenario.state.size()) {
        return 0.0;
    }
    double nearest = 0.0;
    for (std::size_t other = 0; other < scenario.state.size(); ++other) {
        const double apart = (scenario.state.position[other] - scenario.state.position[around]).norm();
        if (other != around && apart > 0.0 && (nearest == 0.0 || apart < nearest)) {
            nearest = apart;
        }
    }
    if (nearest > 0.0) {
        return 0.5 * nearest;
    }
    return scenario.bodies[around].radius > 0.0 ? 50.0 * scenario.bodies[around].radius : 1.0e9;
}

namespace {

// At rest at the centre of mass again, if there is any mass; and with the step that suits
// the bodies there are now.
void settle(Scenario& scenario) {
    double total = 0.0;
    for (const double gm : scenario.gm) {
        total += gm;
    }
    if (total > 0.0) {
        move_to_barycenter(scenario.gm, scenario.state);
    }
    scenario.suggested_step = suggest_step(scenario.gm, scenario.state);
}

} // namespace

std::optional<AddedBody> with_body(const Scenario& scenario, const NewBody& body) {
    const std::span<const BodyTemplate> kinds = body_templates();
    if (body.kind >= kinds.size() || body.around < 0 || static_cast<std::size_t>(body.around) >= scenario.gm.size() ||
        !std::isfinite(body.distance) || !std::isfinite(body.bearing)) {
        return std::nullopt;
    }
    const BodyTemplate& kind = kinds[body.kind];
    auto around = static_cast<std::size_t>(body.around);
    if (!(body.distance > kind.radius + scenario.bodies[around].radius)) {
        return std::nullopt; // the two would touch
    }
    AddedBody result{.scenario = scenario};
    Scenario& next = result.scenario;

    // A name of its own: lists of the bodies tell them apart by it.
    const std::string wanted = body.name.empty() ? std::string(kind.name) : body.name;
    std::string name = wanted;
    const auto taken = [&](const std::string& candidate) {
        return std::ranges::any_of(next.bodies, [&](const BodyInfo& other) { return other.name == candidate; });
    };
    for (int number = 2; taken(name); ++number) {
        name = std::format("{} {}", wanted, number);
    }
    BodyInfo info{.key = scenario_file_stem(name),
                  .name = name,
                  .gm = kind.gm,
                  .radius = kind.radius,
                  .color = kind.color,
                  .kind = kind.kind};
    const Vec3 outwards(std::cos(body.bearing), std::sin(body.bearing), 0.0);
    const Vec3 onwards(-std::sin(body.bearing), std::cos(body.bearing), 0.0);
    const double speed = std::sqrt((scenario.gm[around] + kind.gm) / body.distance);
    std::size_t added =
        add_body(next, std::move(info), {.position = body.distance * outwards, .velocity = speed * onwards}, around);

    // Into the first view: after the bodies it is of, if that is not all of them.
    if (next.framed > 0 && next.framed < added) {
        const std::size_t place = next.framed;
        const auto from_place = static_cast<std::ptrdiff_t>(place);
        const auto from_added = static_cast<std::ptrdiff_t>(added);
        std::rotate(next.bodies.begin() + from_place, next.bodies.begin() + from_added, next.bodies.end());
        std::rotate(next.gm.begin() + from_place, next.gm.begin() + from_added, next.gm.end());
        State ordered;
        for (std::size_t i = 0; i < next.state.size(); ++i) {
            const std::size_t from = i < place ? i : i == place ? added : i - 1;
            ordered.add(next.state.position[from], next.state.velocity[from]);
        }
        next.state = std::move(ordered);
        ++next.framed;
        if (around >= place) {
            ++around;
        }
        added = place;
    }
    settle(next);
    result.body = added;
    result.around = around;
    return result;
}

std::optional<Scenario> without_body(const Scenario& scenario, std::size_t body) {
    if (scenario.gm.size() < 2 || body >= scenario.gm.size()) {
        return std::nullopt;
    }
    Scenario result = scenario;
    remove_body(result, body);
    settle(result);
    return result;
}

bool add(Session& session, const NewBody& body) {
    const Simulation& simulation = session.simulation();
    auto next = with_body(continued(simulation.scenario(), simulation.state(), simulation.time()), body);
    if (!next) {
        return false;
    }
    session.change(std::move(next->scenario));
    return true;
}

bool remove(Session& session, std::size_t body) {
    const Simulation& simulation = session.simulation();
    auto next = without_body(continued(simulation.scenario(), simulation.state(), simulation.time()), body);
    if (!next) {
        return false;
    }
    session.change(std::move(*next));
    return true;
}

std::filesystem::path kept_file(std::string_view name, const std::filesystem::path& directory) {
    std::string stem = scenario_file_stem(name);
    if (!scenario_group(stem).empty()) {
        stem += "-own"; // not to be taken for the built-in scenario with that key
    }
    return directory / (stem + std::string(scenario_file_ending));
}

std::expected<std::filesystem::path, std::string> keep(const Session& session, std::string_view name,
                                                       const std::filesystem::path& directory) {
    const std::size_t first = name.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return std::unexpected("A scenario needs a name to be kept under.");
    }
    name = name.substr(first, name.find_last_not_of(" \t") - first + 1);
    if (directory.empty()) {
        return std::unexpected("There is no place to keep scenarios in.");
    }
    const Simulation& simulation = session.simulation();
    const Scenario& running = simulation.scenario();
    Scenario scenario = continued(running, simulation.state(), simulation.time());
    const std::filesystem::path file = kept_file(name, directory);
    if (session.changed()) {
        // Its numbers are no longer those of the source alone.
        scenario.description = std::format("Kept from \"{}\".", running.name);
        if (!scenario.source.empty()) {
            scenario.source = "Before it was changed: " + scenario.source;
        }
    }
    scenario.key = file.stem().string();
    scenario.name = std::string(name);
    scenario.suggested_step = simulation.step_size();
    if (auto written = write_scenario_file(scenario, file); !written) {
        return std::unexpected(written.error());
    }
    return file;
}

std::vector<KeptScenario> kept_scenarios(const std::filesystem::path& directory) {
    std::vector<KeptScenario> kept;
    if (directory.empty()) {
        return kept;
    }
    for (const std::filesystem::path& file : scenario_files(directory)) {
        KeptScenario entry{.file = file, .key = file.stem().string(), .name = file.stem().string()};
        if (auto scenario = read_scenario_file(file)) {
            entry.key = scenario->key;
            entry.name = scenario->name;
            entry.description = scenario->description;
        } else {
            entry.error = scenario.error();
        }
        kept.push_back(std::move(entry));
    }
    return kept;
}

bool apply(Session& session, const BodyChange& change) {
    const Simulation& simulation = session.simulation();
    if (!change.valid(simulation.body_count()) || !change.changes()) {
        return false;
    }
    session.change(changed(continued(simulation.scenario(), simulation.state(), simulation.time()), change));
    return true;
}

} // namespace stf::view
