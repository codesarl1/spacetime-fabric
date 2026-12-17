// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <Eigen/Core>

#include <cstddef>
#include <string>
#include <string_view>

import stf.core;
import stf.scenario;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinRel;

namespace {

// A response in the format of the JPL Horizons API, shortened to what the parser reads plus
// some of the surrounding text. The numbers are the Sun's, as downloaded for data/horizons/.
constexpr std::string_view sample = R"(API VERSION: 1.2
API SOURCE: NASA/JPL Horizons API

*******************************************************************************
Ephemeris / API_USER Mon Dec 14 10:16:22 2026 Pasadena, USA      / Horizons
*******************************************************************************
Target body name: Sun (10)                        {source: DE441}
Center body name: Solar System Barycenter (0)     {source: DE441}
Center-site name: BODY CENTER
*******************************************************************************
Start time      : A.D. 2000-Jan-01 12:00:00.0000 TDB
Stop  time      : A.D. 2000-Jan-31 12:00:00.0000 TDB
Step-size       : DISCRETE TIME-LIST
*******************************************************************************
Center geodetic : 0.0, 0.0, 0.0                   {E-lon(deg),Lat(deg),Alt(km)}
Center cylindric: 0.0, 0.0, 0.0                   {E-lon(deg),Dxy(km),Dz(km)}
Center radii    : (undefined)
Output units    : KM-S
Calendar mode   : Mixed Julian/Gregorian
Output type     : GEOMETRIC cartesian states
Output format   : 2 (position and velocity)
Reference frame : Ecliptic of J2000.0
*******************************************************************************
            JDTDB,            Calendar Date (TDB),                      X,                      Y,                      Z,                     VX,                     VY,                     VZ,
**************************************************************************************
$$SOE
2451545.000000000, A.D. 2000-Jan-01 12:00:00.0000, -1.067706805380953E+06, -4.182752718194473E+05,  3.086181725476820E+04,  9.312571926520472E-03, -1.282475570794162E-02, -1.633507186350417E-04,
2451575.000000000, A.D. 2000-Jan-31 12:00:00.0000, -1.043007347943805E+06, -4.509903402147350E+05,  3.042299952962605E+04,  9.746941787582498E-03, -1.242405041027883E-02, -1.758192620086004E-04,
$$EOE
**************************************************************************************

TIME

  Barycentric Dynamical Time ("TDB" or T_eph) output was requested.
)";

// The sample with one piece of text replaced by another.
std::string altered(std::string_view from, std::string_view to) {
    std::string text(sample);
    const std::size_t position = text.find(from);
    REQUIRE(position != std::string::npos);
    text.replace(position, from.size(), to);
    return text;
}

} // namespace

TEST_CASE("a Horizons vector table is read and converted to SI units", "[scenario][horizons]") {
    const auto table = stf::parse_horizons_vectors(sample);
    REQUIRE(table.has_value());

    CHECK(table->target_name == "Sun");
    CHECK(table->target_id == 10);
    CHECK(table->source == "DE441");
    REQUIRE(table->records.size() == 2);

    // Kilometres and km/s in the file; metres and m/s in the program.
    const stf::EphemerisRecord& first = table->records[0];
    CHECK(first.jd_tdb == 2451545.0);
    CHECK_THAT(first.position.x(), WithinRel(-1.067706805380953e9, 1e-15));
    CHECK_THAT(first.position.y(), WithinRel(-4.182752718194473e8, 1e-15));
    CHECK_THAT(first.position.z(), WithinRel(3.086181725476820e7, 1e-15));
    CHECK_THAT(first.velocity.x(), WithinRel(9.312571926520472, 1e-15));
    CHECK_THAT(first.velocity.y(), WithinRel(-12.82475570794162, 1e-15));
    CHECK_THAT(first.velocity.z(), WithinRel(-0.1633507186350417, 1e-15));

    CHECK(table->records[1].jd_tdb == 2451575.0);
    CHECK_THAT(table->records[1].velocity.z(), WithinRel(-0.1758192620086004, 1e-15));
}

TEST_CASE("records are found by epoch", "[scenario][horizons]") {
    const auto table = stf::parse_horizons_vectors(sample);
    REQUIRE(table.has_value());

    CHECK(table->at(2451545.0) == &table->records[0]);
    CHECK(table->at(2451575.0) == &table->records[1]);
    CHECK(table->at(2451575.0 + 5.0e-9) == &table->records[1]); // within a millisecond
    CHECK(table->at(2451575.001) == nullptr);
    CHECK(table->at(2451560.0) == nullptr);
}

TEST_CASE("names with parentheses and negative ids are understood", "[scenario][horizons]") {
    const auto asteroid = stf::parse_horizons_vectors(
        altered("Sun (10)                        {source: DE441}", "1 Ceres (A801 AA) (2000001)  {source: JPL#48}"));
    REQUIRE(asteroid.has_value());
    CHECK(asteroid->target_name == "1 Ceres (A801 AA)");
    CHECK(asteroid->target_id == 2000001);
    CHECK(asteroid->source == "JPL#48");

    const auto spacecraft = stf::parse_horizons_vectors(altered("Sun (10)", "Voyager 1 (spacecraft) (-31)"));
    REQUIRE(spacecraft.has_value());
    CHECK(spacecraft->target_name == "Voyager 1 (spacecraft)");
    CHECK(spacecraft->target_id == -31);
}

TEST_CASE("Windows line endings are accepted", "[scenario][horizons]") {
    std::string text;
    for (const char character : sample) {
        if (character == '\n') {
            text += '\r';
        }
        text += character;
    }
    const auto table = stf::parse_horizons_vectors(text);
    REQUIRE(table.has_value());
    CHECK(table->records.size() == 2);
    CHECK(table->target_name == "Sun");
}

// Numbers in another frame, unit or relative to another centre would be read without
// complaint and be silently wrong, so the parser insists on being told what it is reading.
TEST_CASE("data in a frame or unit the project does not work in is refused", "[scenario][horizons]") {
    SECTION("another centre") {
        const auto table = stf::parse_horizons_vectors(altered("Solar System Barycenter (0)", "Sun (10)"));
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("relative to 'Sun'"));
    }
    SECTION("another unit") {
        const auto table = stf::parse_horizons_vectors(altered("KM-S", "AU-D"));
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("AU-D"));
    }
    SECTION("another frame") {
        const auto table = stf::parse_horizons_vectors(altered("Ecliptic of J2000.0", "ICRF"));
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("ICRF"));
    }
    SECTION("apparent instead of geometric states") {
        const auto table =
            stf::parse_horizons_vectors(altered("GEOMETRIC cartesian states", "ASTROMETRIC cartesian states"));
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("ASTROMETRIC"));
    }
    SECTION("another time scale") {
        const auto table = stf::parse_horizons_vectors(altered("JDTDB,", "JDUT,"));
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("time scale"));
    }
    SECTION("a missing statement") {
        const auto table = stf::parse_horizons_vectors(altered("Output units    : KM-S\n", ""));
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("not stated"));
    }
}

TEST_CASE("damaged data is refused with the line number", "[scenario][horizons]") {
    SECTION("empty input") {
        CHECK_FALSE(stf::parse_horizons_vectors("").has_value());
    }
    SECTION("an error message from the service instead of a table") {
        const auto table = stf::parse_horizons_vectors("API VERSION: 1.2\nNo ephemeris for target \"Foo\"\n");
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("$$SOE"));
    }
    SECTION("a table cut short") {
        const std::string text(sample.substr(0, sample.find("$$EOE")));
        const auto table = stf::parse_horizons_vectors(text);
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("$$EOE"));
    }
    SECTION("a table without rows") {
        const std::size_t begin = sample.find("$$SOE") + 6;
        const std::size_t end = sample.find("$$EOE");
        std::string text(sample);
        text.erase(begin, end - begin);
        const auto table = stf::parse_horizons_vectors(text);
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("empty"));
    }
    SECTION("a number that is not one") {
        const auto table = stf::parse_horizons_vectors(altered("3.086181725476820E+04", "3.0861817x5476820E+04"));
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("line 27"));
        CHECK_THAT(table.error(), ContainsSubstring("not a number"));
    }
    SECTION("a missing field") {
        const auto table = stf::parse_horizons_vectors(altered(" -1.633507186350417E-04,", ""));
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("line 27"));
    }
    SECTION("a table with more columns than requested") {
        const auto table = stf::parse_horizons_vectors(
            altered("-1.633507186350417E-04,", "-1.633507186350417E-04, 1.0E+00, 2.0E+00,"));
        REQUIRE_FALSE(table.has_value());
        CHECK_THAT(table.error(), ContainsSubstring("more than 8 fields"));
    }
    SECTION("an infinite value") {
        const auto table = stf::parse_horizons_vectors(altered("3.086181725476820E+04", "inf"));
        CHECK_FALSE(table.has_value());
    }
}
