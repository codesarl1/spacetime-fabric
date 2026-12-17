// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Eigen/Core>

#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <vector>

#include "support.hpp"

import stf.core;
import stf.dynamics;
import stf.kernels;
import stf.scenario;
import stf.spacetime;

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using stf::Mat3;
using stf::Mat4;
using stf::MetricPerturbation;
using stf::Vec3;
using stf::test::Bodies;

namespace {

MetricPerturbation metric_at(const Bodies& bodies, const Vec3& point, double inverse_c2, stf::PpnParameters ppn = {}) {
    return stf::metric_perturbation(stf::local_field(bodies.sources(), point, ppn), ppn, inverse_c2);
}

// The exact Schwarzschild metric of a mass at rest at the origin, in isotropic coordinates
// (ct, x, y, z), as the full 4x4 array. u = GM / (c^2 r).
Mat4 isotropic_schwarzschild(double u) {
    Mat4 g = Mat4::Zero();
    const double lapse = (1.0 - 0.5 * u) / (1.0 + 0.5 * u);
    g(0, 0) = -lapse * lapse;
    const double conformal = std::pow(1.0 + 0.5 * u, 4);
    g(1, 1) = g(2, 2) = g(3, 3) = conformal;
    return g;
}

Mat4 flat() {
    Mat4 eta = Mat4::Identity();
    eta(0, 0) = -1.0;
    return eta;
}

} // namespace

// The metric is an expansion in u = GM / (c^2 r). Compared with the exact solution for one mass
// it must agree in every term it claims to have, so the first difference is the next term of
// the exact series: (3/2) u^3 in g_00 and (3/2) u^2 in g_ij.
TEST_CASE("for one mass at rest the metric is the Schwarzschild metric, expanded", "[spacetime][metric]") {
    Bodies bodies;
    bodies.add(1.0, Vec3::Zero());
    const Vec3 point(0.6, -0.3, 0.74); // any direction
    const double r = point.norm();

    const double u = GENERATE(1e-2, 1e-3, 1e-4);
    CAPTURE(u);
    const double inverse_c2 = u * r; // so that GM / (c^2 r) = u
    const MetricPerturbation metric = metric_at(bodies, point, inverse_c2);
    const Mat4 exact = isotropic_schwarzschild(u) - flat();

    CHECK_THAT((exact(0, 0) - metric.h00) / (u * u * u), WithinRel(1.5, 0.02));
    CHECK_THAT((exact(1, 1) - metric.hss) / (u * u), WithinRel(1.5, 0.02));
    CHECK(metric.h0i == Vec3::Zero()); // nothing moves
}

TEST_CASE("the PPN parameters enter the metric where they should", "[spacetime][metric]") {
    Bodies bodies;
    bodies.add(1.0, Vec3::Zero(), Vec3(0.0, 0.5, 0.0));
    const Vec3 point(2.0, 0.0, 0.0);
    const double inverse_c2 = 1.0e-3;
    const double u = 0.5 * inverse_c2; // GM / (c^2 r)

    const MetricPerturbation general_relativity = metric_at(bodies, point, inverse_c2);
    const MetricPerturbation more_nonlinear = metric_at(bodies, point, inverse_c2, {.beta = 2.0, .gamma = 1.0});
    const MetricPerturbation no_space_curvature = metric_at(bodies, point, inverse_c2, {.beta = 1.0, .gamma = 0.0});

    // beta multiplies the w^2 term of g_00.
    CHECK_THAT(more_nonlinear.h00 - general_relativity.h00, WithinRel(-2.0 * u * u, 1e-2));
    CHECK(more_nonlinear.hss == general_relativity.hss);
    // gamma multiplies the curvature of space, and with it the vector part.
    CHECK(no_space_curvature.hss == 0.0);
    CHECK_THAT(general_relativity.hss, WithinRel(2.0 * u, 1e-15));
    CHECK_THAT(no_space_curvature.h0i.y() / general_relativity.h0i.y(), WithinRel(0.5, 1e-15));
    // g_0i = -4 w_i / c^3 in general relativity.
    CHECK_THAT(general_relativity.h0i.y(), WithinRel(-4.0 * 0.5 * 0.5 * std::pow(inverse_c2, 1.5), 1e-15));
    CHECK(general_relativity.h0i.x() == 0.0);
}

TEST_CASE("the metric as a 4x4 array", "[spacetime][metric]") {
    const MetricPerturbation metric{.h00 = 0.1, .h0i = Vec3(0.2, 0.3, 0.4), .hss = 0.5};
    const Mat4 h = metric.matrix();
    CHECK(h == h.transpose());
    CHECK(h(0, 0) == 0.1);
    CHECK(h(0, 1) == 0.2);
    CHECK(h(0, 2) == 0.3);
    CHECK(h(0, 3) == 0.4);
    CHECK(h(1, 1) == 0.5);
    CHECK(h(2, 2) == 0.5);
    CHECK(h(3, 3) == 0.5);
    CHECK(h(1, 2) == 0.0);
}

// A mass moving at constant velocity is a mass at rest seen from a moving frame. Its metric is
// therefore the Schwarzschild metric transformed by a Lorentz boost, an exact result that
// shares nothing with the formulas under test. It checks the vector potential and the
// velocity-dependent terms of the scalar potential.
TEST_CASE("the metric of a moving mass is the Lorentz-boosted Schwarzschild metric", "[spacetime][metric]") {
    const Vec3 velocity(0.6, -0.3, 0.5); // of the mass, in units where GM = 1 and distances are ~1
    const Vec3 mass_position(0.2, 0.1, -0.3);
    const Vec3 point(1.1, -0.6, 0.4);

    // Largest difference from the exact metric in each block, for a given speed of light.
    struct Residual {
        double time_time, time_space, space_space;
    };
    const auto residual = [&](double light_speed) {
        const double inverse_c2 = 1.0 / (light_speed * light_speed);
        Bodies bodies;
        bodies.add(1.0, mass_position, velocity);
        const Mat4 ours = metric_at(bodies, point, inverse_c2).matrix() + flat();

        // Lorentz transformation from our frame to the rest frame of the mass, acting on (ct, x).
        const Vec3 beta = velocity / light_speed;
        const double lorentz = 1.0 / std::sqrt(1.0 - beta.squaredNorm());
        Mat4 boost = Mat4::Identity();
        boost(0, 0) = lorentz;
        boost.block<1, 3>(0, 1) = -lorentz * beta.transpose();
        boost.block<3, 1>(1, 0) = -lorentz * beta;
        boost.block<3, 3>(1, 1) += (lorentz - 1.0) * beta * beta.transpose() / beta.squaredNorm();

        // The field point at t = 0, in the rest frame of the mass.
        Eigen::Vector4d event;
        event << 0.0, point - mass_position;
        const double rest_distance = (boost * event).tail<3>().norm();
        const Mat4 exact = boost.transpose() * isotropic_schwarzschild(inverse_c2 / rest_distance) * boost;

        const Mat4 difference = ours - exact;
        return Residual{std::abs(difference(0, 0)), difference.block<1, 3>(0, 1).cwiseAbs().maxCoeff(),
                        difference.block<3, 3>(1, 1).cwiseAbs().maxCoeff()};
    };

    const Residual slow_light = residual(20.0);
    const Residual fast_light = residual(40.0);
    INFO("c = 20: g_00 " << slow_light.time_time << ", g_0i " << slow_light.time_space << ", g_ij "
                         << slow_light.space_space);
    INFO("ratios when c doubles: " << slow_light.time_time / fast_light.time_time << ", "
                                   << slow_light.time_space / fast_light.time_space << ", "
                                   << slow_light.space_space / fast_light.space_space);

    // The metric keeps g_00 to 1/c^4, g_0i to 1/c^3 and g_ij to 1/c^2. If every kept term is
    // right, what is left is the next order, and doubling c divides it by 2^6, 2^5 and 2^4.
    CHECK_THAT(slow_light.time_time / fast_light.time_time, WithinRel(64.0, 0.15));
    CHECK_THAT(slow_light.time_space / fast_light.time_space, WithinRel(32.0, 0.15));
    CHECK_THAT(slow_light.space_space / fast_light.space_space, WithinRel(16.0, 0.15));
    // And it is small: (v/c)^2 is 0.2 % here, the terms kept in g_00 are about 1e-5.
    CHECK(slow_light.time_time < 1e-7);
}

TEST_CASE("clocks run slow in a gravitational field and when moving", "[spacetime][clocks]") {
    SECTION("at rest in a weak field, by w / c^2") {
        const MetricPerturbation metric{.h00 = 2.0e-8, .h0i = Vec3::Zero(), .hss = 2.0e-8};
        CHECK_THAT(stf::clock_rate_offset(metric), WithinRel(1.0e-8, 1e-7));
    }
    SECTION("moving through flat spacetime, by the Lorentz factor") {
        const MetricPerturbation flat_space{};
        const Vec3 velocity(0.6 * stf::constants::c, 0.0, 0.0);
        CHECK_THAT(stf::clock_rate_offset(flat_space, velocity), WithinRel(1.0 - 0.8, 1e-14)); // sqrt(1 - 0.36)
    }
    SECTION("tiny effects keep their precision") {
        // 1 - sqrt(1 - s) evaluated naively would return zero here.
        const MetricPerturbation metric{.h00 = 2.0e-20, .h0i = Vec3::Zero(), .hss = 0.0};
        CHECK_THAT(stf::clock_rate_offset(metric), WithinRel(1.0e-20, 1e-12));
    }
    SECTION("a clock in flat spacetime at rest keeps coordinate time") {
        CHECK(stf::clock_rate_offset(MetricPerturbation{}) == 0.0);
    }
}

TEST_CASE("clock rates at the Earth match the constants of timekeeping", "[spacetime][clocks]") {
    using namespace stf::constants;
    Bodies earth_alone;
    earth_alone.add(de440::gm_earth, Vec3::Zero());
    const double earth_radius = 6.3710084e6;
    const auto at_radius = [&](double r, const Vec3& velocity) {
        const stf::LocalField field = stf::local_field(earth_alone.sources(), Vec3(r, 0.0, 0.0));
        return stf::clock_rate_offset(stf::metric_perturbation(field), velocity);
    };

    // L_G = 6.969290134e-10 (IAU 2000 Resolution B1.9) is the rate by which clocks on the
    // rotating geoid run slow against a clock far from the Earth. A point mass of the Earth's
    // GM, without the rotation and the bulge, gives it to a quarter of a percent.
    const double surface = at_radius(earth_radius, Vec3::Zero());
    CHECK_THAT(surface, WithinRel(6.969290134e-10, 0.003));

    // GPS satellites: 26 560 km from the centre, 3.874 km/s. Against a clock on the ground they
    // gain 45.7 microseconds a day from the weaker gravity and lose 7.2 from their speed. The
    // satellites' oscillators are built slow by 4.4647e-10 to compensate.
    const double orbit_radius = 2.656175e7;
    const double orbit_speed = std::sqrt(de440::gm_earth / orbit_radius);
    const double satellite = at_radius(orbit_radius, Vec3(0.0, orbit_speed, 0.0));
    const double gain = surface - satellite;
    INFO("GPS clocks gain " << gain * day * 1e6 << " microseconds a day");
    CHECK_THAT(gain, WithinRel(4.4647e-10, 0.01));
    CHECK_THAT(gain * day * 1e6, WithinAbs(38.5, 0.5));
}

// stf.dynamics computes the rate of the Earth's clock from v^2/2 + w; here the same rate comes
// from the metric. They differ only by terms of order 1/c^4.
TEST_CASE("the metric gives the same clock rates as the dynamics module", "[spacetime][clocks]") {
    const stf::Scenario scenario = *stf::make_scenario("solar-system");
    std::vector<double> rates(scenario.gm.size());
    stf::clock_rate_offsets(scenario.gm, scenario.state, rates);

    for (const std::string_view body : {"earth", "mercury", "moon"}) {
        CAPTURE(body);
        std::size_t index = 0;
        while (scenario.bodies[index].key != body) {
            ++index;
        }
        // The body's own potential is excluded: make it massless.
        std::vector<double> gm = scenario.gm;
        gm[index] = 0.0;
        const stf::FieldSources sources = {.gm = gm,
                                           .position = scenario.state.position.view(),
                                           .velocity = scenario.state.velocity.view(),
                                           .radius = {}};
        const stf::LocalField field = stf::local_field(sources, scenario.state.position[index]);
        const double from_metric =
            stf::clock_rate_offset(stf::metric_perturbation(field), scenario.state.velocity[index]);

        CHECK_THAT(from_metric, WithinRel(rates[index], 1e-7));
        CHECK(from_metric != rates[index]); // the 1/c^4 terms are there
    }
}

TEST_CASE("the curvature invariant of one mass is 48 (GM)^2 / (c^4 r^6)", "[spacetime][metric]") {
    using namespace stf::constants;
    Bodies earth_alone;
    earth_alone.add(de440::gm_earth, Vec3(1.0e6, -2.0e6, 3.0e6));
    const Vec3 offset(4.0e6, 3.0e6, -5.0e6);
    const double r = offset.norm();

    const stf::LocalField field = stf::local_field(earth_alone.sources(), Vec3(1.0e6, -2.0e6, 3.0e6) + offset);
    const double curvature = stf::kretschmann_scalar(field.tidal);
    const double schwarzschild = 48.0 * de440::gm_earth * de440::gm_earth / (c2 * c2 * std::pow(r, 6));
    CHECK_THAT(curvature, WithinRel(schwarzschild, 1e-14));

    // The exact invariant uses the areal radius r (1 + GM / (2 c^2 r))^2; at the Earth the
    // difference is 6 GM / (c^2 r), a few parts in a billion.
    const double areal = r * std::pow(1.0 + de440::gm_earth / (2.0 * c2 * r), 2);
    const double exact = 48.0 * de440::gm_earth * de440::gm_earth / (c2 * c2 * std::pow(areal, 6));
    CHECK_THAT(curvature, WithinRel(exact, 1e-8));

    // Without curvature of space (gamma = 0) only half of it remains.
    CHECK_THAT(stf::kretschmann_scalar(field.tidal, {.beta = 1.0, .gamma = 0.0}), WithinRel(0.5 * curvature, 1e-15));
    // No tides, no curvature.
    CHECK(stf::kretschmann_scalar(Mat3::Zero()) == 0.0);
}
