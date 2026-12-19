// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The table of commands: each command's name, what it does, what it takes (a JSON Schema)
// and its function; and what a host is offered of them.

module;

#include <Eigen/Core>
#include <nlohmann/json.hpp>

#include <array>
#include <exception>
#include <expected>
#include <format>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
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

namespace stf::control {

namespace detail {

namespace {

constexpr std::string_view nothing = R"({"type":"object","properties":{},"additionalProperties":false})";

// What a body is named by, in a schema.
#define STF_BODY                                                                                                       \
    R"({"type":["integer","string"],"description":"A body: its number in the list of bodies (from 0) or its key, such as \"earth\""})"
#define STF_BODY_OR_BARYCENTRE                                                                                         \
    R"({"type":["integer","string"],"description":"A body (its number from 0, or its key), or \"barycentre\" for the centre of mass of the system"})"
#define STF_VECTOR(what)                                                                                               \
    R"({"type":"array","items":{"type":"number"},"minItems":3,"maxItems":3,"description":")" what R"("})"

// What a command does to the world, for those who list it.
enum Does : unsigned {
    reads = 0,   // nothing: it only tells
    changes = 1, // changes the system or the view
    writes = 2,  // what it changes outlasts the program: a file is written, or the program ends
    display = 4, // only a program with a display can do it
    guided = 8,  // only a program that has the guide can do it
};

struct Entry {
    CommandInfo info;
    Json (*run)(Host&, const Json&);
};

Entry entry(std::string_view name, std::string_view title, std::string_view description, std::string_view arguments,
            unsigned does, Json (*run)(Host&, const Json&)) {
    return {CommandInfo{.name = name,
                        .title = title,
                        .description = description,
                        .arguments = arguments,
                        .changes = (does & changes) != 0,
                        .writes_files = (does & writes) != 0,
                        .needs_display = (does & display) != 0,
                        .needs_guide = (does & guided) != 0},
            run};
}

std::vector<Command> make_table() {
    // One argument of entry() to a line, in the same order for every command.
    // clang-format off
    const std::array entries = {
        // --- scenarios ---
        entry("scenarios_list",
              "List the scenarios",
              "The scenarios that are built in (solar system, stars, pulsars, black holes), by key, name and group, "
              "and those of the user's own that are kept as files.",
              nothing,
              reads, scenarios_list),
        entry("scenario_load",
              "Load a scenario",
              "Starts over with another scenario: one that is built in or kept (key), a scenario file (file), or "
              "a scenario given as text in the format of those files (text; scenario_text shows the format). Give "
              "exactly one of the three. The view becomes the default view of that scenario.",
              R"({"type":"object","properties":{
                   "key":{"type":"string","description":"The key of a built-in scenario, such as \"sun-earth-moon\", or the name one was kept under"},
                   "file":{"type":"string","description":"The path of a scenario file"},
                   "text":{"type":"string","description":"A scenario as text, in the format of scenario files"}},
                   "additionalProperties":false})",
              changes, scenario_load),
        entry("scenario_text",
              "The system as a scenario file",
              "The system as it is at this moment (bodies, masses, positions, velocities), as the text of a "
              "scenario file: to read, to change and to give back to scenario_load.",
              nothing,
              reads, scenario_text),
        entry("scenario_save",
              "Save the system to a file",
              "Writes the system as it is at this moment to a scenario file (its name has to end in .stf). A file "
              "that is there already is left alone unless replace is true.",
              R"({"type":"object","properties":{
                   "file":{"type":"string","description":"The path of the file to write, ending in .stf; directories on the way are made"},
                   "replace":{"type":"boolean","description":"Write over a file of that name; false unless given"}},
                   "required":["file"],"additionalProperties":false})",
              changes | writes, scenario_save),
        entry("scenario_keep",
              "Keep the system as a scenario of one's own",
              "Keeps the system as it is at this moment under a name, where the program keeps the user's own "
              "scenarios: scenarios_list shows it from then on and scenario_load loads it by that name.",
              R"({"type":"object","properties":{
                   "name":{"type":"string","description":"What to call it"},
                   "replace":{"type":"boolean","description":"Put it in the place of one already kept under that name; false unless given"}},
                   "required":["name"],"additionalProperties":false})",
              changes | writes, scenario_keep),
        entry("scenario_restart",
              "Start the scenario again",
              "Returns the simulation to its initial state (after changes to the system: to the state it had "
              "when the last change was made). The view is kept.",
              nothing,
              changes, scenario_restart),
        entry("scenario_revert",
              "Undo the changes to the system",
              "Goes back to the scenario as it was loaded, from its start: undoes body_set, body_change, body_add "
              "and body_remove.",
              nothing,
              changes, scenario_revert),
        // --- the simulation ---
        entry("state",
              "Where everything is",
              "The simulation now: time [s] and Julian date (TDB), the law of gravity, the effects beyond point "
              "masses that this build has (effects: whether each is on; effects_acting: those that act on these "
              "bodies), the step, and for each body its mass (gm [m^3/s^2]), radius [m], position [m], velocity [m/s] and how slow its clock runs; "
              "how well energy and momentum have been kept; and whether two bodies have met.",
              nothing,
              reads, state),
        entry("simulation_set",
              "Set how the simulation runs",
              "The law of gravity, its parameters, the effects beyond point masses, the step of the "
              "integration, and the pace at which the program lets time pass by itself. Give what is to change.",
              R"({"type":"object","properties":{
                   "law":{"type":"string","enum":["relativity","newton"],"description":"General relativity at first post-Newtonian order, or Newton's law"},
                   "beta":{"type":"number","minimum":0,"maximum":2,"description":"The PPN parameter beta: 1 in general relativity"},
                   "gamma":{"type":"number","minimum":0,"maximum":2,"description":"The PPN parameter gamma: 1 in general relativity"},
                   "effects":{"type":"object","properties":{
                     "figures":{"type":"boolean","description":"The shapes of the bodies: the flattening of the Earth and the Sun and the finer unevenness of the Earth's field"}},
                     "additionalProperties":false,
                     "description":"Effects beyond point masses to switch on (true) or off (false); those not named are left as they are. state shows those this build has"},
                   "step":{"type":"number","exclusiveMinimum":0,"description":"The length of a step [s]"},
                   "paused":{"type":"boolean","description":"Whether time stands still in the program; simulation_step moves it all the same"},
                   "pace":{"type":"number","minimum":-1e9,"maximum":1e9,"description":"Simulated seconds for each real second while not paused; less than zero runs backwards"}},
                   "additionalProperties":false})",
              changes, simulation_set),
        entry("simulation_step",
              "Move the simulation on",
              "Takes steps now, however the program is paced: a number of them (steps; 1 unless given), or as "
              "many as it takes to pass a stretch of simulated time (seconds). Stops where two bodies meet. "
              "At most a million steps a call.",
              R"({"type":"object","properties":{
                   "steps":{"type":"integer","minimum":1,"maximum":1000000,"description":"How many steps to take"},
                   "seconds":{"type":"number","exclusiveMinimum":0,"description":"How much simulated time to pass [s]; the last step may go a little further"},
                   "backwards":{"type":"boolean","description":"Step back in time; false unless given"}},
                   "additionalProperties":false})",
              changes, simulation_step),
        entry("history",
              "Quantities of bodies over the recorded past",
              "For each series asked for: a quantity of a body, measured from another (or the barycentre), at "
              "each recorded instant, with the instants (time since the scenario's epoch [s]). What the Graph "
              "panel plots; any two of them can be plotted against each other. Energies are per kilogram of the "
              "body, clock_slowing is a fraction; a value that cannot be had (a body measured from itself) is "
              "null.",
              R"({"type":"object","properties":{
                   "series":{"type":"array","minItems":1,"maxItems":32,"items":{"type":"object","properties":{
                       "quantity":{"type":"string","enum":["distance","speed","radial_speed","acceleration","kinetic_energy","potential_energy","orbital_energy","eccentricity","clock_slowing"]},
                       "body":)" STF_BODY R"(,
                       "from":)" STF_BODY_OR_BARYCENTRE R"(},
                       "required":["quantity","body"],"additionalProperties":false}},
                   "every":{"type":"integer","minimum":1,"maximum":1000000,"description":"Only every so many recorded instants, and the newest; 1 unless given"}},
                   "required":["series"],"additionalProperties":false})",
              reads, history),
        // --- bodies ---
        entry("body_set",
              "Set a body's position, velocity or mass",
              "Puts a body somewhere else, gives it another velocity or another mass, at this moment, and goes on "
              "from there. Position and velocity are in the coordinates of the simulation, or counted from "
              "another body (relative_to).",
              R"({"type":"object","properties":{
                   "body":)" STF_BODY R"(,
                   "position":)" STF_VECTOR("Where it is to be [m]: x, y, z") R"(,
                   "velocity":)" STF_VECTOR("How it is to move [m/s]: x, y, z") R"(,
                   "relative_to":)" STF_BODY R"(,
                   "gm":{"type":"number","minimum":0,"description":"Its mass as GM [m^3/s^2]; 0 makes it a test particle"}},
                   "required":["body"],"additionalProperties":false})",
              changes, body_set),
        entry("body_change",
              "What if: change a body's speed, distance or mass",
              "Multiplies a body's speed relative to another, its distance from it, or its mass, at this moment, "
              "and goes on from there: 1.5 for speed is half as fast again. What goes around the body goes with "
              "it. forecast tells beforehand what two bodies alone would do.",
              R"({"type":"object","properties":{
                   "body":)" STF_BODY R"(,
                   "around":)" STF_BODY R"(,
                   "speed":{"type":"number","minimum":0,"maximum":100,"description":"Its speed relative to `around`, as a multiple of what it is"},
                   "distance":{"type":"number","exclusiveMinimum":0,"maximum":1000,"description":"Its distance from `around`, as a multiple of what it is"},
                   "mass":{"type":"number","minimum":0,"maximum":1e9,"description":"Its mass, as a multiple of what it is"}},
                   "required":["body"],"additionalProperties":false})",
              changes, body_change),
        entry("body_templates",
              "The kinds of body on offer",
              "Bodies that body_add can put into a system by name (like): a planet like the Earth, a star like the "
              "Sun, a neutron star, a black hole, a spacecraft and others, with their masses and radii.",
              nothing,
              reads, body_templates),
        entry("body_add",
              "Put a body into the system",
              "Adds a body at this moment and goes on from there. Either one of the templates (like; see "
              "body_templates) on a circular orbit around a body (around, distance, bearing), or a body by its own "
              "numbers (name, gm, position, velocity, and kind, radius, color if wanted).",
              R"({"type":"object","properties":{
                   "like":{"type":"string","description":"The name of a template, as body_templates lists them"},
                   "around":)" STF_BODY R"(,
                   "distance":{"type":"number","exclusiveMinimum":0,"description":"With like: how far from `around` [m]; a suitable distance unless given"},
                   "bearing":{"type":"number","description":"With like: where on its circle it starts [rad]; 0 unless given"},
                   "name":{"type":"string","description":"What it is called, on one line; with like, the template's own name unless given"},
                   "key":{"type":"string","description":"A short identifier, on one line; made from the name unless given"},
                   "kind":{"type":"string","enum":["ordinary","star","white-dwarf","neutron-star","black-hole","spacecraft"]},
                   "gm":{"type":"number","minimum":0,"description":"Its mass as GM [m^3/s^2]; 0 for a test particle or a spacecraft"},
                   "radius":{"type":"number","minimum":0,"description":"[m]; a black hole's is its horizon's unless given"},
                   "color":{"type":"array","items":{"type":"number","minimum":0,"maximum":1},"minItems":3,"maxItems":3,"description":"Red, green, blue, each from 0 to 1"},
                   "position":)" STF_VECTOR("Where it is [m]: x, y, z") R"(,
                   "velocity":)" STF_VECTOR("How it moves [m/s]: x, y, z") R"(,
                   "relative_to":)" STF_BODY R"(},
                   "additionalProperties":false})",
              changes, body_add),
        entry("body_remove",
              "Take a body out of the system",
              "Removes a body at this moment and goes on from there with the others.",
              R"({"type":"object","properties":{"body":)" STF_BODY R"(},"required":["body"],"additionalProperties":false})",
              changes, body_remove),
        entry("forecast",
              "What a body would do around another",
              "What two bodies alone would do from where they are now, by Kepler's laws: whether the one orbits "
              "the other, escapes or hits it, how near and how far it gets, how long once around takes; with the "
              "speeds for a circle and for escape at that distance. The simulation, with every body in it, says "
              "what really happens.",
              R"({"type":"object","properties":{
                   "body":)" STF_BODY R"(,
                   "around":)" STF_BODY R"(},
                   "required":["body"],"additionalProperties":false})",
              reads, forecast),
        entry("field_at",
              "The gravitational field at places",
              "At each point given: how slow clocks run there (the fraction w/c^2 by which a clock at rest there "
              "falls behind one far away: what the fabric is a picture of), the pull [m/s^2] and the tide (the "
              "symmetric matrix of how the pull changes from place to place [1/s^2]: xx, xy, xz, yy, yz, zz).",
              R"({"type":"object","properties":{
                   "points":{"type":"array","minItems":1,"maxItems":10000,"items":)" STF_VECTOR("A place [m]: x, y, z") R"(}},
                   "required":["points"],"additionalProperties":false})",
              reads, field_at),
        // --- the view ---
        entry("view_get",
              "How the system is shown",
              "Every choice about the view: what the camera follows and from where, how bodies and trails are "
              "drawn, the form of the fabric (sheet, lattice or shells) and its settings, and the cut through the "
              "sheet.",
              nothing,
              reads, view_get),
        entry("view_set",
              "Change how the system is shown",
              "Sets any of what view_get shows; give what is to change. None of it changes the physics.",
              R"({"type":"object","properties":{
                   "focus":)" STF_BODY_OR_BARYCENTRE R"(,
                   "body_scale":{"type":"number","minimum":1,"maximum":1000,"description":"Bodies are drawn this many times their true radius"},
                   "min_body_pixels":{"type":"number","minimum":0,"maximum":10,"description":"Bodies smaller than this on screen are drawn as markers of this radius [pixels]"},
                   "show_trails":{"type":"boolean"},
                   "trail_frame":)" STF_BODY_OR_BARYCENTRE R"(,
                   "trail_fade":{"type":"number","minimum":0,"maximum":1},
                   "trail_color":{"type":"string","enum":["body","distance","speed","radial_speed","acceleration","kinetic_energy","potential_energy","orbital_energy","eccentricity","clock_slowing"],"description":"What the trails are coloured by: each body's own colour, or a quantity at each point of the path. Energies are per kilogram of the body; radial_speed is negative while it comes closer; clock_slowing is a fraction"},
                   "trail_measured_from":)" STF_BODY_OR_BARYCENTRE R"(,
                   "trail_colored":{"type":["integer","string"],"description":"Whose trail is coloured by the quantity: a body (its number from 0, or its key), or \"every\""},
                   "line_width":{"type":"number","minimum":1,"maximum":5,"description":"[pixels]"},
                   "fabric":{"type":"object","properties":{
                       "form":{"type":"string","enum":["none","sheet","lattice","shells"],"description":"sheet: clock slowing over one plane, as depth. lattice: a grid through space, drawn in where space holds more than flat space. shells: the surfaces in space on which clocks run equally slow"},
                       "field":{"type":"string","enum":["local","whole"],"description":"local: as one falling freely with the followed body finds it (the others' field shows as their tide only). whole: every body's field, in the coordinates of the simulation"},
                       "plane":{"type":"string","enum":["ecliptic","two_bodies","across_two_bodies"]},
                       "plane_bodies":{"type":"array","items":)" STF_BODY R"(,"minItems":2,"maxItems":2,"description":"The two bodies for the planes that go by two"},
                       "flatten":{"type":"boolean","description":"Show each body at its foot in the plane, like a map"},
                       "transform":{"type":"string","enum":["logarithmic","linear"],"description":"How depth follows clock slowing"},
                       "dynamic_range":{"type":"number","minimum":10,"maximum":1000000},
                       "depth":{"type":"number","minimum":0,"maximum":1,"description":"Depth of the deepest well, as a fraction of the camera's distance"},
                       "auto_range":{"type":"boolean"},
                       "detail":{"type":"integer","minimum":0,"maximum":2,"description":"0 coarse, 1 medium, 2 fine"},
                       "show_grid":{"type":"boolean"},
                       "show_flat_grid":{"type":"boolean","description":"Draw the flat grid the sheet's depth is measured from"},
                       "opacity":{"type":"number","minimum":0,"maximum":1},
                       "lattice_extent":{"type":"number","minimum":0.1,"maximum":1.5},
                       "lattice_strength":{"type":"number","minimum":0,"maximum":4},
                       "lattice_color":{"type":"string","enum":["curvature","slowing"]},
                       "lattice_opacity":{"type":"number","minimum":0,"maximum":1},
                       "shell_extent":{"type":"number","minimum":0.25,"maximum":3},
                       "shell_count":{"type":"integer","minimum":1,"maximum":12,"description":"How many shells at most"},
                       "shell_cut":{"type":"boolean","description":"Leave out what is above the plane, to see inside"},
                       "shell_opacity":{"type":"number","minimum":0,"maximum":1}},
                       "additionalProperties":false},
                   "section":{"type":"object","properties":{
                       "shown":{"type":"boolean"},
                       "from":)" STF_BODY R"(,
                       "through":)" STF_BODY R"(,
                       "without":{"type":["integer","string","boolean"],"description":"A body to work the sheet out without, to compare; false for none"}},
                       "additionalProperties":false},
                   "camera":{"type":"object","properties":{
                       "distance":{"type":"number","minimum":10,"maximum":1e17,"description":"From the eye to what it looks at [m]"},
                       "yaw":{"type":"number","minimum":-7,"maximum":7,"description":"[rad]"},
                       "pitch":{"type":"number","minimum":-1.5707963267948966,"maximum":1.5707963267948966,"description":"[rad]; above the plane if more than 0"},
                       "orthographic":{"type":"boolean"}},
                       "additionalProperties":false}},
                   "additionalProperties":false})",
              changes, view_set),
        entry("view_look_from",
              "Look from a standard direction",
              "Turns the camera: oblique (in perspective, from 30 degrees above the plane), above (a plan), side "
              "(an elevation: the sheet edge-on) or isometric.",
              R"({"type":"object","properties":{
                   "from":{"type":"string","enum":["oblique","above","side","isometric"]}},
                   "required":["from"],"additionalProperties":false})",
              changes, view_look_from),
        entry("view_frame_all",
              "Bring every body into view",
              "Moves the camera back or forth to where it shows every body, looking at the one it follows.",
              nothing,
              changes, view_frame_all),
        entry("picture_describe",
              "What the picture shows",
              "Composes the picture as it would be drawn now and says what is in it: the camera, the form of the "
              "fabric with what its legend says (the scale of the sheet, how much deeper it is drawn than true "
              "proportion at its level and in its deepest well, the lattice's exaggeration, the clock "
              "slowing on each shell), the colour scale of the trails when they are coloured by a quantity, and "
              "where each body is in the picture [pixels].",
              R"({"type":"object","properties":{
                   "width":{"type":"integer","minimum":16,"maximum":8192,"description":"[pixels]; the window's unless given; 8192 at most, the largest picture every GPU can draw"},
                   "height":{"type":"integer","minimum":16,"maximum":8192}},
                   "additionalProperties":false})",
              reads, picture_describe),
        // --- the guide ---
        entry("guide_steps",
              "The guide to what the fabric is",
              "The steps of the guide that takes the picture of masses denting a sheet apart: the bodies in bare "
              "space, clock slowing as a number at every place, one slice of it, the number drawn as depth, what "
              "depth means for an orbit, and another slice. Each step is a title and a text, with the numbers of "
              "this system filled in; and which step the guide is at, if it is running.",
              nothing,
              reads | guided, guide_steps),
        entry("guide_go",
              "Go to a step of the guide",
              "Starts the guide at a step, or goes to that step if it is running: the view is set to the scene of "
              "the step, and what the view was is put back by guide_leave. Time and the law of gravity are left "
              "alone. Gives the step's title and text.",
              R"({"type":"object","properties":{
                   "step":{"type":"integer","minimum":1,"description":"The step, counted from 1; guide_steps lists them"}},
                   "required":["step"],"additionalProperties":false})",
              changes | guided, guide_go),
        entry("guide_leave",
              "Leave the guide",
              "Ends the guide and puts the view back as it was when it started.",
              nothing,
              changes | guided, guide_leave),
        // --- what needs a display ---
        entry("picture_save",
              "Save the picture as a PNG file",
              "Draws the picture as it is now and writes it to a PNG file (its name has to end in .png): the scene "
              "alone, at any size up to 8192 pixels a side, or the window as it is on the screen, panels and all. A file that is there already "
              "is left alone unless replace is true.",
              R"({"type":"object","properties":{
                   "file":{"type":"string","description":"The path of the file to write, ending in .png"},
                   "replace":{"type":"boolean","description":"Write over a file of that name; false unless given"},
                   "of":{"type":"string","enum":["scene","window"],"description":"scene: the picture alone (unless given); window: the whole window, at the size it has"},
                   "width":{"type":"integer","minimum":16,"maximum":8192,"description":"[pixels], of the scene; as it is shown unless given; 8192 at most, the largest picture every GPU can draw"},
                   "height":{"type":"integer","minimum":16,"maximum":8192}},
                   "required":["file"],"additionalProperties":false})",
              changes | writes | display, picture_save),
        entry("panel_list",
              "List the panels",
              "The panels of the interface by their names, and whether each is open (it may be a tab behind another).",
              nothing,
              reads | display, panel_list),
        entry("panel_show",
              "Bring a panel to the front",
              "Opens one of the panels of the interface, by its name, and brings its tab to the front. Letter case "
              "does not matter, and a hyphen stands for a space. If there is none of that name, the refusal lists "
              "those there are.",
              R"({"type":"object","properties":{"panel":{"type":"string"}},"required":["panel"],"additionalProperties":false})",
              changes | display, panel_show),
        entry("panel_hide",
              "Close a panel",
              "Closes one of the panels of the interface, by its name, as its close button does; panel_show opens it "
              "again. The cut through the sheet is made for the Cross-section panel: closing that ends the cut.",
              R"({"type":"object","properties":{"panel":{"type":"string"}},"required":["panel"],"additionalProperties":false})",
              changes | display, panel_hide),
        entry("preferences_get",
              "How the program runs",
              "Which of the alternatives it is built with the program uses: the rendering library, the graphics "
              "interface, how exactly the shaders compute, whether pictures keep step with the display, the "
              "most pictures drawn a second, the inner loops and the typeface; and what there is to choose from "
              "for each.",
              nothing,
              reads | display, preferences_get),
        entry("preferences_set",
              "Change how the program runs",
              "Asks for other preferences, as the Preferences panel does; give what is to change. They are in use "
              "from the next frame on, as far as they can be had (preferences_get says what is), and for this run "
              "of the program only: nothing is remembered. None of it changes the physics.",
              R"({"type":"object","properties":{
                   "renderer":{"type":"string","description":"The rendering library, such as \"dawn\" or \"bgfx\""},
                   "gpu_api":{"type":"string","description":"The graphics interface, such as \"metal\" or \"vulkan\", or \"auto\" for the best there is"},
                   "shader_arithmetic":{"type":"string","description":"Which of the shaders' arithmetic is done exactly as written"},
                   "vsync":{"type":"boolean","description":"Whether pictures are presented in step with the display"},
                   "frame_limit":{"type":"integer","minimum":0,"maximum":1000,"description":"The most pictures drawn a second, with or without vsync; 0 for no limit"},
                   "kernels":{"type":"string","description":"The implementation of the inner loops, such as \"scalar\" or \"highway\""},
                   "typeface":{"type":"string","description":"The typeface of the interface"}},
                   "additionalProperties":false})",
              changes | display, preferences_set),
        entry("quit",
              "End the program",
              "Ends the program, as closing its window does.",
              nothing,
              changes | writes | display, quit),
    };
    // clang-format on
    std::vector<Command> commands;
    commands.reserve(entries.size());
    for (const Entry& one : entries) {
        Json schema = Json::parse(one.info.arguments);
        // A rule in a schema that arguments are not held to would be a promise not kept: a
        // mistake in the table above, which the first use of any command then shows.
        if (const auto wrong = unsupported_in(schema, one.info.name)) {
            throw std::logic_error(*wrong);
        }
        commands.push_back({one.info, std::move(schema), one.run});
    }
    return commands;
}

#undef STF_BODY
#undef STF_BODY_OR_BARYCENTRE
#undef STF_VECTOR

} // namespace

const std::vector<Command>& table() {
    static const std::vector<Command> commands = make_table();
    return commands;
}

const Command* find(const Host& host, std::string_view name) {
    for (const Command& command : table()) {
        if (command.info.name == name) {
            return offered(host, command.info) ? &command : nullptr;
        }
    }
    return nullptr;
}

std::expected<Json, Failure> run(Host& host, const Command& command, const Json& arguments) {
    if (auto wrong = wrong_with(arguments, command.schema, "the arguments")) {
        return std::unexpected(Failure{Failure::Kind::bad_arguments, std::move(*wrong)});
    }
    try {
        return command.run(host, arguments);
    } catch (const Refused& refused) {
        return std::unexpected(Failure{Failure::Kind::refused, refused.why});
    } catch (const std::exception& error) {
        return std::unexpected(Failure{Failure::Kind::refused, error.what()});
    }
}

} // namespace detail

std::span<const CommandInfo> commands() {
    static const std::vector<CommandInfo> list = [] {
        std::vector<CommandInfo> result;
        for (const detail::Command& command : detail::table()) {
            result.push_back(command.info);
        }
        return result;
    }();
    return list;
}

bool offered(const Host& host, const CommandInfo& command) {
    if (command.needs_guide) {
        return host.guide != nullptr;
    }
    if (!command.needs_display) {
        return true;
    }
    if (command.name == "preferences_get") {
        return static_cast<bool>(host.preferences);
    }
    if (command.name == "preferences_set") {
        return static_cast<bool>(host.preferences) && static_cast<bool>(host.set_preferences);
    }
    if (command.name == "picture_save") {
        return static_cast<bool>(host.save_picture);
    }
    if (command.name == "panel_show") {
        return static_cast<bool>(host.show_panel);
    }
    if (command.name == "panel_hide") {
        return static_cast<bool>(host.hide_panel);
    }
    if (command.name == "panel_list") {
        return static_cast<bool>(host.panel_names);
    }
    if (command.name == "quit") {
        return static_cast<bool>(host.quit);
    }
    return false;
}

std::expected<std::string, Failure> run(Host& host, std::string_view command, std::string_view arguments) {
    const detail::Command* found = detail::find(host, command);
    if (found == nullptr) {
        return std::unexpected(
            Failure{Failure::Kind::unknown_command, std::format("there is no command '{}'", command)});
    }
    detail::Json given = detail::Json::object();
    if (arguments.find_first_not_of(" \t\r\n") != std::string_view::npos) {
        given = detail::Json::parse(arguments, nullptr, false);
        if (given.is_discarded()) {
            return std::unexpected(Failure{Failure::Kind::bad_arguments, "the arguments are not JSON"});
        }
    }
    auto done = detail::run(host, *found, given);
    if (!done) {
        return std::unexpected(std::move(done.error()));
    }
    return done->dump(-1, ' ', false, detail::Json::error_handler_t::replace);
}

} // namespace stf::control
