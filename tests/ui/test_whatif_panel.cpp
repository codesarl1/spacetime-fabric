// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The What if panel: changing bodies, putting them in and taking them out, keeping
// the scenario.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_internal.h> // looking at the panels Dear ImGui has laid out

#include "workspace_support.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

import stf.core;
import stf.dynamics;
import stf.gfx;
import stf.renderers;
import stf.kernels;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.ui;
import stf.view;

using Catch::Matchers::WithinRel;

using stf::ui::Workspace;
using stf::view::Session;
using namespace stf::testing::panels;

namespace {

// A point on an item of a panel that is in front, found as a user finds it: by moving the
// mouse over the panel until the item lights up. Nothing, if the panel has no such item.
std::optional<ImVec2> find_on(Application& application, Session& session, std::string_view panel_name,
                              const char* label) {
    ImGuiWindow* window = ImGui::FindWindowByName(std::string(panel_name).c_str());
    REQUIRE(window != nullptr);
    const ImGuiID wanted = window->GetID(label);
    ImGuiIO& io = ImGui::GetIO();
    // Down the left of the panel, where every row begins, then further in for what shares a
    // row. First with the panel as it is; then, for what is outside what fits in it, scrolled
    // from its top to its end in steps that overlap.
    const float scrolled = window->Scroll.y;
    std::vector<float> places = {scrolled};
    for (float place = 0.0F; place < window->ScrollMax.y; place += 0.6F * window->InnerRect.GetHeight()) {
        places.push_back(place);
    }
    places.push_back(window->ScrollMax.y);
    for (std::size_t place = 0; place < places.size(); ++place) {
        if (place > 0) {
            if (places[place] == window->Scroll.y) {
                continue;
            }
            ImGui::SetScrollY(window, places[place]);
            application.frames(session, 2);
        }
        for (const float inset : {30.0F, 110.0F, 190.0F, 270.0F}) {
            const float x = window->InnerRect.Min.x + inset;
            for (float y = window->InnerRect.Min.y + 3.0F; y < window->InnerRect.Max.y; y += 5.0F) {
                io.AddMousePosEvent(x, y);
                application.frames(session, 1);
                if (ImGui::GetHoveredID() == wanted) {
                    return ImVec2{x, y};
                }
            }
        }
    }
    ImGui::SetScrollY(window, scrolled);
    application.frames(session, 2);
    return std::nullopt;
}

ImVec2 point_on(Application& application, Session& session, std::string_view panel_name, const char* label) {
    const std::optional<ImVec2> found = find_on(application, session, panel_name, label);
    if (!found) {
        FAIL("the mouse found no '" << label << "' in the panel " << panel_name);
    }
    return found.value_or(ImVec2{});
}

// A click of the left button at a point.
void click_at(Application& application, Session& session, ImVec2 point) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(point.x, point.y);
    application.frames(session, 1);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    application.frames(session, 1);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    application.frames(session, 2);
}

// Types into a text field of a panel, in place of what it holds, as the keyboard would.
void type_into(Application& application, Session& session, std::string_view panel_name, const char* field,
               const char* words) {
    // A click on the field selects what it holds, so that typing takes its place.
    click_at(application, session, point_on(application, session, panel_name, field));
    ImGuiIO& io = ImGui::GetIO();
    io.AddInputCharactersUTF8(words);
    application.frames(session, 2);
    io.AddKeyEvent(ImGuiKey_Enter, true);
    application.frames(session, 1);
    io.AddKeyEvent(ImGuiKey_Enter, false);
    application.frames(session, 2);
}

// Chooses an entry of a chooser of a panel: opens its list and picks from it. The chooser is
// scrolled into sight first: one that is out of sight does not show its list.
void choose(Application& application, Session& session, std::string_view panel_name, const char* chooser,
            const char* entry) {
    (void)point_on(application, session, panel_name, chooser);
    press(panel_name, chooser);
    application.frames(session, 2);
    press("##Combo_00", entry); // Dear ImGui's name for the first list that is open
    application.frames(session, 2);
}

double speed_between(const stf::State& state, std::size_t a, std::size_t b) {
    return (state.velocity[a] - state.velocity[b]).norm();
}

double distance_between(const stf::State& state, std::size_t a, std::size_t b) {
    return (state.position[a] - state.position[b]).norm();
}

// A directory of its own for a test, removed when the test ends.
struct Scratch {
    std::filesystem::path directory;
    explicit Scratch(std::string_view name)
        : directory(std::filesystem::temp_directory_path() /
                    (std::string("stf-test-") + STF_TEST_RENDERER + "-" + std::string(name))) {
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
    }
    ~Scratch() {
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
};

} // namespace

TEST_CASE("the What if panel changes a body, and the simulation shows what comes of it", "[ui][gpu][window][whatif]") {
    Application application;
    const Workspace& workspace = application.workspace;
    Session session = session_of("sun-earth-moon");
    session.pacer().set_paused(true);
    REQUIRE(application.workspace.show_panel("what-if"));
    application.frames(session, 5);
    REQUIRE(in_front("What if"));
    check_laid_out("What if");
    CHECK(panel("What if")->ContentSize.y > 300.0F); // the choosers, three sliders and the forecast

    // It starts with the Moon, counted from the Earth, and nothing changed.
    CHECK(workspace.what_if().body == 2);
    CHECK(workspace.what_if().around == 1);
    CHECK_FALSE(workspace.what_if().changes());
    const stf::State before = session.simulation().state();
    const stf::view::Forecast as_it_is = stf::view::forecast(session.simulation().scenario(), 2, 1);

    // With nothing changed there is nothing to undo, and no button for it.
    CHECK_FALSE(find_on(application, session, "What if", "Undo all changes").has_value());
    REQUIRE(find_on(application, session, "What if", "Stop").has_value()); // as there is for what can be done

    // With nothing to apply, Apply does nothing.
    press("What if", "Apply");
    application.frames(session, 2);
    CHECK_FALSE(session.changed());
    CHECK(session.simulation().scenario().name == "Sun, Earth and Moon");

    // The speeds that mean something are a click away; none is applied before it is asked for.
    press("What if", "Escape");
    application.frames(session, 2);
    CHECK_THAT(workspace.what_if().speed, WithinRel(1.05 * as_it_is.escape_speed / as_it_is.speed, 1e-12));
    press("What if", "Circle");
    application.frames(session, 2);
    CHECK_THAT(workspace.what_if().speed, WithinRel(as_it_is.circular_speed / as_it_is.speed, 1e-12));
    CHECK(workspace.what_if().distance == 1.0);
    CHECK(workspace.what_if().mass == 1.0);
    CHECK_FALSE(session.changed());
    CHECK(session.simulation().state().velocity[2] == before.velocity[2]);
    press("What if", "Reset");
    application.frames(session, 2);
    CHECK_FALSE(workspace.what_if().changes());
    press("What if", "Stop");
    application.frames(session, 2);
    CHECK(workspace.what_if().speed == 0.0);
    check_laid_out("What if"); // with the forecast of a fall in it

    // Applied, the Moon stands still beside the Earth, and the panel starts from no change.
    press("What if", "Apply");
    application.frames(session, 2);
    REQUIRE(session.changed());
    CHECK(session.simulation().scenario().name == "Sun, Earth and Moon, changed");
    CHECK(speed_between(session.simulation().state(), 2, 1) < 1.0e-6);
    CHECK_THAT(distance_between(session.simulation().state(), 2, 1), WithinRel(distance_between(before, 2, 1), 1e-9));
    CHECK_FALSE(workspace.what_if().changes());
    CHECK(workspace.what_if().body == 2);
    CHECK(session.pacer().paused());                                                 // as it was
    CHECK(find_on(application, session, "What if", "Undo all changes").has_value()); // now there is something to undo

    // Let run, it falls onto the Earth within days, and there the simulation stops.
    session.pacer().set_paused(false);
    application.frames(session, 40); // 20 days at a month a second
    REQUIRE(session.simulation().impact().has_value());
    CHECK(session.simulation().impact()->first == 1);
    CHECK(session.simulation().impact()->second == 2);
    CHECK(session.simulation().time() > 4.0 * 86'400.0);
    CHECK(session.simulation().time() < 6.0 * 86'400.0);
    CHECK(session.pacer().paused());
    check_laid_out("What if"); // which says so
    check_laid_out("Viewport");
    CHECK(application.renderer->error_count() == 0);

    // All of it can be undone: the scenario as it was, from its start.
    press("What if", "Undo all changes");
    application.frames(session, 2);
    CHECK_FALSE(session.changed());
    CHECK(session.simulation().scenario().name == "Sun, Earth and Moon");
    CHECK_FALSE(session.simulation().impact().has_value());
    CHECK(session.simulation().time() == 0.0);
    CHECK(session.simulation().state().velocity[2] == before.velocity[2]);
    // And there is nothing left to undo: pressing where the button was does nothing.
    press("What if", "Undo all changes");
    application.frames(session, 2);
    CHECK(session.simulation().scenario().name == "Sun, Earth and Moon");
}

TEST_CASE("the What if panel's sliders and choosers set what they say", "[ui][gpu][window][whatif]") {
    Application application;
    const Workspace& workspace = application.workspace;
    Session session = session_of("sun-earth-moon");
    session.pacer().set_paused(true);
    REQUIRE(application.workspace.show_panel("What if"));
    application.frames(session, 5);
    REQUIRE(in_front("What if"));
    const stf::State before = session.simulation().state();
    const double moon_gm = session.simulation().gm()[2];

    // A click at the left end of a slider sets its least value: of that one alone.
    const ImGuiWindow* window = panel("What if");
    const float left_end = window->InnerRect.Min.x + 9.0F;
    ImVec2 at = point_on(application, session, "What if", "Speed");
    click_at(application, session, {left_end, at.y});
    CHECK(workspace.what_if().speed == 0.0);
    CHECK(workspace.what_if().distance == 1.0);
    CHECK(workspace.what_if().mass == 1.0);

    at = point_on(application, session, "What if", "Distance");
    click_at(application, session, {left_end, at.y});
    CHECK(workspace.what_if().speed == 0.0);
    CHECK_THAT(workspace.what_if().distance, WithinRel(0.02, 1e-6));
    CHECK(workspace.what_if().mass == 1.0);

    at = point_on(application, session, "What if", "Mass");
    click_at(application, session, {left_end, at.y});
    CHECK(workspace.what_if().speed == 0.0);
    CHECK_THAT(workspace.what_if().distance, WithinRel(0.02, 1e-6));
    CHECK_THAT(workspace.what_if().mass, WithinRel(0.001, 1e-6));

    // Reset puts all three back.
    press("What if", "Reset");
    application.frames(session, 2);
    CHECK(workspace.what_if().speed == 1.0);
    CHECK(workspace.what_if().distance == 1.0);
    CHECK(workspace.what_if().mass == 1.0);
    for (const char* slider : {"Distance", "Mass"}) {
        at = point_on(application, session, "What if", slider);
        click_at(application, session, {left_end, at.y});
    }

    // And further right, more: the speed up to three times what it is.
    at = point_on(application, session, "What if", "Speed");
    click_at(application, session, {at.x + 150.0F, at.y});
    CHECK(workspace.what_if().speed > 1.0);
    CHECK(workspace.what_if().speed <= 3.0);
    CHECK_THAT(workspace.what_if().distance, WithinRel(0.02, 1e-6));
    const double speed_factor = workspace.what_if().speed;

    // Applied, all three are made.
    press("What if", "Apply");
    application.frames(session, 2);
    REQUIRE(session.changed());
    CHECK_THAT(session.simulation().gm()[2], WithinRel(0.001 * moon_gm, 1e-6));
    CHECK_THAT(distance_between(session.simulation().state(), 2, 1),
               WithinRel(0.02 * distance_between(before, 2, 1), 1e-6));
    CHECK_THAT(speed_between(session.simulation().state(), 2, 1),
               WithinRel(speed_factor * speed_between(before, 2, 1), 1e-9));
    CHECK_FALSE(workspace.what_if().changes());

    // Another body is counted from the one it goes around, to begin with: the Earth from the Sun.
    press("What if", "Stop");
    application.frames(session, 2);
    choose(application, session, "What if", "Body", "Earth");
    CHECK(workspace.what_if().body == 1);
    CHECK(workspace.what_if().around == 0);
    CHECK_FALSE(workspace.what_if().changes()); // what was being set for the Moon is not carried over
    // It can be counted from any other body, but not from itself.
    choose(application, session, "What if", "relative to", "Earth");
    CHECK(workspace.what_if().around == 0);
    choose(application, session, "What if", "relative to", "Moon");
    CHECK(workspace.what_if().body == 1);
    CHECK(workspace.what_if().around == 2);
    choose(application, session, "What if", "Body", "Sun");
    CHECK(workspace.what_if().body == 0);
    CHECK(workspace.what_if().around == 1); // the Sun, from the body that pulls on it most
    check_laid_out("What if");

    // With another scenario the panel starts afresh, with a moon if there is one.
    session.load(*stf::make_scenario("solar-system"));
    application.frames(session, 3);
    CHECK(session.simulation().bodies()[static_cast<std::size_t>(workspace.what_if().body)].name == "Moon");
    CHECK(session.simulation().bodies()[static_cast<std::size_t>(workspace.what_if().around)].name == "Earth");
    session.load(*stf::make_scenario("earth-moon"));
    application.frames(session, 3);
    CHECK(workspace.what_if().body == 1);
    CHECK(workspace.what_if().around == 0);
    CHECK(application.renderer->error_count() == 0);
}

TEST_CASE("a changed scenario can be chosen again, which starts it as it was", "[ui][gpu][window][whatif]") {
    Application application;
    Session session = session_of("earth-moon");
    session.pacer().set_paused(true);
    application.frames(session, 4);
    REQUIRE(in_front("Simulation"));
    const stf::State before = session.simulation().state();

    // Choosing the scenario that is running does nothing.
    choose(application, session, "Simulation", "##scenario", "Earth and Moon");
    CHECK_FALSE(session.changed());

    REQUIRE(stf::view::apply(session, {.body = 1, .around = 0, .speed = 0.5}));
    application.frames(session, 2);
    REQUIRE(session.changed());
    REQUIRE(session.simulation().scenario().name == "Earth and Moon, changed");
    check_laid_out("Simulation");

    // Changed, it is not the scenario of that name any more, and choosing that one loads it.
    choose(application, session, "Simulation", "##scenario", "Earth and Moon");
    CHECK_FALSE(session.changed());
    CHECK(session.simulation().scenario().name == "Earth and Moon");
    CHECK(session.simulation().state().velocity[1] == before.velocity[1]);
}

TEST_CASE("the What if panel puts bodies in, takes them out and keeps the scenario", "[ui][gpu][window][whatif][own]") {
    const Scratch scratch("kept-by-the-panel");
    const std::filesystem::path directory = scratch.directory / "scenarios"; // not there yet
    Application application;
    Workspace& workspace = application.workspace;
    Session session = session_of("earth-moon");
    session.pacer().set_paused(true);
    REQUIRE(workspace.show_panel("what-if"));
    application.frames(session, 5);
    REQUIRE(in_front("What if"));
    const double to_moon = distance_between(session.simulation().state(), 1, 0);

    // Its three sections are closed to begin with, and open at a click on their headings.
    const float closed = panel("What if")->ContentSize.y;
    press("What if", "Add a body");
    application.frames(session, 3);
    check_laid_out("What if");
    CHECK(panel("What if")->ContentSize.y > closed + 150.0F);

    // What is put in unless something else is chosen: a moon like ours, around the heaviest
    // body, half as far as its nearest neighbour.
    CHECK(workspace.new_body().kind == 0);
    CHECK(workspace.new_body().around == 0);
    CHECK_THAT(workspace.new_body().distance, WithinRel(0.5 * to_moon, 1e-9));
    press("What if", "Add");
    application.frames(session, 3);
    REQUIRE(session.simulation().body_count() == 3);
    CHECK(session.changed());
    CHECK(session.simulation().bodies()[2].name == "Moon like ours");
    CHECK_THAT(distance_between(session.simulation().state(), 2, 0), WithinRel(0.5 * to_moon, 1e-6));
    CHECK(session.pacer().paused()); // as it was
    // The next would go halfway to that one, not onto it; and has a name of its own.
    CHECK_THAT(workspace.new_body().distance, WithinRel(0.25 * to_moon, 1e-6));
    press("What if", "Add");
    application.frames(session, 3);
    REQUIRE(session.simulation().body_count() == 4);
    CHECK(session.simulation().bodies()[3].name == "Moon like ours 2");
    check_laid_out("What if");
    check_laid_out("Viewport");

    // Another kind, around another body, under a name typed for it: a black hole beside the Moon.
    choose(application, session, "What if", "Kind", "Black hole of a star's mass");
    CHECK(workspace.new_body().kind == 8);
    choose(application, session, "What if", "Around", "Moon");
    CHECK(workspace.new_body().around == 1);
    CHECK_THAT(workspace.new_body().distance,
               WithinRel(stf::view::suggest_distance(session.simulation().scenario(), 1), 1e-6));
    type_into(application, session, "What if", "Name", " Cygnus ");
    CHECK(workspace.new_body().name == "Cygnus");
    press("What if", "Add");
    application.frames(session, 3);
    REQUIRE(session.simulation().body_count() == 5);
    CHECK(session.simulation().bodies()[4].kind == stf::BodyKind::black_hole);
    CHECK(session.simulation().bodies()[4].name == "Cygnus");
    CHECK(workspace.new_body().name.empty()); // the next one is not called that
    check_laid_out("What if");
    check_laid_out("Viewport"); // with a black hole in the picture
    check_laid_out("Bodies");

    // Taken out again: the last body, unless another is chosen.
    press("What if", "Remove a body");
    application.frames(session, 3);
    press("What if", "Remove");
    application.frames(session, 3);
    REQUIRE(session.simulation().body_count() == 4);
    CHECK(session.simulation().bodies()[3].name == "Moon like ours 2");
    choose(application, session, "What if", "Which", "Moon");
    press("What if", "Remove");
    application.frames(session, 3);
    REQUIRE(session.simulation().body_count() == 3);
    CHECK(session.simulation().bodies()[0].name == "Earth");
    CHECK(session.simulation().bodies()[1].name == "Moon like ours");
    CHECK(session.simulation().bodies()[2].name == "Moon like ours 2");

    // Without a place to keep scenarios in there is no button to keep this one with.
    press("What if", "Keep this scenario");
    application.frames(session, 3);
    check_laid_out("What if");
    CHECK_FALSE(find_on(application, session, "What if", "Keep").has_value());

    // With one: kept under the scenario's own name, unless another is typed.
    workspace.set_scenario_directory(directory);
    application.frames(session, 3);
    press("What if", "Keep");
    application.frames(session, 3);
    const std::filesystem::path file = directory / "earth-and-moon-changed.stf";
    REQUIRE(std::filesystem::exists(file));
    const auto kept = stf::read_scenario_file(file);
    REQUIRE(kept.has_value());
    CHECK(kept->key == "earth-and-moon-changed");
    CHECK(kept->name == "Earth and Moon, changed");
    REQUIRE(kept->state.size() == 3);
    CHECK(kept->bodies[2].name == "Moon like ours 2");
    CHECK(kept->state.position[2] == session.simulation().state().position[2]);
    check_laid_out("What if"); // which says where it went

    // What is kept is not written over unasked: the button then offers to replace it.
    REQUIRE(stf::view::remove(session, 2));
    application.frames(session, 3);
    press("What if", "Keep");
    application.frames(session, 3);
    CHECK(stf::read_scenario_file(file)->state.size() == 3);
    press("What if", "Keep"); // where that button was
    application.frames(session, 3);
    CHECK(stf::read_scenario_file(file)->state.size() == 3);
    press("What if", "Replace");
    application.frames(session, 3);
    CHECK(stf::read_scenario_file(file)->state.size() == 2);
    check_laid_out("What if");

    // Under another name, once one is typed.
    type_into(application, session, "What if", "Called", "Two moons");
    press("What if", "Keep");
    application.frames(session, 3);
    const std::filesystem::path second = directory / "two-moons.stf";
    REQUIRE(std::filesystem::exists(second));
    CHECK(stf::read_scenario_file(second)->name == "Two moons");
    CHECK(stf::read_scenario_file(second)->state.size() == 2);
    CHECK(stf::read_scenario_file(file)->state.size() == 2); // the other is as it was
    // Kept again it would be replaced, which is offered; with another name typed instead, the
    // offer is gone and that one is simply kept.
    press("What if", "Keep");
    application.frames(session, 3);
    type_into(application, session, "What if", "Called", "Three moons");
    press("What if", "Keep");
    application.frames(session, 3);
    REQUIRE(std::filesystem::exists(directory / "three-moons.stf"));
    CHECK(stf::read_scenario_file(directory / "three-moons.stf")->name == "Three moons");

    // It is in the list of scenarios, under the built-in ones, and choosing it loads it. A
    // file there that cannot be read is listed and cannot be chosen.
    const std::filesystem::path broken = directory / "broken.stf";
    std::ofstream(broken) << "name = Broken\n[body]\ngm = heavy\n";
    REQUIRE(workspace.show_panel("Simulation"));
    application.frames(session, 4);
    REQUIRE(in_front("Simulation"));
    const auto pick = [&](const std::filesystem::path& of_file, const char* name) {
        press("Simulation", "##scenario");
        application.frames(session, 2);
        const ImGuiWindow* list = ImGui::FindWindowByName("##Combo_00");
        REQUIRE(list != nullptr);
        // Entries of the user's are told apart by their files.
        ImGui::ActivateItemByID(
            ImGui::GetIDWithSeed(name, nullptr, ImGui::GetIDWithSeed(of_file.string().c_str(), nullptr, list->ID)));
        application.frames(session, 3);
    };
    pick(broken, "broken");
    CHECK(session.changed());
    CHECK(session.simulation().scenario().name == "Earth and Moon, changed");
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); // closes the list, which is still open
    application.frames(session, 1);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
    application.frames(session, 2);
    pick(file, "Earth and Moon, changed");
    CHECK_FALSE(session.changed());
    CHECK(session.simulation().scenario().key == "earth-and-moon-changed");
    CHECK(session.simulation().scenario().name == "Earth and Moon, changed");
    CHECK(session.simulation().body_count() == 2);
    CHECK(session.simulation().bodies()[1].name == "Moon like ours");
    check_laid_out("Simulation");
    check_laid_out("Physics");
    // A file that arrives while the program runs is in the list the next time it is opened.
    const std::filesystem::path arrived = directory / "arrived.stf";
    REQUIRE(stf::write_scenario_file(*stf::make_scenario("sun-earth-moon"), arrived).has_value());
    pick(arrived, "Sun, Earth and Moon");
    CHECK(session.simulation().body_count() == 3);
    CHECK(session.simulation().scenario().key == "arrived"); // its file's, not the built-in one's
    // Where the heaviest body is not the first, a new one is still offered a place around it.
    session.load(
        *stf::parse_scenario("name = Light first\n"
                             "[body]\nname = Light\ngm = 1e10\nradius = 1e3\nposition = 1e8 0 0\nvelocity = 0 2000 0\n"
                             "[body]\nname = Heavy\ngm = 4e14\nradius = 6e6\nposition = 0 0 0\nvelocity = 0 0 0\n"));
    REQUIRE(workspace.show_panel("what-if"));
    application.frames(session, 4);
    CHECK(workspace.new_body().around == 1);
    CHECK_THAT(workspace.new_body().distance, WithinRel(0.5e8, 1e-9));
    session.load(*stf::read_scenario_file(file));
    application.frames(session, 3);

    // Down to one body, the panel has nothing to change and nothing to take out, and says so.
    REQUIRE(workspace.show_panel("what-if"));
    REQUIRE(stf::view::remove(session, 1));
    application.frames(session, 4);
    REQUIRE(session.simulation().body_count() == 1);
    check_laid_out("What if");
    check_laid_out("Viewport");
    press("What if", "Remove"); // where that button was
    press("What if", "Apply");
    application.frames(session, 3);
    CHECK(session.simulation().body_count() == 1);
    // Another body can still be put in; and with one body, too, all of it can be undone.
    press("What if", "Add");
    application.frames(session, 3);
    CHECK(session.simulation().body_count() == 2);
    REQUIRE(stf::view::remove(session, 1));
    application.frames(session, 3);
    REQUIRE(session.simulation().body_count() == 1);
    REQUIRE(session.changed());
    press("What if", "Undo all changes");
    application.frames(session, 3);
    CHECK_FALSE(session.changed());
    CHECK(session.simulation().body_count() == 2);
    CHECK(session.simulation().bodies()[1].name == "Moon like ours");
    CHECK(session.simulation().scenario().key == "earth-and-moon-changed");
    CHECK(application.renderer->error_count() == 0);
}
