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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

module stf.view;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;

namespace stf::view {

namespace {

bool is_body(int index, std::size_t count) {
    return index >= 0 && static_cast<std::size_t>(index) < count;
}

gfx::Color color_of(const BodyInfo& body) {
    return {body.color[0], body.color[1], body.color[2], 1.0F};
}

// The colour of the ball itself. A black hole is black; its own colour is for its trail,
// its marker and its name.
gfx::Color surface_of(const BodyInfo& body) {
    return body.kind == BodyKind::black_hole ? gfx::Color{0.0F, 0.0F, 0.0F, 1.0F} : color_of(body);
}

// Stars, and what is left of them that still glows, are seen by their own light.
bool shines(const BodyInfo& body) {
    return body.kind == BodyKind::star || body.kind == BodyKind::white_dwarf || body.kind == BodyKind::neutron_star;
}

// Number of leading history samples that are not later than `display_time` in the direction
// the simulation is running. The simulation may be up to a step ahead of what is displayed.
std::size_t samples_up_to(const History& history, double display_time) {
    std::size_t count = history.size();
    if (count < 2) {
        return count;
    }
    const double direction = history.time(count - 1) - history.time(count - 2);
    while (count > 1 && (history.time(count - 1) - display_time) * direction > 0.0) {
        --count;
    }
    return count;
}

} // namespace

Vec3 focus_position(const State& shown, const ViewSettings& settings) {
    const Vec3 followed = is_body(settings.focus_body, shown.size())
                              ? shown.position[static_cast<std::size_t>(settings.focus_body)]
                              : Vec3(Vec3::Zero());
    return followed + settings.focus_offset;
}

void look_from(gfx::OrbitCamera& camera, Outlook outlook) {
    constexpr double quarter_turn = 1.5707963267948966;
    switch (outlook) {
    case Outlook::oblique:
        camera.orthographic = false;
        camera.pitch = 0.5236; // 30 degrees
        break;
    case Outlook::above:
        camera.orthographic = true;
        camera.pitch = quarter_turn;
        break;
    case Outlook::side:
        camera.orthographic = true;
        camera.pitch = 0.0;
        break;
    case Outlook::isometric:
        camera.orthographic = true;
        // Along a diagonal of a cube whose edges lie along the axes: 45 degrees from two of
        // them, and atan(1 / sqrt 2) = 35.26 degrees above their plane.
        camera.pitch = 0.6154797086703873;
        camera.yaw = (std::floor(camera.yaw / quarter_turn) + 0.5) * quarter_turn;
        break;
    }
}

Vec3 pan_shift(const gfx::OrbitCamera& camera, double dx, double dy, double viewport_height,
               const std::optional<Vec3>& plane_normal) {
    // The scene follows the mouse, so the focus goes the other way: left for a drag to the
    // right, up for a drag downwards.
    const double per_pixel = camera.metres_per_pixel(camera.distance, std::max(viewport_height, 1.0));
    const double right = -dx * per_pixel;
    const double up = dy * per_pixel;
    const Vec3 to_right = camera.right();
    const Vec3 upwards = camera.up();
    if (!plane_normal) {
        return right * to_right + up * upwards;
    }
    // Two unit vectors in the plane. `level` is also across the view, and is seen at its full
    // length; `steep` is at right angles to it and is seen shortened, by the sine of the angle
    // at which the view meets the plane. Seen from the plane's own level it has no length left.
    const Vec3& normal = *plane_normal;
    Vec3 level = normal.cross(camera.forward());
    if (level.norm() < 1.0e-9) {
        level = to_right; // looking straight at the plane: any two directions in it will do
    }
    level.normalize();
    const Vec3 steep = normal.cross(level);
    const double level_right = level.dot(to_right);
    const double level_up = level.dot(upwards);
    double steep_right = steep.dot(to_right);
    double steep_up = steep.dot(upwards);
    const double shortened = std::hypot(steep_right, steep_up);
    if (shortened > 1.0e-9) {
        steep_right /= shortened;
        steep_up /= shortened;
    } else {
        steep_right = -level_up; // edge-on: as it is seen from just above the plane
        steep_up = level_right;
    }
    // The mouse's move along each as seen, and what in the plane is that long in the picture.
    constexpr double least = 0.2;
    const double along_level = right * level_right + up * level_up;
    const double along_steep = (right * steep_right + up * steep_up) / std::max(shortened, least);
    return along_level * level + along_steep * steep;
}

gfx::OrbitCamera frame_bodies(const State& state, const ViewSettings& settings, std::size_t framed) {
    gfx::OrbitCamera camera;
    camera.focus = focus_position(state, settings);
    camera.yaw = -0.9;
    look_from(camera, Outlook::oblique);

    const std::size_t count = framed > 0 ? std::min(framed, state.size()) : state.size();
    double reach = 0.0;
    for (std::size_t i = 0; i < count; ++i) {
        reach = std::max(reach, (state.position[i] - camera.focus).norm());
    }
    if (reach <= 0.0) {
        reach = 1.0e7; // a single body: a view some thousands of kilometres across
    }
    // Far enough for a sphere of that radius around the focus to fit the height of the
    // picture, with a margin; orbits are then in view all the way round. No farther than the
    // camera goes, which the GPU's single-precision numbers allow (a body farther out than
    // that is then out of the picture).
    camera.distance = std::clamp(1.25 * reach / std::sin(0.5 * camera.vertical_fov), gfx::OrbitCamera::min_distance,
                                 gfx::OrbitCamera::max_distance);
    return camera;
}

int find_body_index(const Scenario& scenario, std::string_view key) {
    for (std::size_t i = 0; i < scenario.bodies.size(); ++i) {
        if (scenario.bodies[i].key == key) {
            return static_cast<int>(i);
        }
    }
    return barycenter;
}

ViewSettings default_settings(const Scenario& scenario) {
    ViewSettings settings;
    settings.focus_body = barycenter;
    double heaviest = 0.0;
    // The heaviest of the bodies the first view takes in.
    const std::size_t framed = scenario.framed > 0 ? std::min(scenario.framed, scenario.gm.size()) : scenario.gm.size();
    for (std::size_t i = 0; i < framed; ++i) {
        if (scenario.gm[i] > heaviest) {
            heaviest = scenario.gm[i];
            settings.focus_body = static_cast<int>(i);
        }
    }
    // A spacecraft passing a body: its path is clearest as that body sees it, the bend of the
    // pass not drawn out along the body's own way around the Sun.
    for (std::size_t i = 0; i < framed && scenario.framed > 0; ++i) {
        if (scenario.bodies.size() == scenario.gm.size() && scenario.bodies[i].kind == BodyKind::spacecraft) {
            settings.trail_frame = settings.focus_body;
        }
    }
    const OrbitChoice orbit = default_orbit(scenario.gm, scenario.state);
    settings.orbit_body = orbit.body;
    settings.orbit_around = orbit.around;
    // The cut through the sheet: from the heaviest body through the next heaviest.
    settings.section.body_a = settings.focus_body;
    double next = 0.0;
    for (std::size_t i = 0; i < scenario.gm.size(); ++i) {
        if (static_cast<int>(i) != settings.focus_body && scenario.gm[i] > next) {
            next = scenario.gm[i];
            settings.section.body_b = static_cast<int>(i);
        }
    }
    return settings;
}

Vec3 SceneComposer::drawn_position(const Vec3& position) const {
    return sheet_ ? gfx::embed_in_sheet(sheet_->description(), position) : position;
}

void SceneComposer::compose(const Simulation& simulation, const State& shown, double display_time,
                            const gfx::OrbitCamera& camera, const ViewSettings& settings, std::uint32_t width,
                            std::uint32_t height, gfx::SceneFrame& frame) {
    const std::span<const BodyInfo> bodies = simulation.bodies();
    const std::size_t count = std::min(bodies.size(), shown.size());

    // The sheet comes first: it decides where everything else is drawn.
    sheet_.reset();
    section_.reset();
    legend_ = {};
    camera_ = camera;
    if (settings.fabric.form == FabricForm::sheet && count > 0) {
        if (settings.fabric.auto_range) {
            held_range_.reset();
        }
        sheet_ = plan_sheet(settings, bodies, simulation.scenario().gm, shown, camera, height, held_range_);
        if (!held_range_) {
            held_range_ = sheet_->fitted; // what a held scale holds on to
        }
        legend_ = sheet_->legend;
        camera_.focus = drawn_position(camera.focus);
    } else {
        held_range_.reset();
    }

    gfx::SceneBuilder builder(frame, camera_, width, height);
    frame.line_width = settings.line_width;
    if (sheet_) {
        builder.set_sheet(sheet_->description());
    }

    // The lattice shows the curvature of space, which Newton's gravity does not have.
    lattice_legend_ = {};
    if (settings.fabric.form == FabricForm::lattice && count > 0) {
        const double gamma = simulation.model() == GravityModel::newtonian ? 0.0 : simulation.ppn().gamma;
        const LatticePlan lattice =
            plan_lattice(settings, bodies, simulation.scenario().gm, shown, camera_, height, gamma);
        builder.set_lattice(lattice.description());
        lattice_legend_ = lattice.legend;
    }

    // The shells: what the sheet graphs over one plane, in all of space.
    shell_legend_ = {};
    if (settings.fabric.form == FabricForm::shells && count > 0) {
        ShellInputs inputs{.fabric = settings.fabric,
                           .focus_body = settings.focus_body,
                           .body_scale = settings.body_scale,
                           .min_body_pixels = settings.min_body_pixels,
                           .focus = camera_.focus,
                           .metres_per_pixel =
                               camera_.metres_per_pixel(camera_.distance, std::max<std::uint32_t>(height, 1)),
                           .distance = camera_.distance,
                           .gm = {simulation.scenario().gm.begin(), simulation.scenario().gm.end()},
                           .radii = {},
                           .x = {},
                           .y = {},
                           .z = {}};
        for (std::size_t i = 0; i < count; ++i) {
            inputs.radii.push_back(bodies[i].radius);
            inputs.x.push_back(shown.position[i].x());
            inputs.y.push_back(shown.position[i].y());
            inputs.z.push_back(shown.position[i].z());
        }
        if (!shells_ || !(inputs == shell_inputs_)) {
            shells_.emplace(plan_shells(settings, bodies, simulation.scenario().gm, shown, camera_, height));
            shell_inputs_ = std::move(inputs);
            ++shells_worked_out_;
        }
        builder.set_shells(shells_->description());
        shell_legend_ = shells_->legend;
    } else {
        shells_.reset();
    }

    // Stars glow themselves, and the heaviest of them lights the bodies that do not. Without
    // a star, bodies are lit from the camera.
    std::optional<std::size_t> star;
    for (std::size_t i = 0; i < count; ++i) {
        if (shines(bodies[i]) && (!star || bodies[i].gm > bodies[*star].gm)) {
            star = i;
        }
    }
    if (star) {
        builder.set_light(drawn_position(shown.position[*star]));
    }

    markers_.assign(count, BodyMarker{});
    for (std::size_t i = 0; i < count; ++i) {
        const Vec3 position = drawn_position(shown.position[i]);
        const double true_radius = bodies[i].radius * settings.body_scale;
        const double drawn_radius = builder.add_sphere(position, true_radius, surface_of(bodies[i]), shines(bodies[i]),
                                                       settings.min_body_pixels);

        // In a true slice a body off the plane floats above the sheet or hangs below it. A
        // faint line joins it to the place of the sheet it is over, to show where that is.
        if (sheet_) {
            const gfx::SheetDescription& plane = sheet_->layout;
            const Vec3 at = shown.position[i];
            const Vec3 under = drawn_position(at - (at - plane.origin).dot(plane.normal) * plane.normal);
            if ((position - under).norm() > 2.0 * drawn_radius) {
                stem_.resize(2);
                stem_.set(0, under);
                stem_.set(1, position);
                builder.add_polyline(stem_.view(), 2, Vec3::Zero(), color_of(bodies[i]).with_alpha(0.55F));
            }
        }

        BodyMarker& marker = markers_[i];
        marker.body = i;
        marker.is_marker = drawn_radius > true_radius;
        if (const auto screen = gfx::project_to_screen(camera_, position, frame.width, frame.height)) {
            marker.in_front = true;
            marker.screen = *screen;
            marker.radius_pixels = drawn_radius / camera_.metres_per_pixel(screen->range, frame.height);
        }
    }

    // The cut through the sheet: a white line on it, as far as the sheet reaches.
    if (sheet_ && settings.section.shown) {
        section_ = cut_sheet(*sheet_, shown, settings.section);
        const gfx::SheetDescription& sheet = sheet_->layout;
        cut_line_.resize(section_->along.size());
        std::size_t points = 0;
        for (const double along : section_->along) {
            const Vec3 point = section_->point(along);
            if ((point - sheet.origin).norm() < 0.97 * sheet.radius) {
                cut_line_.set(points++, point);
            }
        }
        if (points >= 2) {
            builder.add_polyline(cut_line_.view(), points, Vec3::Zero(), gfx::Color{1.0F, 1.0F, 1.0F, 0.85F}, 1.0F,
                                 true);
        }
    }

    trail_legend_ = {};
    if (!settings.show_trails) {
        return;
    }
    const History& history = simulation.history();
    const std::size_t samples = samples_up_to(history, display_time);
    if (samples == 0 || history.body_count() != count) {
        return;
    }
    const bool relative = is_body(settings.trail_frame, count);
    const auto reference = static_cast<std::size_t>(relative ? settings.trail_frame : 0);
    // A trail relative to a body is drawn around where that body is now.
    const Vec3 offset = relative ? shown.position[reference] : Vec3(Vec3::Zero());
    color_trails(simulation, shown, samples, settings);

    trail_.resize(history.size() + 1);
    for (std::size_t i = 0; i < count; ++i) {
        if (relative && i == reference) {
            continue; // a body does not move relative to itself
        }
        history.copy_trail(i, trail_.view(), relative ? std::optional<std::size_t>(reference) : std::nullopt);
        // The recorded samples, then the body's present position so that the trail ends at it.
        trail_.set(samples, shown.position[i] - offset);
        // The points are the true ones; on the sheet, the renderer moves each onto it.
        if (const std::vector<double>& values = trail_values_[i]; trail_legend_.shown && !values.empty()) {
            const double low = trail_legend_.lowest;
            const double span = trail_legend_.highest - low;
            trail_colors_.resize(values.size());
            for (std::size_t k = 0; k < values.size(); ++k) {
                trail_colors_[k] =
                    trail_scale_color(span > 0.0 ? (values[k] - low) / span : 0.5, trail_legend_.two_sided);
            }
            builder.add_polyline(trail_.view(), samples + 1, offset, trail_colors_, settings.trail_fade,
                                 sheet_.has_value());
        } else {
            builder.add_polyline(trail_.view(), samples + 1, offset, color_of(bodies[i]), settings.trail_fade,
                                 sheet_.has_value());
        }
    }
}

void SceneComposer::color_trails(const Simulation& simulation, const State& shown, std::size_t samples,
                                 const ViewSettings& settings) {
    const std::size_t count = std::min(simulation.body_count(), shown.size());
    trail_values_.resize(count);
    for (std::vector<double>& values : trail_values_) {
        values.clear();
    }
    if (settings.trail_color == TrailColor::body) {
        return;
    }
    const TrailQuantity& quantity = trail_quantity(settings.trail_color);
    const int from = quantity.from_a_body && is_body(settings.trail_measured_from, count) ? settings.trail_measured_from
                                                                                          : barycenter;
    const auto colored = [&](std::size_t i) {
        const bool chosen = settings.trail_colored == every_body || settings.trail_colored == static_cast<int>(i);
        return chosen && from != static_cast<int>(i); // nothing to measure from itself
    };
    // The value at each recorded sample, then at the present position where the trail ends.
    const History& history = simulation.history();
    const std::span<const double> gm = simulation.gm();
    sample_position_.resize(count);
    sample_velocity_.resize(count);
    for (std::size_t k = 0; k <= samples; ++k) {
        for (std::size_t j = 0; j < count; ++j) {
            sample_position_[j] = k < samples ? history.position(k, j) : Vec3(shown.position[j]);
            sample_velocity_[j] = k < samples ? history.velocity(k, j) : Vec3(shown.velocity[j]);
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (colored(i)) {
                trail_values_[i].push_back(
                    trail_value(settings.trail_color, gm, sample_position_, sample_velocity_, i, from));
            }
        }
    }
    // The scale goes from the least to the largest value along the coloured trails; a two-sided
    // one as far either side of zero.
    double least = std::numeric_limits<double>::infinity();
    double most = -least;
    for (const std::vector<double>& values : trail_values_) {
        for (const double value : values) {
            if (std::isfinite(value)) {
                least = std::min(least, value);
                most = std::max(most, value);
            }
        }
    }
    if (!(least <= most)) {
        return;
    }
    TrailLegend& legend = trail_legend_;
    legend.shown = true;
    legend.color = settings.trail_color;
    legend.measured_from = from;
    legend.colored = settings.trail_colored;
    legend.two_sided = quantity.two_sided;
    legend.least = least;
    legend.most = most;
    if (quantity.two_sided) {
        const double size = std::max(std::abs(least), std::abs(most));
        legend.lowest = -size;
        legend.highest = size;
    } else {
        legend.lowest = least;
        legend.highest = most;
    }
}

} // namespace stf::view
