# Driving Spacetime Fabric from a program

Everything a person does in the program with mouse and keyboard, a program can do by
sending messages: load and change scenarios, move time, put bodies in and take them out,
choose what is shown and from where, and read back what the picture says. A person is not
needed for any of it, and neither is a window.

This is for scripts, for tests, and for language models: the messages are JSON-RPC 2.0, and
the same commands are offered as tools of the Model Context Protocol (MCP), which is how
the clients of language models drive programs.

1. [One table of commands](#1-one-table-of-commands)
2. [`stf serve`: through a pipe](#2-stf-serve-through-a-pipe)
3. [`spacetime_fabric --serve`: the program with the window](#3-spacetime_fabric---serve-the-program-with-the-window)
4. [From a language model's client](#4-from-a-language-models-client)
5. [The commands](#5-the-commands)
6. [Messages](#6-messages)
7. [From C++](#7-from-c)
8. [What it will not do](#8-what-it-will-not-do)
9. [Tests](#9-tests)
10. [Possible extensions](#10-possible-extensions)

## 1. One table of commands

The module `stf.control` (`src/control/`) holds one table. Each entry is a command: a name,
a sentence or two on what it does, what it takes (a JSON Schema), and a function that does
it to a *session*. A session is the application without its window (`stf::view::Session`):
a simulation, the pace it runs at, the camera, and every setting of the view. The panels of
the program change a session; so do the commands, through the same functions.

Three things are built on the table and on nothing else, so none of them can do what the
others cannot:

| | |
|---|---|
| `stf::control::run(host, "body_remove", R"({"body":"moon"})")` | for a program in the same process |
| JSON-RPC 2.0: `{"jsonrpc":"2.0","id":1,"method":"body_remove","params":{"body":"moon"}}` | each command a method of its own name |
| MCP: `tools/call` with `{"name":"body_remove","arguments":{"body":"moon"}}` | each command a tool |

What a command takes is checked against its schema before the command sees it, so the
schema a client is shown is the rule that is enforced: there is no second list of limits to
fall out of step with it. The check covers the part of JSON Schema the table uses (`type`,
`enum`, `minimum`, `maximum`, `exclusiveMinimum`, `properties`, `required`,
`additionalProperties: false`, `items`, `minItems`, `maxItems`), and the table is refused
at its first use if a schema in it uses anything else.

The ranges of the settings that have one (how deep the sheet is drawn, how many shells, how
far the bodies are enlarged, the PPN parameters) are written down once, in
`stf::view::limits`. The sliders of the panels go by them, and a test holds the schemas of
`view_set` and `simulation_set` to them, so what a program can set and what a person can
set are the same. The one difference is the pace: the slider goes from one second a second
to 10⁹ either way, and a program may also ask for less than a second a second.

Everything is in SI units: metres, seconds, metres per second, and a mass as GM in m³/s².
A body is named by its number in the list of bodies (from 0) or by its key (`"earth"`).
File names in answers are written with forward slashes on every system, Windows included
(which accepts them).

## 2. `stf serve`: through a pipe

`stf`, the engine's program for the command line ([ENGINE.md](ENGINE.md), section 5), has a
command that holds a session and answers messages about it:

```sh
stf serve                      # the Sun, the Earth and the Moon
stf serve solar-system         # a built-in scenario, by its key (stf list)
stf serve --file mine.stf      # a scenario file
stf serve --scenarios-dir DIR  # keep and look for scenarios of one's own in DIR
```

A message is one line of JSON on its standard input; the answer is one line on its standard
output. Nothing else is written there: what it has to say to a person (one line when it
starts) goes to the error output. It ends when its input does.

```sh
$ printf '%s\n' \
    '{"jsonrpc":"2.0","id":1,"method":"simulation_step","params":{"steps":3}}' \
    '{"jsonrpc":"2.0","id":2,"method":"body_remove","params":{"body":"moon"}}' \
    | stf serve earth-moon
{"jsonrpc":"2.0","id":1,"result":{"steps":3,"time":10800.0,"julian_date":2451545.125,"went":10800.0,"stopped_early":false,"impact":null}}
{"jsonrpc":"2.0","id":2,"result":{"scenario":"earth-moon","name":"Earth and Moon, changed","changed":true,"time":0.0,"julian_date":2451545.125,"bodies":["earth"],"removed":"moon"}}
```

There is no window and no clock in `stf serve`: time moves when `simulation_step` moves it,
and never by itself. Without a directory given, scenarios of one's own are kept where the
program with the window keeps them, so each sees what the other kept.

`stf serve` is there in builds with `STF_AUTOMATION` on, which it is unless turned off (the
`minimal` preset turns it off; it is what fetches the JSON library).

## 3. `spacetime_fabric --serve`: the program with the window

The program with the window takes the same messages the same way:

```sh
spacetime_fabric --serve --scenario solar-system
```

Messages come in on its standard input and the answers go out on its standard output.
Whatever else it has to say (which GPU it draws with, how many frames it drew) goes to the
error output, so that nothing but answers is on the output. It ends when its input does,
when `quit` is called, or when someone closes its window.

A person can watch, and take the mouse, while a program drives: both change the same
session, and what a command changes is in the next frame. A command is carried out between
two frames, on the thread that draws; the lines are read on a thread of their own, which
neither touches the session nor holds up the picture. So one message is answered per frame:
sixty a second with a display that takes sixty pictures, more with `--no-vsync`, fewer under
a frame limit (`--frame-limit`, or the `frame_limit` preference).

Two things are different from `stf serve`:

- **Time passes by itself**, at the pace `simulation_set` shows, unless the program is
  started with `--paused` or paused by command. `simulation_step` takes steps either way.
- **It has seven commands more**, for what takes a window:

| | |
|---|---|
| `picture_save` | the picture as a PNG file: the scene alone at any size up to 8192 pixels a side, or with `"of": "window"` the window as it is on the screen, panels and all |
| `panel_list`, `panel_show`, `panel_hide` | the panels by name; one opened and brought to the front; one closed |
| `preferences_get`, `preferences_set` | which rendering library, graphics interface, shader arithmetic, pacing, inner loops and typeface are in use, what there is to choose from, and another choice, taken up between two frames |
| `quit` | ends the program |

  (`guide_steps`, `guide_go` and `guide_leave` are in `stf serve` too: the guide's scenes are
  views of a session. Here its panel comes to the front with them.)

The cut through the sheet belongs to its panel, as it does for a person: `view_set` with
`"section": {"shown": true}` brings the Cross-section panel to the front and makes the cut,
and closing the panel (`panel_hide`, or `"shown": false`) ends it.

What `picture_describe` describes and `picture_save` saves, unless told how large, is the
picture as it is shown: the size of the panel it is in.

## 4. From a language model's client

A client of the Model Context Protocol starts a server as a program and talks to it through
that program's standard input and output, which is what `stf serve` and
`spacetime_fabric --serve` do. In the form most clients take their list of servers in:

```json
{
  "mcpServers": {
    "spacetime-fabric": {
      "command": "/path/to/bin/stf",
      "args": ["serve", "solar-system"]
    }
  }
}
```

With `"command": "/path/to/bin/spacetime_fabric", "args": ["--serve"]` it is the program
with the window instead: the model drives, and a person sees what it does.

The model then sees each command of section 5 as a tool, with its description and the
schema of what it takes, and the sentence of instructions the server gives at the start
(SI units, how bodies are named, where to begin).

Both kinds of MCP are spoken: the one with a handshake (`initialize`, revisions 2025-06-18
and 2025-11-25), which is what clients speak today, and the one without (revision
2026-07-28: `server/discover`, and every request saying in its `_meta` which revision it
is in). Which kind a request is in is read from the request itself, so a client need not
be told and the server need not be configured.

## 5. The commands

There are 33: 26 that `stf serve` has, and 7 more in the program with the window. Either
program lists its own, with the full description and schema of each:
`{"jsonrpc":"2.0","id":1,"method":"commands"}`, or `tools/list` in MCP. A test holds this
document to that list.

**Scenarios**

| Command | Takes (`?`: may be left out) | What it does |
|---|---|---|
| `scenarios_list` | nothing | The scenarios that are built in (solar system, stars, pulsars, black holes), by key, name and group, and those of the user's own that are kept as files. (reads only) |
| `scenario_load` | `key`?, `file`?, `text`? | Starts over with another scenario: one that is built in or kept (key), a scenario file (file), or a scenario given as text in the format of those files (text; scenario_text shows the format). |
| `scenario_text` | nothing | The system as it is at this moment (bodies, masses, positions, velocities), as the text of a scenario file: to read, to change and to give back to scenario_load. (reads only) |
| `scenario_save` | `file`, `replace`? | Writes the system as it is at this moment to a scenario file (its name has to end in .stf). |
| `scenario_keep` | `name`, `replace`? | Keeps the system as it is at this moment under a name, where the program keeps the user's own scenarios: scenarios_list shows it from then on and scenario_load loads it by that name. |
| `scenario_restart` | nothing | Returns the simulation to its initial state (after changes to the system: to the state it had when the last change was made). |
| `scenario_revert` | nothing | Goes back to the scenario as it was loaded, from its start: undoes body_set, body_change, body_add and body_remove. |

**Time**

| Command | Takes (`?`: may be left out) | What it does |
|---|---|---|
| `state` | nothing | The simulation now: time [s] and Julian date (TDB), the law of gravity, the effects beyond point masses that this build has (`effects`: whether each is on; `effects_acting`: those that act on these bodies), the step, and for each body its mass (gm [m^3/s^2]), radius [m], position [m], velocity [m/s] and how slow its clock runs; how well energy and momentum have been kept; and whether two bodies have met. (reads only) |
| `simulation_set` | `law`?, `beta`?, `gamma`?, `effects`?, `step`?, `paused`?, `pace`? | The law of gravity, its parameters, the effects beyond point masses, the step of the integration, and the pace at which the program lets time pass by itself. `effects` names those to switch on or off, `{"figures": false}`; those not named stay as they are, and one this build lacks cannot be switched on. |
| `simulation_step` | `steps`?, `seconds`?, `backwards`? | Takes steps now, however the program is paced: a number of them (steps; 1 unless given), or as many as it takes to pass a stretch of simulated time (seconds). |
| `history` | `series`, `every`? | Quantities of bodies over the recorded past: for each series asked for (`quantity`, `body`, `from`?), the quantity at each recorded instant, with the instants [s since the epoch]. The quantities are those trails can be coloured by: `distance`, `speed`, `radial_speed`, `acceleration`, `kinetic_energy`, `potential_energy`, `orbital_energy` (per kilogram), `eccentricity`, `clock_slowing` (a fraction). What the Graph panel plots; any two can be plotted against each other. (reads only) |

**Bodies**

| Command | Takes (`?`: may be left out) | What it does |
|---|---|---|
| `body_set` | `body`, `position`?, `velocity`?, `relative_to`?, `gm`? | Puts a body somewhere else, gives it another velocity or another mass, at this moment, and goes on from there. |
| `body_change` | `body`, `around`?, `speed`?, `distance`?, `mass`? | Multiplies a body's speed relative to another, its distance from it, or its mass, at this moment, and goes on from there: 1.5 for speed is half as fast again. |
| `body_templates` | nothing | Bodies that body_add can put into a system by name (like): a planet like the Earth, a star like the Sun, a neutron star, a black hole, a spacecraft and others, with their masses and radii. (reads only) |
| `body_add` | `like`?, `around`?, `distance`?, `bearing`?, `name`?, `key`?, `kind`?, `gm`?, `radius`?, `color`?, `position`?, `velocity`?, `relative_to`? | Adds a body at this moment and goes on from there. |
| `body_remove` | `body` | Removes a body at this moment and goes on from there with the others. |
| `forecast` | `body`, `around`? | What two bodies alone would do from where they are now, by Kepler's laws: whether the one orbits the other, escapes or hits it, how near and how far it gets, how long once around takes; with the speeds for a circle and for escape at that distance. (reads only) |

**The field**

| Command | Takes (`?`: may be left out) | What it does |
|---|---|---|
| `field_at` | `points` | At each point given: how slow clocks run there (the fraction w/c^2 by which a clock at rest there falls behind one far away: what the fabric is a picture of), the pull [m/s^2] and the tide (the symmetric matrix of how the pull changes from place to place [1/s^2]: xx, xy, xz, yy, yz, zz). (reads only) |

**The view and the picture**

| Command | Takes (`?`: may be left out) | What it does |
|---|---|---|
| `view_get` | nothing | Every choice about the view: what the camera follows and from where, how bodies and trails are drawn, the form of the fabric (sheet, lattice or shells) and its settings, and the cut through the sheet. (reads only) |
| `view_set` | `focus`?, `body_scale`?, `min_body_pixels`?, `show_trails`?, `trail_frame`?, `trail_fade`?, `trail_color`?, `trail_measured_from`?, `trail_colored`?, `line_width`?, `fabric`?, `section`?, `camera`? | Sets any of what view_get shows; give what is to change. `trail_color` colours the trails by a quantity at each point (`distance`, `speed`, `radial_speed`, `acceleration`, `kinetic_energy`, `potential_energy`, `orbital_energy`, `eccentricity`, `clock_slowing`; `body` for their own colours), measured from `trail_measured_from` (a body or `barycentre`), on the trail of `trail_colored` (a body, or `every`). |
| `view_look_from` | `from` | Turns the camera: oblique (in perspective, from 30 degrees above the plane), above (a plan), side (an elevation: the sheet edge-on) or isometric. |
| `view_frame_all` | nothing | Moves the camera back or forth to where it shows every body, looking at the one it follows. |
| `picture_describe` | `width`?, `height`? | Composes the picture as it would be drawn now and says what is in it: the camera, the form of the fabric with what its legend says (the scale of the sheet, how much deeper it is drawn than true proportion at its level and in its deepest well, the lattice's exaggeration, the clock slowing on each shell), the colour scale of the trails when they are coloured by a quantity, and where each body is in the picture [pixels]. (reads only) |

**The guide**

| Command | Takes (`?`: may be left out) | What it does |
|---|---|---|
| `guide_steps` | nothing | The steps of the guide that takes the picture of masses denting a sheet apart: the bodies in bare space, clock slowing as a number at every place, one slice of it, the number drawn as depth, what depth means for an orbit, and another slice. (reads only) |
| `guide_go` | `step` | Starts the guide at a step, or goes to that step if it is running: the view is set to the scene of the step, and what the view was is put back by guide_leave. |
| `guide_leave` | nothing | Ends the guide and puts the view back as it was when it started. |

**Only in the program with the window**

| Command | Takes (`?`: may be left out) | What it does |
|---|---|---|
| `picture_save` | `file`, `replace`?, `of`?, `width`?, `height`? | Draws the picture as it is now and writes it to a PNG file (its name has to end in .png): the scene alone, at any size up to 8192 pixels a side, or the window as it is on the screen, panels and all. A file that is there already is left alone unless replace is true. |
| `panel_list` | nothing | The panels of the interface by their names, and whether each is open (it may be a tab behind another). (reads only) |
| `panel_show` | `panel` | Opens one of the panels of the interface, by its name, and brings its tab to the front. |
| `panel_hide` | `panel` | Closes one of the panels of the interface, by its name, as its close button does; panel_show opens it again. |
| `preferences_get` | nothing | Which of the alternatives it is built with the program uses: the rendering library, the graphics interface, how exactly the shaders compute, whether pictures keep step with the display, the most pictures drawn a second (0 for no limit), the inner loops and the typeface; and what there is to choose from for each. (reads only) |
| `preferences_set` | `renderer`?, `gpu_api`?, `shader_arithmetic`?, `vsync`?, `frame_limit`?, `kernels`?, `typeface`? | Asks for other preferences, as the Preferences panel does; give what is to change. |
| `quit` | nothing | Ends the program, as closing its window does. |

A few things are worth knowing before the first call:

- **Changing the system starts a new one.** `body_set`, `body_change`, `body_add` and
  `body_remove` go on from the present moment with the changed system, as the What if panel
  does: `time` counts from that moment again, and the Julian date goes on. `scenario_revert`
  goes back to the system as it was loaded.
- **`picture_describe` is the picture in numbers.** It composes the frame that would be
  drawn (no GPU is needed for that) and says what is in it: which form the fabric has and
  what its legend says, and where each body is in pixels. It is how a program checks what a
  person would see.
- **A step that cannot be taken is said.** `simulation_step` says how many steps it took,
  and `stopped_early` with `why` if that is fewer than asked: two bodies met, or the step is
  too long for the system ([PHYSICS.md](PHYSICS.md), section 4).
- **The guide's scenes follow one another.** `guide_go` sets the view to a step's scene;
  what a scene leaves alone of the camera is as the step before left it, so the same step
  can look different reached another way. `guide_leave` puts back the view from before.
- **Preferences asked for by command hold for the run.** `preferences_set` is answered at
  once and taken up after the frame: `preferences_get` then says what is in use, which is
  what was asked for as far as it could be had (a graphics interface the system has not is
  not had). Nothing is written to the user's preferences by it; a choice a person then
  makes in the Preferences panel keeps what is in use at that moment, as it always does.

## 6. Messages

JSON-RPC 2.0, one message a line.

| | |
|---|---|
| A request (`id`, `method`, `params`) | answered under its `id` with a `result` or an `error` |
| A notification (no `id`) | done, and not answered, whatever comes of it |
| A list of messages (a batch) | refused: one message at a time |
| A line that is no JSON | `-32700`, under the id `null` |
| No such method | `-32601` |
| Arguments that are not what the command takes | `-32602`, with what is wrong in words: `fabric.depth has to be at most 1; got 3` |
| The command could not do it | `1`, with why in words: `there is no body with the key "vulcan": the bodies are earth, moon` |
| Lists and objects more than 64 deep inside one another | `-32600`: read, and refused |

In MCP a command is called with `tools/call`, and what JSON-RPC answers with an error is
there a result with `isError: true` and the same words, as MCP asks: a model reads it and
tries again. What a command gives back is in `structuredContent`, and as text in `content`.
An unknown tool is `-32602`, and a revision that is not spoken `-32022` with those that are.

An `id` is a text or a whole number. Text that is not UTF-8 (a name read from a file) is
written with a mark in place of what cannot be read.

## 7. From C++

In the same process there is no need for messages:

```cpp
import stf.control;
import stf.view;

stf::view::Session session(*stf::make_scenario("earth-moon"));
stf::control::Host host;
host.session = &session;

auto done = stf::control::run(host, "body_change", R"({"body":"moon","speed":1.5})");
// done: the result as JSON text, or a Failure saying why not

stf::control::Server server(host);          // or message by message
auto answer = server.answer(R"({"jsonrpc":"2.0","id":1,"method":"state"})");
```

`stf::control::commands()` lists the commands with their schemas. What goes in and comes
out is JSON as text: which JSON library is behind it (nlohmann/json) is the module's own
business, and a program that uses it needs none.

Arguments are held against the schema that is shown, by one function, before a command
sees them. `stf::control::wrong_with_arguments(arguments, schema)` is that function for
anyone's use: it says what is wrong in words, or nothing. It knows a part of JSON Schema
(`type`, `enum`, `minimum`, `maximum`, `exclusiveMinimum`, `properties`, `required`,
`additionalProperties` as true or false, `items`, `minItems`, `maxItems`), and a schema
that uses anything else is itself reported as what is wrong: a rule that nothing is held
to would be a promise not kept. The table of commands is checked the same way when it is
first used.

`Host` is what the commands act on, and what only the program around the session can do
for them (save a picture, show a panel, keep a guide, change how it runs, quit). A command
that needs something the host cannot do is not offered: `stf serve` has no window, so it
lists 26 commands, and `picture_save`, the panels, the preferences and `quit` are not among
them.

A program with a thread of its own to keep (one that draws) does not wait for lines.
`Exchange` is what goes between: whatever listens hands a message over from its thread and
waits, and the owner of the session answers what has come in once a frame
(`answer_pending`). `LineListener` is a listener for a stream of lines. That is all
`spacetime_fabric --serve` is made of, and another program with a display of its own can
be driven the same way.

`stf.control` is built in the tree (target `stf::control`); it is not among the libraries
that are installed, which are the engine's.

## 8. What it will not do

A program that drives this one may be a language model reading text that someone else
wrote for it, so the commands are held to what they are for:

- **It writes two kinds of file and no other.** `scenario_save` writes only to a name
  ending in `.stf`, and `picture_save` only to one ending in `.png`. What a scenario is
  called and described as is the caller's own text; a file that could hold any text under
  any name could be a script. Nothing runs a `.stf` or a `.png`. A file's name with a
  control character in it is refused, for reading too: a NUL would end the name where the
  system reads it, after its ending has been checked.
- **It reads only files.** `scenario_load` reads an ordinary file of at most 16 MB, not a
  pipe or a device that could keep it waiting or fill the memory.
- **It writes over nothing unasked.** A file that is there is left alone unless the call
  says `"replace": true`; `scenario_keep` likewise for a name already kept.
- **A key is not a path.** `scenario_load` by key looks among the built-in scenarios and
  in the directory of kept ones, and nowhere else: `../somewhere` names nothing.
- **A name is one line.** What a body or a kept scenario is called goes into scenario
  files, lists and file names, so a name or a key given by command is refused if it is
  empty, longer than 200 bytes, has a line break or another control character or a `#` in
  it, or starts or ends with a blank. (A scenario file written with such a name would not
  read back as the same.)
- **It listens nowhere.** `stf serve` and `spacetime_fabric --serve` talk to the program
  that started them, through the pipe that program gave them, and to nobody else. There is
  no network in either.
- **It leaves the user's own settings alone.** Preferences asked for by command are not
  written to the user's preferences file, and a program started with `--serve` for a test
  (`--frames`) reads and leaves no layout, preferences or scenarios of the user's unless
  told where.
- **It runs nothing.** No command starts a program or evaluates text as code.
- **What it is sent cannot break it.** Arguments are held against the schema before a
  command sees them; a message that is no JSON, or nested a hundred thousand deep, is
  answered with an error and the session is as it was.

What remains is what the commands are for: `scenario_load` with `file` reads any file the
user can read (and says what line of it is no scenario), and the two writing commands make
files and directories wherever the user can. The MCP list marks them (`destructiveHint`),
and clients ask before calling such tools; a client that does not ask should not be given
this server together with text from strangers.

## 9. Tests

`tests/control/` drives a session through the commands and holds every answer against the
engine and the session themselves: the state to the last bit, steps against the engine's
steps, the field against the engine's field, every setting of the view read back and set,
the picture described against the frame composed, and the ranges in the schemas against
those the sliders go by. The messages are held to JSON-RPC 2.0 and to both kinds of MCP,
message by message. `tests/cli/` runs `stf serve` at the other end of a pipe: sessions in,
answers out, nothing else on the output, and every way of asking wrongly refused before a
line is read.

`tests/app/` does the same with the program with the window, once with each rendering
library (these need a GPU: `ctest --preset dev-gpu`): a session through the pipe with
nothing but answers on the output; the fabric the command line asked for told back by the
program as the fabric in its picture (`--fabric shells --cut-shells`, the lattice, the
sheet in both proportions, none); the guide; the cut and its panel; preferences changed
between two frames, to another rendering library where the build has two, with a file of
preferences neither made nor changed by it; and the picture and the window saved as PNG
files of the sizes asked for and answered.

## 10. Possible extensions

- A listener on the machine's own address (HTTP on 127.0.0.1, with a token), for clients
  that connect to a running program instead of starting one.
