// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The commands about the field, the view and the picture as numbers.

module;

#include <Eigen/Core>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

module stf.control;

import :commands;
import :detail;
import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.view;

namespace stf::control::detail {

Json field_at(Host& host, const Json& arguments) {
    const Simulation& simulation = host.session->simulation();
    const Json& given = arguments["points"];
    Vec3Array points;
    for (const Json& point : given) {
        points.push_back(vector_of(point));
    }
    std::vector<double> radii;
    for (const BodyInfo& body : simulation.bodies()) {
        radii.push_back(body.radius);
    }
    const FieldSources sources = {.gm = simulation.gm(),
                                  .position = simulation.state().position.view(),
                                  .velocity = simulation.state().velocity.view(),
                                  .radius = radii};
    const std::size_t count = points.size();
    std::vector<double> potential(count);
    Vec3Array pull(count);
    SymTensorArray tide(count);
    evaluate_potential(sources, std::as_const(points).view(), potential);
    evaluate_gradient(sources, std::as_const(points).view(), pull.view());
    evaluate_tidal(sources, std::as_const(points).view(), tide.view());
    Json list = Json::array();
    for (std::size_t i = 0; i < count; ++i) {
        list.push_back(
            {{"point", numbers(points[i])},
             {"clock_slowing", potential[i] / constants::c2},
             {"pull", numbers(pull[i])},
             {"tide", Json::array({tide.xx[i], tide.xy[i], tide.xz[i], tide.yy[i], tide.yz[i], tide.zz[i]})}});
    }
    return {{"time", simulation.time()}, {"points", std::move(list)}};
}

Json view_get(Host& host, const Json&) {
    return view_of(*host.session);
}

Json view_set(Host& host, const Json& arguments) {
    if (arguments.empty()) {
        refuse("nothing to set was given: see what view_get shows");
    }
    view::Session& session = *host.session;
    const Simulation& simulation = session.simulation();
    // Everything is read before anything is set: what is refused changes nothing.
    view::ViewSettings settings = session.settings();
    gfx::OrbitCamera camera = session.camera();
    bool refocus = false;
    if (const auto focus = arguments.find("focus"); focus != arguments.end()) {
        settings.focus_body = body_or_barycentre(simulation, *focus);
        settings.focus_offset = Vec3::Zero();
        refocus = true;
    }
    settings.body_scale = arguments.value("body_scale", settings.body_scale);
    settings.min_body_pixels = arguments.value("min_body_pixels", settings.min_body_pixels);
    settings.show_trails = arguments.value("show_trails", settings.show_trails);
    if (const auto frame = arguments.find("trail_frame"); frame != arguments.end()) {
        settings.trail_frame = body_or_barycentre(simulation, *frame);
    }
    settings.trail_fade = arguments.value("trail_fade", settings.trail_fade);
    if (const auto color = arguments.find("trail_color"); color != arguments.end()) {
        settings.trail_color = choice_of(trail_colors, *color);
    }
    if (const auto from = arguments.find("trail_measured_from"); from != arguments.end()) {
        settings.trail_measured_from = body_or_barycentre(simulation, *from);
    }
    if (const auto colored = arguments.find("trail_colored"); colored != arguments.end()) {
        settings.trail_colored = body_or_every(simulation, *colored);
    }
    settings.line_width = arguments.value("line_width", settings.line_width);
    if (const auto given = arguments.find("fabric"); given != arguments.end()) {
        view::FabricSettings& fabric = settings.fabric;
        if (const auto form = given->find("form"); form != given->end()) {
            fabric.form = choice_of(forms, *form);
        }
        if (const auto field = given->find("field"); field != given->end()) {
            fabric.frame = choice_of(fields, *field);
        }
        if (const auto plane = given->find("plane"); plane != given->end()) {
            fabric.plane = choice_of(planes, *plane);
        }
        if (const auto bodies = given->find("plane_bodies"); bodies != given->end()) {
            const std::size_t first = body_of(simulation, (*bodies)[0]);
            const std::size_t second = body_of(simulation, (*bodies)[1]);
            if (first == second) {
                refuse("a plane through two bodies needs two: plane_bodies names the same one twice");
            }
            fabric.plane_body_a = static_cast<int>(first);
            fabric.plane_body_b = static_cast<int>(second);
        }
        fabric.flatten = given->value("flatten", fabric.flatten);
        if (const auto transform = given->find("transform"); transform != given->end()) {
            fabric.transform = choice_of(transforms, *transform);
        }
        fabric.dynamic_range = given->value("dynamic_range", fabric.dynamic_range);
        fabric.depth = given->value("depth", fabric.depth);
        fabric.auto_range = given->value("auto_range", fabric.auto_range);
        fabric.detail = given->value("detail", fabric.detail);
        fabric.show_grid = given->value("show_grid", fabric.show_grid);
        fabric.show_flat_grid = given->value("show_flat_grid", fabric.show_flat_grid);
        fabric.opacity = given->value("opacity", fabric.opacity);
        fabric.lattice_extent = given->value("lattice_extent", fabric.lattice_extent);
        fabric.lattice_strength = given->value("lattice_strength", fabric.lattice_strength);
        if (const auto color = given->find("lattice_color"); color != given->end()) {
            fabric.lattice_color = choice_of(lattice_colors, *color);
        }
        fabric.lattice_opacity = given->value("lattice_opacity", fabric.lattice_opacity);
        fabric.shell_extent = given->value("shell_extent", fabric.shell_extent);
        fabric.shell_count = given->value("shell_count", fabric.shell_count);
        fabric.shell_cut = given->value("shell_cut", fabric.shell_cut);
        fabric.shell_opacity = given->value("shell_opacity", fabric.shell_opacity);
    }
    if (const auto given = arguments.find("section"); given != arguments.end()) {
        view::SectionSettings& section = settings.section;
        section.shown = given->value("shown", section.shown);
        if (const auto from = given->find("from"); from != given->end()) {
            section.body_a = static_cast<int>(body_of(simulation, *from));
        }
        if (const auto through = given->find("through"); through != given->end()) {
            section.body_b = static_cast<int>(body_of(simulation, *through));
        }
        if (const auto without = given->find("without"); without != given->end()) {
            if (without->is_boolean() && without->get<bool>()) {
                refuse("section.without is a body, or false for none");
            }
            section.without = without->is_boolean() ? -1 : static_cast<int>(body_of(simulation, *without));
        }
    }
    if (const auto given = arguments.find("camera"); given != arguments.end()) {
        camera.distance = given->value("distance", camera.distance);
        camera.yaw = given->value("yaw", camera.yaw);
        camera.pitch = given->value("pitch", camera.pitch);
        camera.orthographic = given->value("orthographic", camera.orthographic);
    }
    session.settings() = settings;
    session.camera().distance = camera.distance;
    session.camera().yaw = camera.yaw;
    session.camera().pitch = camera.pitch;
    session.camera().orthographic = camera.orthographic;
    if (refocus || arguments.contains("fabric")) {
        session.refocus();
    }
    return view_of(session);
}

Json view_look_from(Host& host, const Json& arguments) {
    host.session->look_from(choice_of(outlooks, arguments["from"]));
    return {{"camera", camera_of(host.session->camera())}};
}

Json view_frame_all(Host& host, const Json&) {
    host.session->frame_all();
    return {{"camera", camera_of(host.session->camera())}};
}

Json picture_describe(Host& host, const Json& arguments) {
    view::Session& session = *host.session;
    const Simulation& simulation = session.simulation();
    const std::uint32_t width = arguments.value("width", host.width);
    const std::uint32_t height = arguments.value("height", host.height);
    const gfx::SceneFrame& frame = session.compose(width, height);
    const auto body = [&](int number) -> Json {
        if (number < 0 || static_cast<std::size_t>(number) >= simulation.body_count()) {
            return nullptr;
        }
        return simulation.bodies()[static_cast<std::size_t>(number)].key;
    };

    Json sheet = nullptr;
    if (const view::FabricLegend& legend = session.legend(); legend.shown) {
        sheet = {{"deepest_slowing", legend.deepest_slowing},
                 {"deepest", legend.deepest},
                 {"at_horizon", legend.at_horizon},
                 {"bottom_out_of_sight", legend.bottom_out_of_sight},
                 // As the legend states it: at the level of the sheet, and (drawn logarithmically)
                 // less in the wells, down to the deepest.
                 {"exaggeration", number_or_null(legend.exaggeration(legend.mapping.floor))},
                 {"exaggeration_deepest", number_or_null(legend.exaggeration(legend.deepest_slowing))},
                 {"grid_spacing", legend.grid_spacing},
                 {"grid_spacing_in_words", view::describe_length(legend.grid_spacing)},
                 {"radius", legend.sheet_radius},
                 {"flat_grid", legend.flat_grid},
                 {"normal", numbers(legend.normal)},
                 {"falling_with", body(legend.local_to)}};
    }
    Json lattice = nullptr;
    if (const view::LatticeLegend& legend = session.lattice_legend(); legend.shown) {
        lattice = {{"exaggeration", legend.exaggeration},
                   {"gamma", legend.gamma},
                   {"spacing", legend.spacing},
                   {"spacing_in_words", view::describe_length(legend.spacing)},
                   {"radius", legend.radius},
                   {"pulled_hardest_by", body(legend.strongest)},
                   {"drawn_pull", legend.drawn_pull},
                   {"real_pull", legend.real_pull},
                   {"left_out", legend.left_out},
                   {"colored_by", word_of(lattice_colors, legend.color)},
                   {"lowest", legend.lowest},
                   {"highest", legend.highest}};
    }
    Json shells = nullptr;
    if (const view::ShellLegend& legend = session.shell_legend(); legend.shown) {
        Json levels = Json::array();
        for (const view::ShellLegend::Shell& shell : legend.shells) {
            levels.push_back({{"clock_slowing", shell.slowing},
                              {"color", Json::array({shell.color[0], shell.color[1], shell.color[2]})}});
        }
        shells = {{"shells", std::move(levels)},
                  {"radius", legend.radius},
                  {"cut", legend.cut},
                  {"normal", numbers(legend.normal)},
                  {"falling_with", body(legend.local_to)}};
    }
    Json trails = nullptr;
    if (const view::TrailLegend& legend = session.trail_legend(); legend.shown) {
        trails = {{"colored_by", word_of(trail_colors, legend.color)},
                  {"measured_from", body_or_barycentre(simulation, legend.measured_from)},
                  {"colored", body_or_every(simulation, legend.colored)},
                  {"two_sided", legend.two_sided},
                  {"lowest", legend.lowest},
                  {"highest", legend.highest},
                  {"least", legend.least},
                  {"most", legend.most},
                  {"lowest_in_words", view::describe_trail_value(legend.color, legend.lowest)},
                  {"highest_in_words", view::describe_trail_value(legend.color, legend.highest)}};
    }
    Json bodies = Json::array();
    for (const view::BodyMarker& marker : session.markers()) {
        Json entry = {{"key", simulation.bodies()[marker.body].key}, {"in_front", marker.in_front}};
        if (marker.in_front) {
            entry["x"] = marker.screen.x;
            entry["y"] = marker.screen.y;
            entry["range"] = marker.screen.range;
            entry["radius_pixels"] = marker.radius_pixels;
            entry["drawn_larger_than_it_is"] = marker.is_marker;
            entry["in_the_picture"] = marker.screen.x >= 0.0 && marker.screen.x <= static_cast<double>(width) &&
                                      marker.screen.y >= 0.0 && marker.screen.y <= static_cast<double>(height);
        }
        bodies.push_back(std::move(entry));
    }
    const view::FabricForm form = session.legend().shown           ? view::FabricForm::sheet
                                  : session.lattice_legend().shown ? view::FabricForm::lattice
                                  : session.shell_legend().shown   ? view::FabricForm::shells
                                                                   : view::FabricForm::none;
    return {{"width", width},
            {"height", height},
            {"time", session.display_time()},
            {"camera", camera_of(session.drawn_camera())},
            {"fabric", word_of(forms, form)},
            {"sheet", std::move(sheet)},
            {"lattice", std::move(lattice)},
            {"shells", std::move(shells)},
            {"trails", std::move(trails)},
            {"bodies", std::move(bodies)},
            {"drawn",
             {{"spheres", frame.spheres.size()},
              {"lines", frame.line_strips.size()},
              {"line_points", frame.line_points.size()}}}};
}

} // namespace stf::control::detail
