// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <array>
#include <cstddef>
#include <expected>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "horizons_data.hpp" // generated from data/horizons/ by cmake/EmbedText.cmake

module stf.scenario;

import stf.core;

namespace stf {

namespace {

namespace gm = constants::de440;

// Gravitational parameters: JPL DE440 (see stf.core:constants).
//
// Radii are for drawing only. Sun: nominal solar radius, IAU 2015 Resolution B3. Planets, Moon
// and Pluto: mean radii from the IAU Working Group on Cartographic Coordinates and Rotational
// Elements, report 2015 (Archinal et al. 2018, Celest. Mech. Dyn. Astron. 130:22). For the
// planets with moons other than the Earth the entry stands for the whole system (its GM and
// the position of its barycentre) and is drawn with the planet's radius.
//
// The shapes of the Earth and the Sun are those of DE440 (see stf.core:constants): the Earth's
// zonal harmonics to the fifth degree with its axis moved as DE440 moves it, and the Sun's
// flattening J2 about its fixed axis. The other entries are points: the planets with moons
// stand for their whole systems, whose barycentre is not where the planet's shape is.
//
// Both lists are made on first use, not when the program starts: their entries hold strings, and
// a list made at start-up could be read, from another library's start-up, before it is made.
Figure earth_figure() {
    namespace de440 = constants::de440;
    return Figure{.radius = de440::earth_figure_radius,
                  .zonal = {de440::earth_j2, de440::earth_j3, de440::earth_j4, de440::earth_j5},
                  .pole_model = PoleModel::earth};
}

Figure sun_figure() {
    namespace de440 = constants::de440;
    return Figure{.radius = de440::sun_figure_radius,
                  .zonal = {de440::sun_j2},
                  .pole_model = PoleModel::fixed,
                  .pole = ecliptic_direction(de440::sun_pole_right_ascension, de440::sun_pole_declination)};
}

BodyInfo shaped(BodyInfo body, Figure figure) {
    body.figure = std::move(figure);
    return body;
}

const std::array<BodyInfo, 11>& catalogue() {
    static const std::array<BodyInfo, 11> entries = {
        shaped(BodyInfo{"sun", "Sun", 10, gm::gm_sun, 695'700.0e3, {1.00F, 0.86F, 0.42F}, BodyKind::star},
               sun_figure()),
        BodyInfo{"mercury", "Mercury", 199, gm::gm_mercury, 2'439.4e3, {0.62F, 0.60F, 0.58F}},
        BodyInfo{"venus", "Venus", 299, gm::gm_venus, 6'051.8e3, {0.91F, 0.80F, 0.56F}},
        shaped(BodyInfo{"earth", "Earth", 399, gm::gm_earth, 6'371.0084e3, {0.27F, 0.52F, 0.95F}}, earth_figure()),
        BodyInfo{"moon", "Moon", 301, gm::gm_moon, 1'737.4e3, {0.78F, 0.78F, 0.78F}},
        BodyInfo{"mars", "Mars", 4, gm::gm_mars_system, 3'389.5e3, {0.86F, 0.42F, 0.26F}},
        BodyInfo{"jupiter", "Jupiter", 5, gm::gm_jupiter_system, 69'911.0e3, {0.85F, 0.71F, 0.52F}},
        BodyInfo{"saturn", "Saturn", 6, gm::gm_saturn_system, 58'232.0e3, {0.90F, 0.81F, 0.58F}},
        BodyInfo{"uranus", "Uranus", 7, gm::gm_uranus_system, 25'362.0e3, {0.62F, 0.86F, 0.90F}},
        BodyInfo{"neptune", "Neptune", 8, gm::gm_neptune_system, 24'622.0e3, {0.30F, 0.45F, 0.92F}},
        BodyInfo{"pluto", "Pluto", 9, gm::gm_pluto_system, 1'188.3e3, {0.76F, 0.66F, 0.56F}},
    };
    return entries;
}

// Spacecraft. Their masses pull on nothing measurably (Ulysses: 370 kg at launch, the Sun
// 2e30 kg): they are bodies without a mass, which follow the field of the others. Radii
// are for drawing only: half the largest size.
//
// Ulysses (ESA and NASA, 1990 to 2009) was sent to Jupiter, whose pull in February 1992
// turned its orbit 80 degrees out of the plane of the planets, so that it passed over both
// poles of the Sun every 6.2 years. Its body was 3.2 m x 3.3 m x 2.1 m.
//
// The others are those of the missions among the built-in scenarios (see scenarios.cpp). Their
// sizes, rounded: Voyager's dish is 3.7 m across, Pioneer's 2.7 m; New Horizons is 2.7 m at its
// widest, Cassini 6.8 m tall, Juno 20 m across its solar panels, Parker Solar Probe 3 m tall;
// Mangalyaan and Chandrayaan-1 are boxes of about 1.5 m, Chandrayaan-2's orbiter is 5.8 m
// across its panels, Chandrayaan-3's lander on its propulsion module 3.9 m tall, and Artemis
// I's Orion 19 m across its panels.
const std::array<BodyInfo, 13>& spacecraft() {
    static const std::array<BodyInfo, 13> entries = {
        BodyInfo{"ulysses", "Ulysses", -55, 0.0, 1.65, {0.93F, 0.93F, 0.98F}, BodyKind::spacecraft},
        BodyInfo{"voyager-1", "Voyager 1", -31, 0.0, 1.85, {1.00F, 0.84F, 0.45F}, BodyKind::spacecraft},
        BodyInfo{"voyager-2", "Voyager 2", -32, 0.0, 1.85, {0.55F, 0.85F, 1.00F}, BodyKind::spacecraft},
        BodyInfo{"pioneer-10", "Pioneer 10", -23, 0.0, 1.37, {0.95F, 0.70F, 0.95F}, BodyKind::spacecraft},
        BodyInfo{"new-horizons", "New Horizons", -98, 0.0, 1.35, {0.65F, 1.00F, 0.70F}, BodyKind::spacecraft},
        BodyInfo{"cassini", "Cassini", -82, 0.0, 3.4, {1.00F, 0.75F, 0.55F}, BodyKind::spacecraft},
        BodyInfo{"juno", "Juno", -61, 0.0, 10.0, {0.70F, 0.80F, 1.00F}, BodyKind::spacecraft},
        BodyInfo{
            "parker-solar-probe", "Parker Solar Probe", -96, 0.0, 1.5, {1.00F, 0.60F, 0.45F}, BodyKind::spacecraft},
        BodyInfo{"mangalyaan", "Mangalyaan", -3, 0.0, 0.75, {1.00F, 0.65F, 0.35F}, BodyKind::spacecraft},
        BodyInfo{"chandrayaan-1", "Chandrayaan-1", -86, 0.0, 0.75, {0.95F, 0.95F, 0.60F}, BodyKind::spacecraft},
        BodyInfo{"chandrayaan-2", "Chandrayaan-2", -152, 0.0, 2.9, {0.60F, 0.95F, 0.90F}, BodyKind::spacecraft},
        BodyInfo{"chandrayaan-3", "Chandrayaan-3", -158, 0.0, 1.95, {1.00F, 0.80F, 0.60F}, BodyKind::spacecraft},
        BodyInfo{"artemis-1", "Artemis I", -1023, 0.0, 9.5, {0.85F, 0.85F, 1.00F}, BodyKind::spacecraft},
    };
    return entries;
}

// The embedded Horizons responses, parsed on first use; one table per catalogue entry, then
// one per spacecraft.
const std::vector<EphemerisTable>& reference_tables() {
    static const std::vector<EphemerisTable> tables = [] {
        std::vector<EphemerisTable> result;
        result.reserve(catalogue().size() + spacecraft().size());
        std::vector<const BodyInfo*> all;
        for (const BodyInfo& body : catalogue()) {
            all.push_back(&body);
        }
        for (const BodyInfo& craft : spacecraft()) {
            all.push_back(&craft);
        }
        for (const BodyInfo* entry : all) {
            const BodyInfo& body = *entry;
            const embedded::EmbeddedText* file = nullptr;
            for (const embedded::EmbeddedText& candidate : embedded::horizons_files) {
                if (candidate.key == body.key) {
                    file = &candidate;
                }
            }
            if (file == nullptr) {
                throw std::logic_error("no built-in ephemeris for " + std::string(body.key));
            }
            auto table = parse_horizons_vectors(file->content);
            if (!table) {
                throw std::logic_error("built-in ephemeris for " + std::string(body.key) + ": " + table.error());
            }
            // The states at the starts of the missions, kept apart from those above, which are
            // the reference the simulation is checked against.
            for (const embedded::EmbeddedText& candidate : embedded::horizons_files) {
                if (candidate.key != "missions/" + std::string(body.key)) {
                    continue;
                }
                auto more = parse_horizons_vectors(candidate.content);
                if (!more || more->target_id != body.horizons_id) {
                    throw std::logic_error("built-in ephemeris for the missions, " + std::string(body.key) + ": " +
                                           (more ? "another body" : more.error()));
                }
                table->records.insert(table->records.end(), more->records.begin(), more->records.end());
            }
            if (table->target_id != body.horizons_id) {
                throw std::logic_error("built-in ephemeris for " + std::string(body.key) +
                                       " describes another body: " + table->target_name);
            }
            result.push_back(std::move(*table));
        }
        return result;
    }();
    return tables;
}

} // namespace

std::span<const BodyInfo> body_catalogue() noexcept {
    return catalogue();
}

std::span<const BodyInfo> spacecraft_catalogue() noexcept {
    return spacecraft();
}

double horizon_radius(double gm) noexcept {
    return gm / constants::c2;
}

const BodyInfo* find_body(std::string_view key) noexcept {
    for (const BodyInfo& body : catalogue()) {
        if (body.key == key) {
            return &body;
        }
    }
    for (const BodyInfo& craft : spacecraft()) {
        if (craft.key == key) {
            return &craft;
        }
    }
    return nullptr;
}

const EphemerisTable* reference_ephemeris(std::string_view body_key) {
    const BodyInfo* body = find_body(body_key);
    if (body == nullptr) {
        return nullptr;
    }
    const bool is_craft = body >= spacecraft().data() && body < spacecraft().data() + spacecraft().size();
    const std::size_t index = is_craft ? catalogue().size() + static_cast<std::size_t>(body - spacecraft().data())
                                       : static_cast<std::size_t>(body - catalogue().data());
    return &reference_tables()[index];
}

} // namespace stf
