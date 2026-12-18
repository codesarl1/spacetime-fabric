// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

module stf.view;

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.scenario;
import stf.sim;
import stf.spacetime;

namespace stf::view {

Session::Session(Scenario scenario, const SimulationOptions& options) {
    load(std::move(scenario), options);
}

void Session::load(Scenario scenario, const SimulationOptions& options) {
    // The pace goes with the scenario: a day a second suits the Moon, and is a blur of three
    // orbits a second for a pair of pulsars. What the user made of the pace is kept: twice as
    // fast as suits the one is twice as fast as suits the other.
    const double suited_before = simulation_ ? suggest_pace(simulation_->scenario()) : pacer_.time_warp();
    original_.reset();
    simulation_ = std::make_unique<Simulation>(std::move(scenario), options);
    const double suited = suggest_pace(simulation_->scenario());
    if (suited != suited_before) {
        pacer_.set_time_warp(pacer_.time_warp() * (suited / suited_before));
    }
    pacer_.synchronise(*simulation_);
    last_update_ = {};
    settings_ = default_settings(simulation_->scenario());
    shown_ = simulation_->state();
    camera_ = frame_bodies(shown_, settings_, simulation_->scenario().framed);
}

void Session::change(Scenario scenario) {
    if (!original_) {
        original_ = simulation_->scenario();
    }
    carry_on_with(std::move(scenario));
}

void Session::revert() {
    if (original_) {
        Scenario original = std::move(*original_);
        original_.reset();
        carry_on_with(std::move(original));
    }
}

void Session::carry_on_with(Scenario scenario) {
    // The same bodies, by their keys: then the view, the step and the pace are the user's to
    // keep. Another set of bodies is seen, stepped and paced as a scenario newly loaded is.
    const Scenario& present = simulation_->scenario();
    const bool same_bodies = std::ranges::equal(scenario.bodies, present.bodies, {}, &BodyInfo::key, &BodyInfo::key);
    const double suited_before = suggest_pace(present);
    const SimulationOptions options{.model = simulation_->model(),
                                    .ppn = simulation_->ppn(),
                                    .effects = simulation_->effects(),
                                    .step = same_bodies ? simulation_->step_size() : scenario.suggested_step,
                                    .step_resolution = simulation_->step_resolution(),
                                    .history_capacity = simulation_->history().capacity(),
                                    .history_stride = simulation_->history_stride()};
    simulation_ = std::make_unique<Simulation>(std::move(scenario), options);
    if (const double suited = suggest_pace(simulation_->scenario()); !same_bodies && suited != suited_before) {
        pacer_.set_time_warp(pacer_.time_warp() * (suited / suited_before));
    }
    pacer_.synchronise(*simulation_);
    last_update_ = {};
    shown_ = simulation_->state();
    if (same_bodies) {
        refocus();
    } else {
        settings_ = default_settings(simulation_->scenario());
        camera_ = frame_bodies(shown_, settings_, simulation_->scenario().framed);
    }
}

void Session::refresh() {
    simulation_->interpolate(pacer_.display_time(), shown_);
    refocus();
}

void Session::refocus() {
    camera_.focus = focus_position(shown_, settings_);
    camera_.ground = view_ground(settings_, shown_); // the camera stands on the sheet
}

Pacer::Result Session::update(double real_seconds) {
    last_update_ = pacer_.update(*simulation_, real_seconds);
    refresh();
    return last_update_;
}

double Session::display_julian_date() const noexcept {
    return simulation_->scenario().epoch_jd_tdb + pacer_.display_time() / constants::day;
}

void Session::restart() {
    simulation_->reset();
    pacer_.synchronise(*simulation_);
    last_update_ = {};
    refresh();
}

void Session::focus_on(int body) {
    const bool exists = body >= 0 && static_cast<std::size_t>(body) < simulation_->body_count();
    settings_.focus_body = exists ? body : barycenter;
    settings_.focus_offset = Vec3::Zero();
    camera_.focus = focus_position(shown_, settings_);
}

void Session::pan(double dx, double dy, double viewport_height) {
    const FabricLegend& sheet = composer_.legend();
    settings_.focus_offset +=
        pan_shift(camera_, dx, dy, viewport_height, sheet.shown ? std::optional<Vec3>(sheet.normal) : std::nullopt);
    camera_.focus = focus_position(shown_, settings_);
}

void Session::recentre() {
    settings_.focus_offset = Vec3::Zero();
    camera_.focus = focus_position(shown_, settings_);
}

void Session::frame_all() {
    settings_.focus_offset = Vec3::Zero();
    const gfx::OrbitCamera framed = frame_bodies(shown_, settings_);
    camera_.focus = framed.focus;
    camera_.distance = framed.distance; // the direction of view is the user's to keep
}

const gfx::SceneFrame& Session::compose(std::uint32_t width, std::uint32_t height) {
    camera_.ground = view_ground(settings_, shown_); // the settings may have changed since the last update
    composer_.compose(*simulation_, shown_, pacer_.display_time(), camera_, settings_, width, height, frame_);
    return frame_;
}

std::optional<std::size_t> Session::body_at(double x, double y, double reach) const {
    std::optional<std::size_t> found;
    double nearest = 0.0;
    for (const BodyMarker& marker : composer_.markers()) {
        if (!marker.in_front) {
            continue;
        }
        const double distance = std::hypot(marker.screen.x - x, marker.screen.y - y);
        if (distance <= marker.radius_pixels + reach && (!found || distance < nearest)) {
            found = marker.body;
            nearest = distance;
        }
    }
    return found;
}

} // namespace stf::view
