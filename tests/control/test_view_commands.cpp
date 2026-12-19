// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands about the field, the view, the camera and the picture.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <Eigen/Core>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "commands_support.hpp"
#include "support.hpp"

import stf.control;
import stf.engine;
import stf.gfx;
import stf.view;

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinRel;
using stf::Vec3;
using stf::control::Failure;
using stf::testing::Driven;
using stf::testing::Json;
using stf::testing::Scratch;
using stf::testing::vector;
using namespace stf::testing::commands;

TEST_CASE("the field at places is the engine's", "[control][commands]") {
    Driven driven("sun-earth-moon");
    driven.call("simulation_step", {{"steps", 2}});
    const stf::Simulation& simulation = driven.session.simulation();
    const Vec3 earth = simulation.state().position[1];
    const std::vector<Vec3> places = {earth + Vec3(7.0e6, 0.0, 0.0), earth + Vec3(1.0e6, 2.0e6, -3.0e6),
                                      Vec3(4.0e12, -1.0e12, 2.0e11)};
    Json points = Json::array();
    stf::Vec3Array at;
    for (const Vec3& place : places) {
        points.push_back({place.x(), place.y(), place.z()});
        at.push_back(place);
    }
    std::vector<double> radii;
    for (const stf::BodyInfo& body : simulation.bodies()) {
        radii.push_back(body.radius);
    }
    const stf::FieldSources sources = {.gm = simulation.gm(),
                                       .position = simulation.state().position.view(),
                                       .velocity = simulation.state().velocity.view(),
                                       .radius = radii};
    std::vector<double> potential(places.size());
    stf::Vec3Array pull(places.size());
    stf::SymTensorArray tide(places.size());
    stf::evaluate_potential(sources, std::as_const(at).view(), potential);
    stf::evaluate_gradient(sources, std::as_const(at).view(), pull.view());
    stf::evaluate_tidal(sources, std::as_const(at).view(), tide.view());

    const Json field = driven.call("field_at", {{"points", points}});
    CHECK(field.at("time") == simulation.time());
    REQUIRE(field.at("points").size() == places.size());
    for (std::size_t i = 0; i < places.size(); ++i) {
        CAPTURE(i);
        const Json& told = field["points"][i];
        CHECK(vector(told.at("point")) == places[i]);
        CHECK(told.at("clock_slowing") == potential[i] / stf::constants::c2);
        CHECK(vector(told.at("pull")) == pull[i]);
        CHECK(told.at("tide") == Json::array({tide.xx[i], tide.xy[i], tide.xz[i], tide.yy[i], tide.yz[i], tide.zz[i]}));
    }
    // In numbers one knows: 600 km up clocks run slow by the Sun's 1e-8 and the Earth's 6e-10,
    // and things fall towards the Earth at more than 8 m/s^2.
    CHECK(field["points"][0].at("clock_slowing") > 1.04e-8);
    CHECK(field["points"][0].at("clock_slowing") < 1.07e-8);
    CHECK(field["points"][0].at("pull")[0] < -8.0);
}

TEST_CASE("the view is read and set by command", "[control][commands]") {
    Driven driven("sun-earth-moon");
    const Json before = driven.call("view_get");
    const stf::view::ViewSettings& settings = driven.session.settings();
    CHECK(before.at("focus") ==
          driven.session.simulation().bodies()[static_cast<std::size_t>(settings.focus_body)].key);
    CHECK(before.at("body_scale") == settings.body_scale);
    CHECK(before.at("show_trails") == settings.show_trails);
    CHECK(before.at("trail_frame") == "barycentre");
    CHECK(before.at("trail_color") == "body");
    CHECK(before.at("trail_measured_from") == "barycentre");
    CHECK(before.at("trail_colored") == "every");
    CHECK(before.at("fabric").at("form") == "sheet");
    CHECK(before.at("fabric").at("field") == "local");
    CHECK(before.at("fabric").at("plane") == "ecliptic");
    CHECK(before.at("fabric").at("transform") == "logarithmic");
    CHECK(before.at("fabric").at("depth") == settings.fabric.depth);
    CHECK(before.at("fabric").at("shell_count") == settings.fabric.shell_count);
    CHECK(before.at("fabric").at("lattice_color") == "curvature");
    CHECK(before.at("section").at("shown") == false);
    CHECK(before.at("section").at("from") == "sun"); // from the heaviest body through the next
    CHECK(before.at("section").at("through") == "earth");
    CHECK(before.at("section").at("without").is_null());
    CHECK(before.at("camera").at("distance") == driven.session.camera().distance);
    CHECK(before.at("camera").at("yaw") == driven.session.camera().yaw);
    CHECK(before.at("camera").at("pitch") == driven.session.camera().pitch);
    CHECK(before.at("camera").at("orthographic") == false);
    CHECK(vector(before.at("camera").at("focus")) == driven.session.camera().focus);
    CHECK(vector(before.at("camera").at("eye")) == driven.session.camera().eye());

    // Everything at once; what comes back is the view as it then is.
    const Json wanted = {{"focus", "moon"},
                         {"body_scale", 20.0},
                         {"min_body_pixels", 5.0},
                         {"show_trails", false},
                         {"trail_frame", "earth"},
                         {"trail_fade", 0.5},
                         {"trail_color", "orbital_energy"},
                         {"trail_measured_from", "earth"},
                         {"trail_colored", "moon"},
                         {"line_width", 2.5},
                         {"fabric", {{"form", "shells"},        {"field", "whole"},
                                     {"plane", "two_bodies"},   {"plane_bodies", {"sun", 2}},
                                     {"flatten", false},        {"transform", "linear"},
                                     {"dynamic_range", 50.0},   {"depth", 0.25},
                                     {"auto_range", false},     {"detail", 2},
                                     {"show_grid", false},      {"show_flat_grid", false},
                                     {"opacity", 0.5},          {"lattice_extent", 0.75},
                                     {"lattice_strength", 2.0}, {"lattice_color", "slowing"},
                                     {"lattice_opacity", 0.25}, {"shell_extent", 2.0},
                                     {"shell_count", 5},        {"shell_cut", true},
                                     {"shell_opacity", 0.75}}},
                         {"section", {{"shown", true}, {"from", "earth"}, {"through", "moon"}, {"without", "sun"}}},
                         {"camera", {{"distance", 2.0e9}, {"yaw", 1.0}, {"pitch", 0.25}, {"orthographic", true}}}};
    const Json after = driven.call("view_set", wanted);
    CHECK(after == driven.call("view_get"));
    CHECK(settings.focus_body == 2);
    CHECK(settings.body_scale == 20.0);
    CHECK(settings.min_body_pixels == 5.0);
    CHECK_FALSE(settings.show_trails);
    CHECK(settings.trail_frame == 1);
    CHECK(settings.trail_fade == 0.5F);
    CHECK(settings.trail_color == stf::view::TrailColor::orbital_energy);
    CHECK(settings.trail_measured_from == 1);
    CHECK(settings.trail_colored == 2);
    CHECK(settings.line_width == 2.5F);
    const stf::view::FabricSettings& fabric = settings.fabric;
    CHECK(fabric.form == stf::view::FabricForm::shells);
    CHECK(fabric.frame == stf::view::FieldFrame::barycentric);
    CHECK(fabric.plane == stf::view::SheetPlane::two_bodies);
    CHECK(fabric.plane_body_a == 0);
    CHECK(fabric.plane_body_b == 2);
    CHECK_FALSE(fabric.flatten);
    CHECK(fabric.transform == stf::DepthTransform::linear);
    CHECK(fabric.dynamic_range == 50.0);
    CHECK(fabric.depth == 0.25);
    CHECK_FALSE(fabric.auto_range);
    CHECK(fabric.detail == 2);
    CHECK_FALSE(fabric.show_grid);
    CHECK_FALSE(fabric.show_flat_grid);
    CHECK(fabric.opacity == 0.5);
    CHECK(fabric.lattice_extent == 0.75);
    CHECK(fabric.lattice_strength == 2.0);
    CHECK(fabric.lattice_color == stf::view::LatticeColor::clock_slowing);
    CHECK(fabric.lattice_opacity == 0.25);
    CHECK(fabric.shell_extent == 2.0);
    CHECK(fabric.shell_count == 5);
    CHECK(fabric.shell_cut);
    CHECK(fabric.shell_opacity == 0.75);
    CHECK(settings.section.shown);
    CHECK(settings.section.body_a == 1);
    CHECK(settings.section.body_b == 2);
    CHECK(settings.section.without == 0);
    CHECK(driven.session.camera().distance == 2.0e9);
    CHECK(driven.session.camera().yaw == 1.0);
    CHECK(driven.session.camera().pitch == 0.25);
    CHECK(driven.session.camera().orthographic);
    // The camera looks at what it now follows.
    CHECK(driven.session.camera().focus == driven.session.shown().position[2]);
    for (const auto& [name, value] : wanted.items()) {
        if (name != "camera" && name != "fabric" && name != "section") {
            CAPTURE(name);
            CHECK(after.at(name) == value);
        }
    }
    CHECK(after.at("fabric").at("plane_bodies") == Json::array({"sun", "moon"}));
    CHECK(after.at("section") == Json({{"shown", true}, {"from", "earth"}, {"through", "moon"}, {"without", "sun"}}));

    // One thing alone leaves the rest; the barycentre is followed by name; a cut without a
    // body left out.
    CHECK(driven.call("view_set", {{"fabric", {{"form", "lattice"}}}}).at("fabric").at("shell_count") == 5);
    CHECK(fabric.form == stf::view::FabricForm::lattice);
    CHECK(driven.call("view_set", {{"focus", "barycentre"}}).at("focus") == "barycentre");
    CHECK(settings.focus_body == stf::view::barycenter);
    // (Spelt either way; it is told back in the one spelling.)
    CHECK(driven.call("view_set", {{"focus", "earth"}}).at("focus") == "earth");
    CHECK(driven.call("view_set", {{"focus", "barycenter"}}).at("focus") == "barycentre");
    CHECK(settings.focus_body == stf::view::barycenter);
    CHECK(driven.call("view_set", {{"section", {{"without", false}}}}).at("section").at("without").is_null());
    CHECK(settings.section.without == -1);
    CHECK(settings.section.shown);

    // What is refused changes nothing, not even what came before it in the same command.
    const Json kept = driven.call("view_get");
    const auto refused = [&](const Json& arguments, std::string_view why) {
        const Failure failure = driven.fails("view_set", arguments);
        CHECK(failure.kind == Failure::Kind::refused);
        CHECK_THAT(failure.message, ContainsSubstring(std::string(why)));
        CHECK(driven.call("view_get") == kept);
    };
    refused(Json::object(), "nothing to set");
    refused({{"body_scale", 3.0}, {"focus", "pluto"}}, "no body with the key \"pluto\"");
    refused({{"show_trails", true}, {"fabric", {{"depth", 0.5}, {"plane_bodies", {1, 1}}}}},
            "names the same one twice");
    refused({{"camera", {{"yaw", 2.0}}}, {"section", {{"from", 7}}}}, "there is no body 7");
    refused({{"section", {{"without", true}}}}, "false for none");
}

TEST_CASE("the camera is turned and brought back by command", "[control][commands]") {
    Driven driven("sun-earth-moon");
    stf::view::Session twin(*stf::make_scenario("sun-earth-moon"));
    for (const std::string_view from : {"above", "side", "isometric", "oblique"}) {
        CAPTURE(from);
        const Json turned = driven.call("view_look_from", {{"from", from}});
        twin.look_from(from == "above"       ? stf::view::Outlook::above
                       : from == "side"      ? stf::view::Outlook::side
                       : from == "isometric" ? stf::view::Outlook::isometric
                                             : stf::view::Outlook::oblique);
        CHECK(turned.at("camera").at("yaw") == twin.camera().yaw);
        CHECK(turned.at("camera").at("pitch") == twin.camera().pitch);
        CHECK(turned.at("camera").at("orthographic") == twin.camera().orthographic);
        CHECK(driven.session.camera().pitch == twin.camera().pitch);
    }
    CHECK(driven.fails("view_look_from", {{"from", "below"}}).kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("view_look_from").kind == Failure::Kind::bad_arguments);

    driven.call("view_set", {{"camera", {{"distance", 1.0e6}}}});
    twin.camera().distance = 1.0e6;
    const Json framed = driven.call("view_frame_all");
    twin.frame_all();
    CHECK(framed.at("camera").at("distance") == twin.camera().distance);
    CHECK(driven.session.camera().distance == twin.camera().distance);
    CHECK(twin.camera().distance > 1.0e11); // far enough back to see the Sun from the Earth
}

TEST_CASE("what the picture shows is told: the form of the fabric and where the bodies are", "[control][commands]") {
    Driven driven("sun-earth-moon");
    driven.host.width = 800;
    driven.host.height = 600;
    driven.call("view_set", {{"focus", "earth"}});
    const auto key_of = [&](int body) {
        return body < 0 ? Json(nullptr)
                        : Json(driven.session.simulation().bodies()[static_cast<std::size_t>(body)].key);
    };
    Json picture = driven.call("picture_describe");
    CHECK(picture.at("width") == 800);
    CHECK(picture.at("height") == 600);
    CHECK(picture.at("time") == 0.0);
    CHECK(picture.at("fabric") == "sheet");
    REQUIRE(picture.at("sheet").is_object());
    CHECK(picture.at("lattice").is_null());
    CHECK(picture.at("shells").is_null());
    const stf::view::FabricLegend& legend = driven.session.legend();
    REQUIRE(legend.shown);
    CHECK(picture["sheet"].at("deepest_slowing") == legend.deepest_slowing);
    CHECK(picture["sheet"].at("deepest") == legend.deepest);
    CHECK(picture["sheet"].at("grid_spacing") == legend.grid_spacing);
    CHECK(picture["sheet"].at("grid_spacing_in_words") == stf::view::describe_length(legend.grid_spacing));
    CHECK(picture["sheet"].at("radius") == legend.sheet_radius);
    CHECK(picture["sheet"].at("flat_grid") == true);
    CHECK(picture["sheet"].at("exaggeration") == legend.exaggeration(legend.mapping.floor));
    CHECK(picture["sheet"].at("exaggeration_deepest") == legend.exaggeration(legend.deepest_slowing));
    CHECK(picture["sheet"].at("exaggeration_deepest") <= picture["sheet"].at("exaggeration"));
    CHECK(picture["sheet"].at("exaggeration") > 1.0e3); // the sheet is drawn far deeper than true proportion
    CHECK(picture["sheet"].at("falling_with") == key_of(legend.local_to));
    CHECK(picture["sheet"].at("falling_with") ==
          "earth"); // the field is the one found falling with what the camera follows
    CHECK(vector(picture["sheet"].at("normal")) == legend.normal);
    // The bodies: the one the camera follows is in the middle of the picture.
    REQUIRE(picture.at("bodies").size() == 3);
    const std::span<const stf::view::BodyMarker> markers = driven.session.markers();
    REQUIRE(markers.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        const Json& body = picture["bodies"][i];
        CAPTURE(i);
        CHECK(body.at("key") == driven.session.simulation().bodies()[markers[i].body].key);
        CHECK(body.at("in_front") == markers[i].in_front);
        if (markers[i].in_front) {
            CHECK(body.at("x") == markers[i].screen.x);
            CHECK(body.at("y") == markers[i].screen.y);
            CHECK(body.at("range") == markers[i].screen.range);
            CHECK(body.at("radius_pixels") == markers[i].radius_pixels);
            CHECK(body.at("drawn_larger_than_it_is") == markers[i].is_marker);
        }
    }
    const Json& earth = picture["bodies"][1];
    REQUIRE(earth.at("in_front") == true);
    CHECK(earth.at("in_the_picture") == true);
    CHECK(std::abs(earth.at("x").get<double>() - 400.0) < 80.0);
    CHECK(picture.at("drawn").at("spheres") == driven.session.compose(800, 600).spheres.size());
    CHECK(picture.at("drawn").at("spheres") >= 2);
    CHECK(vector(picture.at("camera").at("eye")) == driven.session.drawn_camera().eye());

    // The lattice, by the size asked for.
    driven.call("view_set", {{"fabric", {{"form", "lattice"}, {"lattice_color", "slowing"}}}});
    picture = driven.call("picture_describe", {{"width", 320}, {"height", 200}});
    CHECK(picture.at("width") == 320);
    CHECK(picture.at("height") == 200);
    CHECK(picture.at("fabric") == "lattice");
    CHECK(picture.at("sheet").is_null());
    REQUIRE(picture.at("lattice").is_object());
    const stf::view::LatticeLegend& lattice = driven.session.lattice_legend();
    CHECK(picture["lattice"].at("exaggeration") == lattice.exaggeration);
    CHECK(picture["lattice"].at("exaggeration") > 1.0);
    CHECK(picture["lattice"].at("gamma") == 1.0);
    CHECK(picture["lattice"].at("spacing") == lattice.spacing);
    CHECK(picture["lattice"].at("spacing_in_words") == stf::view::describe_length(lattice.spacing));
    CHECK(picture["lattice"].at("colored_by") == "slowing");
    CHECK(picture["lattice"].at("drawn_pull") == lattice.drawn_pull);
    CHECK(picture["lattice"].at("real_pull") == lattice.real_pull);
    CHECK(picture["lattice"].at("pulled_hardest_by") ==
          driven.session.simulation().bodies()[static_cast<std::size_t>(lattice.strongest)].key);

    // The shells, cut open.
    driven.call("view_set", {{"fabric", {{"form", "shells"}, {"shell_cut", true}, {"shell_count", 4}}}});
    picture = driven.call("picture_describe");
    CHECK(picture.at("fabric") == "shells");
    CHECK(picture.at("lattice").is_null());
    REQUIRE(picture.at("shells").is_object());
    const stf::view::ShellLegend& shells = driven.session.shell_legend();
    REQUIRE(shells.shown);
    CHECK(picture["shells"].at("cut") == true);
    CHECK(picture["shells"].at("radius") == shells.radius);
    CHECK(picture["shells"].at("falling_with") == key_of(shells.local_to));
    REQUIRE(picture["shells"].at("shells").size() == shells.shells.size());
    REQUIRE(shells.shells.size() >= 2);
    CHECK(shells.shells.size() <= 4);
    for (std::size_t i = 0; i < shells.shells.size(); ++i) {
        CHECK(picture["shells"]["shells"][i].at("clock_slowing") == shells.shells[i].slowing);
        CHECK(picture["shells"]["shells"][i].at("color") ==
              Json::array({shells.shells[i].color[0], shells.shells[i].color[1], shells.shells[i].color[2]}));
    }
    CHECK(picture["shells"]["shells"][0].at("clock_slowing") <
          picture["shells"]["shells"][1].at("clock_slowing")); // the outermost first

    // No fabric at all.
    driven.call("view_set", {{"fabric", {{"form", "none"}}}});
    picture = driven.call("picture_describe");
    CHECK(picture.at("fabric") == "none");
    CHECK(picture.at("sheet").is_null());
    CHECK(picture.at("shells").is_null());
    // The trails' colour scale: none while they are in their bodies' colours...
    CHECK(picture.at("trails").is_null());
    // ...and the Moon's distance from the Earth along its trail when they are coloured by it.
    driven.call("simulation_step", {{"steps", 200}});
    driven.call("view_set", {{"show_trails", true},
                             {"trail_color", "distance"},
                             {"trail_measured_from", "earth"},
                             {"trail_colored", "every"}});
    picture = driven.call("picture_describe");
    REQUIRE(picture.at("trails").is_object());
    const stf::view::TrailLegend& trails = driven.session.trail_legend();
    REQUIRE(trails.shown);
    CHECK(picture["trails"].at("colored_by") == "distance");
    CHECK(picture["trails"].at("measured_from") == "earth");
    CHECK(picture["trails"].at("colored") == "every");
    CHECK(picture["trails"].at("two_sided") == false);
    CHECK(picture["trails"].at("lowest") == trails.lowest);
    CHECK(picture["trails"].at("highest") == trails.highest);
    CHECK(picture["trails"].at("least") == trails.least);
    CHECK(picture["trails"].at("most") == trails.most);
    CHECK(picture["trails"].at("highest_in_words") == stf::view::describe_trail_value(trails.color, trails.highest));
    CHECK(trails.most > 1.4e11); // every trail: the Sun's too, an astronomical unit from the Earth
    driven.call("view_set", {{"trail_colored", "moon"}});
    picture = driven.call("picture_describe");
    CHECK(picture["trails"].at("colored") == "moon");
    CHECK(picture["trails"].at("most").get<double>() < 4.1e8);
    CHECK(picture["trails"].at("least").get<double>() > 3.5e8);
    CHECK(driven.fails("view_set", {{"trail_color", "colour"}}).kind == Failure::Kind::bad_arguments);
    CHECK(driven.fails("view_set", {{"trail_colored", "pluto"}}).kind == Failure::Kind::refused);
    CHECK(driven.fails("picture_describe", {{"width", 8}}).kind == Failure::Kind::bad_arguments);
}
