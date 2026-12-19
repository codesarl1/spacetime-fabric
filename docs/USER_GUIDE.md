# User guide

How to use Spacetime Fabric, and how to read what it shows. The [README](../README.md) says
what the program is and how to build it; [PHYSICS.md](PHYSICS.md) has every equation and
number with its source.

## How true is each picture?

Everything the program computes comes from published equations and measurements. The
pictures are another matter: a picture has to choose what to show and how. This guide marks
each one:

| Picture | How true is it? |
|---|---|
| Bodies and their paths | Real positions and speeds, from the equations JPL uses for its planetary tables |
| [Spacecraft](#spacecraft) | Real starting points from JPL; gravity alone after that, no engine firings |
| [The sheet](#the-sheet) ("gravity well") | A standard teaching picture, drawn as a graph of how slowly clocks run. The rubber-sheet story told with it is misleading |
| [The shells](#the-shells) | Standard: surfaces on which clocks run equally slowly |
| [The lattice](#the-lattice) | This program's own illustration of a real effect |
| [What if](#what-if) | Real physics applied to made-up changes |
| [OJ 287](#stars-pulsars-and-black-holes) and the planet Proxima d | **Not proven**: a proposed model and a candidate planet |

The sheet and the lattice are exaggerated a great deal, because the real effects are far too
small to see, and the factor is always shown. The shells are not exaggerated. Distances are
never altered; bodies are drawn at their true size unless the View panel enlarges them.

## Running the program

```sh
spacetime_fabric                               # Earth and Moon
spacetime_fabric --scenario sun-earth-moon
spacetime_fabric --scenario solar-system --focus earth --time-warp 2.6e6
spacetime_fabric --list-scenarios
spacetime_fabric --scenario sgr-a-star         # the black hole at the centre of the Milky Way and the star S2
spacetime_fabric --scenario double-pulsar      # two neutron stars 900 000 km apart, round each other in 2 h 27 min
spacetime_fabric --scenario gaia-bh1 --panel physics
spacetime_fabric --list-gpu                    # the GPU adapters and APIs this build can use
spacetime_fabric --gpu-api vulkan              # use one of them
spacetime_fabric --renderer bgfx               # draw with the other rendering library of the build
spacetime_fabric --shader-math geometry        # the GPU computes where things are as written, their colours as it likes: nearly as fast as...
spacetime_fabric --shader-math fast            # ...letting it round all of the shaders' arithmetic as it likes, which is less exact
spacetime_fabric --scenario earth-moon --frames 120 --screenshot frame.png
spacetime_fabric --scenario sun-earth-moon --focus earth --zoom 150 --pitch 50
spacetime_fabric --look-from above             # a plan: straight down, without perspective (also side, isometric, oblique)
spacetime_fabric --orthographic --pitch 20     # any direction without perspective
spacetime_fabric --pan 0.3,-0.2                # look beside the followed body: it is drawn 0.3 picture heights right of the middle, 0.2 below
spacetime_fabric --fabric linear --field whole # the sheet in true proportion, the whole field
spacetime_fabric --no-flat-grid                # the sheet without the flat grid it is compared with
spacetime_fabric --fabric shells               # the surfaces in space on which clocks run equally slow, instead of the sheet
spacetime_fabric --fabric shells --cut-shells  # cut open along the plane of the sheet: bowls whose rims are the sheet's contour lines
spacetime_fabric --scenario ulysses            # a spacecraft on an orbit over the Sun's poles, square to the planets'
spacetime_fabric --fabric lattice              # the lattice through space instead of the sheet
spacetime_fabric --fabric lattice --lattice-color slowing --scenario sun-earth-moon --focus earth --zoom 150
spacetime_fabric --fabric off
spacetime_fabric --guide 1                     # start in the guide to what the sheet is (steps 1 to 6)
spacetime_fabric --scenario sun-earth-moon --focus earth --zoom 60 --cut earth,moon,moon
                                               # the sheet in profile from the Earth through the Moon, with and without the Moon
spacetime_fabric --what-if moon,earth,1.5      # what if the Moon had half as much speed again: it leaves
spacetime_fabric --scenario sun-earth-moon --what-if moon,earth,0 --focus earth --time-warp 86400
                                               # what if it had none: it falls onto the Earth in five days
spacetime_fabric --scenario my-pulsars         # a scenario of your own, by its name in --list-scenarios
spacetime_fabric --scenario ~/systems/two-stars.stf   # or any scenario file
spacetime_fabric --panel bodies --panel physics # with these panels' tabs in front
spacetime_fabric --font b612                   # the interface in another typeface of the build (--list-fonts)
spacetime_fabric --list-simd                   # the implementations of the inner loops in this build
spacetime_fabric --simd highway                # use one of them
spacetime_fabric --help
```

In the viewport: drag to turn the view, Shift-drag (or drag with the right or middle button)
to move it, scroll to zoom, double-click a body to follow it. What each button does when
dragged (turn, move, zoom or nothing), what Shift does, which way the wheel zooms and how far
a notch takes it are set under *Mouse over the picture* in the Preferences panel; the View
panel says what they are. The panels can be dragged,
docked and stacked; the arrangement is kept between runs in the per-user settings directory
of the platform, and *Window → Reset layout* restores the default. What is chosen in the
Preferences panel is kept there as well (`preferences.ini`, a few lines of text).

### Reading sizes off the picture

- **Scale bar** (bottom left of the picture): a round length and how long it is in the
  picture, in km, and in au and light-years where those are sensible sizes. In perspective it
  holds at the centre of the view; things nearer are drawn larger.
- **The squares of the grid.** Under the scale bar: how large a small square of the sheet's
  grid is, between neighbouring lines, and how large a large one, between the brighter
  lines: "small squares of the grid: 100 000 km", "large squares: 1 million km". Grid lines
  are always a power of ten apart, ten small squares to the side of a large one, and two of
  the brightest lines cross at the body the camera follows. Nothing is written on the sheet
  itself.
- **Views without perspective** (buttons at the bottom right, or `--look-from`): *Above* is a
  plan, in which a square of the grid is a square and distances can be measured anywhere;
  *Side* looks along the plane, so the sheet is seen edge-on as a profile hanging below the
  level line of the flat grid; *Isometric* shows the three axes equally foreshortened, as in
  a technical drawing; *Oblique* is the perspective view a scenario starts in. In the three
  orthographic views a thing has the same size in the picture however far away it is. The
  *Perspective/Orthographic* button switches the projection for any direction of view.
  Above and beside mean above and beside the sheet: when the sheet is laid through bodies,
  in whatever plane that is, the camera stands on it and the sheet is level in the picture.
- **Moving the view.** Dragging with Shift slides the picture along the plane of the sheet
  like a map: what was under the mouse stays under it. The camera goes on following its
  body, looking beside it; the View panel says how far, and *Centre* looks straight at the
  body again. The grid stays where it is while the view moves.

Bodies are drawn at their true size, which at the scale of an orbit is less than a pixel;
they then appear as small markers. The View panel can enlarge them. Distances are never
altered.

## Panels

| Panel | What it is for |
|---|---|
| Simulation | scenario, time (pause, step, time warp, backwards), the law of gravity (general relativity or Newton, and the PPN parameters β and γ), the effects beyond point masses that the program was built with (*Shapes of the bodies*: the Earth's bulge and the Sun's), the step, the conserved quantities now |
| Physics | what is being computed, from which equations and data, how relativistic the system is right now, and what is not modelled |
| View | which body the camera follows and how far beside it the view has been moved, perspective or not, sizes of bodies and markers, trails, and what they are coloured by |
| Fabric | sheet, shells, lattice or none of them; for the sheet its field, plane, scale and drawing (with or without the flat grid to compare it with), for the shells their field, how many, whether they are cut open, and the slowing each stands for, for the lattice its field, the strength of its pull, what its lines are bright by; and the legend of either in numbers |
| Diagnostics | plots against time: how far the conserved quantities have changed since the start (in joules, newton-seconds and joule-seconds, and relative to the quantity under the mouse), the barycentre, and the turning of an orbit's periapsis beside what relativity alone predicts |
| Graph | any quantity of a body (distance, speed, energies, eccentricity, clock slowing and the rest, measured from any body) against time or against another, over the recorded past; several at once |
| Bodies | each body's GM, mass, radius, distance, speed, and how slow its clock runs; click one to follow it |
| Performance | frame times, the cost of the physics, and what calculates and draws: the kernels, the rendering library, its GPU API and the shaders' arithmetic |
| Preferences | the choice among what the program is built with: the rendering library and its GPU API, how exactly the shaders compute (exact, exact geometry, fast), whether pictures wait for the display, the most pictures drawn a second, the kernels, the typeface. Remembered between runs (also *File → Preferences...*) |
| Cross-section | the sheet in profile along a line through two bodies, which is drawn on the sheet in white while the panel is in sight; the same without a chosen body, to compare; under the mouse, what each body adds at that place |
| Guide | what the sheet is, in six steps, each a text and a view of the running simulation (also *Help* in the menu bar) |
| What if | one body given another speed, distance or mass, as things are at that moment; what two bodies alone would then do, in words; and the simulation to see what really happens. Below that, closed until wanted: a body put in, a body taken out, and the scenario kept under a name |

**Coloured trails.** In the View panel, *Colour by* colours each point of a trail by a
quantity of the body when it was there, read on a colour scale beside the scale bar:

| Colour by | What it shows |
|---|---|
| Distance | how far the body is from the one it is measured from: the nearest and farthest points of an orbit |
| Speed | how fast it moves relative to it: fastest where it is nearest (Kepler's second law) |
| Speed towards or away | blue where it comes closer, red where it goes away (as light is shifted) |
| Acceleration | how hard gravity pulls it, compared with what it is measured from |
| Kinetic energy | v²/2 per kilogram of the body |
| Potential energy | −GM/r per kilogram: of the one body, or of all the others when measured from the barycentre |
| Orbital energy | the two together: below zero the body is bound and cannot leave |
| Eccentricity | of the orbit around what it is measured from, as if the two were alone: 0 a circle, towards 1 ever longer, 1 and more no orbit at all |
| Clock slowing | how much slower the body's clock runs, from its speed and the gravity of the others, in time lost a day |

Energies are per kilogram: multiplied by the body's mass they are in joules. They are not
*mgh*, which holds only near a planet's surface, where the pull hardly changes with height:
between bodies the potential energy is −GM*m*/*r*, zero infinitely far away. Speeds and
energies depend on what they are measured from: the Moon goes round the Earth at about
1 km/s, and round the Sun at about 30 km/s. *Coloured* may give one body's trail a scale of its
own: *Sun, Earth and Moon*, the Moon's trail measured from the Earth by distance, shows
where in each month it comes nearest. The same from the command line:

```sh
spacetime_fabric --scenario sun-earth-moon --focus earth --trail-color distance,earth,moon
```

**Every graph** (Diagnostics, Graph, Cross-section, the frame times) reads off its values under
the mouse. It follows its data until zoomed or moved: scroll to zoom (over an axis, that axis
alone), drag to move, drag a box with the right button to zoom to it, and double-click to see
all of it and follow it again. A click on a name in a graph's legend hides that series, and
another shows it again.

Something to try: *Earth and Moon* at a year per second with the Diagnostics panel open, and
*Shapes of the bodies* switched off in the Simulation panel. With general relativity the
periapsis of the Moon's orbit turns at the predicted 0.06 arcseconds per century; switch to
Newton's gravity and it stops. Switch the shapes on again: the Earth's flattening turns the
orbit some ten thousand times faster, about 600 arcseconds per century.

Choosing another rendering library, GPU API or arithmetic for the shaders in the Preferences
panel replaces the renderer while the simulation carries on; nothing of the scene is kept on
the GPU. (On macOS there is only Metal to choose as the API.)

Pictures keep step with the display (*VSync* in the Preferences panel, on unless turned off;
`--no-vsync` on the command line): as many a second as it shows, and no more. A *Frame rate limit* (none unless chosen; `--frame-limit <n>` on the command line)
holds them to fewer, with or without keeping step: at 60 a second a display that takes 144
is given 60, which spares the GPU, the fan and the battery. Out of step with the display and
without a limit, pictures are drawn as fast as they can be, which is for measuring.

Dawn compiles its shaders for the GPU when it starts (bgfx's are compiled with the program).
Meanwhile the picture says what is being compiled and how far it has got, and the simulation
waits for it. What is compiled is kept for the next start with the same GPU, driver and
settings, which then takes it from there: in the per-user cache, `%LOCALAPPDATA%\Spacetime
Fabric\shaders` on Windows, `~/Library/Caches/Spacetime Fabric/shaders` on macOS and
`~/.cache/spacetime-fabric/shaders` elsewhere. It matters most on Windows through Direct3D 11,
where the first start takes nearly seven minutes and the next under a second. Closing the
window, or choosing another API, while it compiles does not wait for it. The Preferences
panel says how many compiled shaders are kept and how much room they take, and *Delete*
deletes them; so does `--clear-shader-cache`, and the folder may also be deleted by hand at any
time. `--shader-cache <dir>` keeps the shaders in another folder, and `--no-shader-cache`
keeps none. A run of so many frames or seconds keeps none unless it is told where.

Whatever can be changed while the program runs is in that panel and is remembered; an option
on the command line counts for that run and comes first. Only what cannot be changed in a
running program is a build switch (below): which libraries are compiled in at all. A run
that is given a number of frames or a time to run for (`--frames`, `--run-for`) neither reads
nor leaves preferences, unless `--preferences <file>` says where they are.

## The sheet

> **How true is it?** A standard picture, read one particular way. Graphs of a "gravity well"
> like this one are used in physics teaching to show the gravitational potential. The
> rubber-sheet story often told with them (a ball rolling into a dent) is misleading, and
> the guide inside the program explains why. Physicists draw the curving of *space* another
> way, as an "embedding diagram" (Flamm, 1916); this program does not draw that yet.

The familiar picture of masses denting a rubber sheet is drawn here as a graph with a scale.
Over one flat slice through space, the depth of the sheet at a place is **how much clocks run
slow there**. Clocks near a heavy body really do tick more slowly: this has been measured on
Earth (clocks on a mountain gain on clocks in a valley) and the GPS satellites have to be
corrected for it. In numbers, the depth is the sum of GM/(c²r) over the bodies (G is the
gravitational constant, M a body's mass, c the speed of light, r the distance to the body).
This slowing of time is the part of Einstein's gravity that makes slow-moving things fall and
orbit. The sheet is not the shape of space, and nothing rolls on it: the bodies are moved by
the equations of motion, and the sheet is computed from where they are.

- **Exaggeration.** Near the Earth clocks run slow by 7 parts in 10¹⁰; drawn in proportion the
  sheet would be flat to a millionth of a pixel. The factor by which depth is exaggerated is
  always on screen, and the Fabric panel has a table from depth to clock slowing and to the
  time a clock loses per day.
- **Scale.** *Linear* draws depth in proportion to the slowing: the Moon's well beside the
  Earth's is then a twentieth as deep and nearly vanishes, which is how small it is.
  *Logarithmic* (the default) squeezes deep wells so that wells of very different depth can
  be seen together. Depth is measured from the level at the edge of the sheet. With the
  logarithmic scale, how steep the sheet is only roughly compares how strong the pull is.
- **Field.** *Whole field* is the slowing due to every body. Near a planet most of that is the
  Sun's, sloping across the view by as much as the planet's whole well. *As found falling with*
  the body the camera follows (the default) leaves out the value and the slope of the other
  bodies' field at that body: what an observer in free fall with it cannot feel. What remains
  is the body's own well and the tides of the others (a tide is the small difference between
  a body's pull on the near side and on the far side of something). The astronomers'
  standard for clocks and coordinates near a planet does the same: the "local reference
  systems" of the International Astronomical Union (IAU Resolution B1.3 of 2000).
- **Plane.** The sheet is one slice through space, and any plane will do: the plane of the
  ecliptic through the camera's focus, the plane through two chosen bodies, or the plane
  through one body that is square to the line to another, in which the second is straight
  above the first. Bodies are rarely all in one plane: by default each is shown at its foot
  in the plane, like on a map; this can be turned off for a true slice, in which a body off
  the plane floats above the sheet or hangs below it, joined by a thin line to the place of
  the sheet it is over.
- **Flat grid.** Drawn faintly with the sheet, in amber: the same grid lines in the plane
  itself. That is the level depth is measured from, where the sheet lies at the shallowest
  place in view and would lie everywhere with no well in it. Each amber line is straight above
  the line of the sheet that it becomes, so the gap between the two is how far the sheet is
  pushed down there. Where the gap is less than a few pixels the amber line is left out.
  The Fabric panel and `--no-flat-grid` turn it off.
- **Detail.** The sheet is a mesh, finer around each body. Only how densely it is sampled
  changes with the level of detail and the zoom: the field is evaluated exactly at every
  vertex and again at every pixel, and tests compare the pixels with the same sum computed in
  double precision.

A body drawn as a dot because it would be smaller than a pixel is placed where its well is as
wide as the dot, not at the bottom of a well too narrow to see.

### What the sheet is, step by step

The picture is easy to take for the thing: a surface in space that bodies rest on and dent.
The **Guide** panel (or *Help* in the menu bar, or `--guide 1`) takes it apart in six steps.
Each sets the view to show one thing while the simulation goes on running, quotes the
simulation's own numbers, and the view is put back on leaving.

1. **Space, and nothing else.** The two bodies and a path. There is no sheet in space, and no
   up or down.
2. **A number at every place.** Clocks run slow near a mass; by how much is a number at every
   point of space, in all three dimensions. The surfaces on which it is the same: spheres
   around the body, one inside the other ([the shells](#the-shells)).
3. **One slice of it.** A surface cannot show three dimensions of numbers, so one flat slice
   is taken, as a weather map takes one level of the air. Seen from above: a flat, coloured
   map with a square grid. The rings in which the shells crossed that plane are its lines of
   one colour.
4. **Draw the number as depth.** Every point of the map is pushed down by its number. That is
   the whole construction. Down is the axis of a graph, not a direction in space.
5. **Why the Moon neither leaves nor falls in.** The depth of a well, times c², is the energy
   it takes to carry a kilogram out of it: for the Moon about 1 MJ per kilogram (counting the
   wells of both the Earth and the Moon, since each pulls on the other), of which it has half
   in its motion. That reading of the picture is right. The ball rolling down the slope is not:
   nothing pulls anything down the picture, the slope stands for the pull itself, and the
   Moon stays up because it moves sideways.
6. **The other slices.** The slice was a choice. In the one square to the line between the
   two, the Moon is straight above the Earth; the Earth's well has the same shape as before,
   because every slice through its middle shows the same well, and the Moon is nowhere near the sheet.
   Whether a body is beside a well or above it says which slice was drawn, and nothing about
   the bodies.

The guide is told with the two bodies of the orbit chosen in the Diagnostics panel.

### The sheet in profile

The **Cross-section** panel (or `--cut earth,moon`) plots the depth of the sheet along a
straight line through the feet of two bodies, a third of their distance beyond each. Across
is distance along the line; down is depth as the sheet is drawn, marked in what a clock
loses per day; the amber line is the level of the flat grid. The line is drawn on the sheet
in white while the panel is in sight.

- **What each body does.** Every mass lowers the sheet around itself. Choose a body to
  *compare without* (`--cut earth,moon,moon`) and a second curve shows the sheet as it would
  be without it. Point at the profile for the sheet at that place taken apart into each
  body's part, which add up to it.
- **Up as well as down.** With the field shown as found falling with the followed body, a
  distant body adds only its tide, which lowers the sheet towards that body and away from
  it and *raises* it at right angles to that: a part with a minus sign.

## The shells

> **How true is it?** Standard. Surfaces on which the gravitational potential is the same
> ("equipotential surfaces") are an everyday tool of physics and geodesy; the shape of the
> sea surface, the geoid, is one of them.

The sheet shows the slowing of clocks over one plane, and the question it leaves is what goes
on in all the others. The shells answer it without choosing a plane (Fabric panel, or
`--fabric shells`). Each is a surface in space on which clocks run slow by one and the same
amount: the places where a sheet over any plane would be equally deep. Around one body they
are spheres, one inside the other, down to the body. Every plane through the body cuts them
in circles, which are the contour lines of the well that a sheet over that plane shows.
That is why a small body can be beside a large one on one sheet and straight above it on
another: both sheets are slices through the same nest of shells.

- **Nothing is exaggerated.** A shell is where it is in space, at the scale of the bodies.
  What tells the shells apart is the number each stands for, and the Fabric panel lists
  them: the slowing, what a clock loses per day there, and the colour, from blue where clocks
  run least slow to a warm white.
- **Round amounts.** Shells are drawn at 1, 1.5, 2, 3, 5 and 7 times the powers of ten that
  lie between what is found at the edge of the view and what is found just outside the bodies
  as they are drawn; fewer to the decade if that is more than asked for (7 unless changed,
  12 at most). Where the field changes little across the view, as the Sun's does around the
  Earth (by a part in a hundred), they are evenly spaced instead, like the marks of a ruler.
- **Field.** The same two as the sheet's. *Whole field*: near a planet the shells are the
  Sun's, huge spheres that pass as nearly flat sheets, and the planet only dents them and
  has a few small ones of its own. *As found falling with* the followed body (the default):
  the body's own round shells, and the others' tide in their shape. Only shells that close
  around the bodies in view are drawn then; from too far away none does, and the panel says
  so.
- **The plane, and the cut.** Where a shell crosses the plane of the sheet a bright line is
  drawn: one contour line of that sheet. *Cut open along the plane* (`--cut-shells`) leaves
  out everything above it, which turns the shells into bowls one inside the other, their
  rims the contour lines.
- **Seen through.** Shells add their light to the picture and hide nothing; each is brightest
  where the line of sight grazes it, which draws its outline. They fade towards the edge of
  the ball they are looked for in, whose size follows the viewing distance.
- **Detail.** The surfaces are found by the engine, in double precision, anew whenever the
  bodies have moved: every corner of every flat piece is placed on its shell to rounding
  error, and the level of detail only changes how many pieces there are. Around each body
  away from the middle of the view they are looked for again on a finer grid. Tests compare
  the pixels of both renderers with where the shells are known to be.

## What if

*What if the Moon had a little more speed? What if it had none?* The **What if** panel (or
`--what-if moon,earth,1.5`) changes one body of the running system and lets the simulation
show what comes of it.

- Choose a body and the body its motion is **counted from** (the Moon from the Earth, to
  begin with), then drag its **speed**, **distance** or **mass** to a multiple of what it
  is. *Stop*, *Circle* and *Escape* set the speeds that mean something: none, the speed of a
  circular orbit at that distance, and a twentieth over the least speed that takes the body
  away for good, which is the circular speed times √2.
- The panel says what **two bodies alone** would do with that, from Kepler's laws: stay in
  orbit between two distances, with its period; leave; or hit the other body, and when.
  With a third, heavier body about, it also says how far out the smaller one can hold a
  satellite at all (its Hill radius: 1.5 million km for the Earth beside the Sun), since an
  orbit wider than that is the Sun's to take.
- **Apply** makes the change at that moment and the simulation carries on, with every body
  and with relativity; the view stays as it was. The two bodies share the change so that
  their common centre of mass keeps its place and its motion, and moons of either go with
  it. *Restart* comes back to the change; *Undo all changes*, or choosing the scenario
  again, to the scenario as it was.

What the simulation adds to the forecast is the point of it. In the Sun–Earth–Moon scenario
the Moon is gone within five months if it is given a quarter more speed, well short of the
41 % that two bodies alone would need; with 15 % more it stays, ranging further than the
forecast says. Near that edge the outcome is chaotic: a little more or less speed can as
well bring it back onto the Earth. Where two bodies come close the steps are shortened to follow them, and where they
touch the simulation stops and says so: what a collision does is not modelled.

## Stars, pulsars and black holes

Beyond the solar system the scenarios are made from published masses and orbits
([PHYSICS.md, section 2.1](PHYSICS.md) has every number with its source and what had
to be assumed). They are in the *Scenario* menu under their own heading, and each starts at a
pace at which its quickest orbit takes about half a minute to watch.

| `--scenario` | What it is | 1 s shows |
|---|---|---|
| `sgr-a-star` | The black hole of 4.3 million solar masses at the centre of the Milky Way with the star S2, which passes it at 7700 km/s every 16 years, and three more stars | 1 year |
| `alpha-centauri` | The Sun's nearest neighbours: A and B round each other in 80 years, Proxima 13 000 au away | 5 years |
| `proxima` | Proxima Centauri with its planet b and the candidate planet d (not yet confirmed) | 6 hours |
| `hulse-taylor` | The first binary pulsar: two neutron stars round each other in 7 h 45 min | 30 minutes |
| `double-pulsar` | PSR J0737−3039: two pulsars in 2 h 27 min | 5 minutes |
| `gaia-bh1` | A star like the Sun around a black hole of ten solar masses that gives no light | 10 days |
| `cygnus-x1` | The first object widely accepted as a black hole, with the huge blue star it shares 5.6 days with | 6 hours |
| `oj-287` | **Not proven:** one proposed model of a flaring quasar, a black hole of 150 million solar masses around one of 18 billion. Whether it holds two black holes is still debated | 100 days |

What to expect of them:

- **The pulsars and S2 are what general relativity at this order is good for.** The orbit of
  the Hulse–Taylor pair turns by 4.2263° a year here (measured: 4.226 585°), that of the double
  pulsar by 16.8996° (16.899 323°), that of S2 by 12.2′ each time round (GRAVITY 2022:
  12.1′ × (1.00 ± 0.14)). The *Diagnostics* panel plots the turning as it happens, and
  *Newtonian gravity* in the *Simulation* panel switches it off.
- **OJ 287 is beyond it**, and its description says so: the smaller hole passes the larger at
  more than a quarter of the speed of light. Its orbit turns by 35° each time round here and
  by 39° in the model fitted to the quasar's outbursts, which also has the larger hole spin.
  The model itself is not established: an outburst it predicted for 2022 was not seen
  (Komossa et al. 2023), and other astronomers find a much lighter central black hole.
- **Black holes** are black balls of radius GM/c² (the horizon in the coordinates used) with
  a coloured ring to find them by; anything that touches one stops the simulation, as any
  impact does. **Pulsars and magnetars** are neutron stars to gravity: neither the beam nor
  the magnetic field moves anything at these distances. A **quasar** is a black hole made
  bright by the gas falling into it; the gas and its light are not modelled.
- **Not modelled:** gravitational waves (they bring the Hulse–Taylor pair 3.5 m closer a
  year), spin, tides, gas passing from one body to the other.
- **The sheet** runs as deep as a well can be seen. A neutron star 12 km across with its
  companion a million km away is a dot in the picture, and the bottom of its well is far
  narrower than the dot; the scale is fitted to the well where it is as wide as the dot, and
  the legend states the bottom and that it is too narrow to see. Seen from far away, clocks at
  the horizon of a black hole stand still, and its well is drawn to end there. Close to a
  black hole the equations used here (one step past Newton) are no longer accurate, so the
  picture there is a sketch, not a calculation to trust.

## Spacecraft

Missions that flew, under the *Spacecraft* heading of the *Scenario* menu. Each starts where
JPL's navigators had the spacecraft on a day of its flight, with the Sun, the planets, the
Moon and Pluto where JPL's planetary tables have them that day. From there gravity alone
moves it: **the simulation fires no engine.** So every scenario starts after the last firing
before what it shows, and stops being the real flight at the next one: a craft that braked
into orbit around the Moon or Mars swings past it here. The first view follows what the
craft passes, with the trails drawn as that body sees them, and the *Graph* panel plots how
far the craft is from it.

| `--scenario` | What it shows | How close to the real flight |
|---|---|---|
| `voyager-1-jupiter` | Voyager 1 past Jupiter, 5 March 1979: the swing-by that sent it on to Saturn | passes as close as it did; 30 000 km off two months on |
| `voyager-2-saturn` | Voyager 2 past Saturn, 26 August 1981, bent towards Uranus and Neptune | passes as close as it did; 50 000 km off a month on |
| `voyagers-leaving` | Both Voyagers from 1990, leaving the solar system | a few million km off 36 years on, 25 billion km out |
| `pioneer-10-jupiter` | Pioneer 10, the first to Jupiter, 4 December 1973 | passes as close as it did; 40 000 km off six weeks on |
| `new-horizons-pluto` | New Horizons past Pluto and Charon, 14 July 2015 | 2 300 km off a month on |
| `cassini-earth` | Cassini past the Earth on its way to Saturn, 18 August 1999 | within 100 km of the height it passed at |
| `juno-earth` | Juno past the Earth on its way to Jupiter, 9 October 2013 | within a few tens of km of the height |
| `parker-solar-probe` | Parker Solar Probe past Venus, 6 November 2024, then 6.9 million km from the Sun | within a few tens of km of the height at Venus; as near the Sun |
| `mangalyaan-mars` | India's Mars Orbiter Mission to Mars, 2014 (it flies past here) | 3 400 km off the day before it arrived |
| `chandrayaan-1-moon` | Chandrayaan-1, lost in 2009 and found again in 2016, around the Moon 200 km up | 700 km off a week on |
| `chandrayaan-2-moon` | Chandrayaan-2 from the Earth to the Moon, August 2019 (it swings past here) | 1 800 km off just before it braked |
| `chandrayaan-3-moon` | Chandrayaan-3 from the Earth to the Moon, August 2023 (it swings past here) | 250 km off just before it braked |
| `artemis-1-moon` | Orion of Artemis I to the Moon, November 2022 (it swings past here) | 70 km off just before it fired |
| `ulysses` | Ulysses on its orbit over the Sun's poles, from 2000 | 125 km off a month on |

The differences that remain come from what is left out: small firings of thrusters along the
way, sunlight and leaking gas pushing the craft, the planets' flattening, and moons (a planet
with moons stands for its whole system, at the point they all circle; for Pluto and Charon
that point lies outside Pluto). Tests hold the program to these numbers
([PHYSICS.md, section 10.2](PHYSICS.md)).

```
spacetime_fabric --scenario voyager-1-jupiter
spacetime_fabric --scenario chandrayaan-3-moon --trail-color speed,earth
```

## Scenarios of your own

Below its sliders the **What if** panel has three more parts, closed until they are wanted.

- **Add a body** puts a body into the running system: a moon like ours, a planet like the
  Earth or like Jupiter, a red dwarf, a white dwarf, a star like the Sun, a neutron star
  (pulsar), a magnetar, a black hole of a star's mass, of a galaxy's centre or of a
  quasar, or a spacecraft. Each is a typical one of its kind, and the panel shows its mass;
  a spacecraft has none to speak of, so it goes where the others' pull takes it and they do
  not notice it. It goes around a
  body of your choice, at a distance and in a direction of your choice, on a circle in the
  plane z = 0 (the ecliptic in the solar-system scenarios, the plane of the sky in the
  others), at the speed that keeps two bodies alone on a circle. Before it is added the
  panel says what the two alone would do, and whether a heavier body nearby would take it
  away, as it does for a change. To gravity a pulsar and a magnetar are neutron stars: beams
  and magnetic fields are not modelled, so those differ in name only; and a quasar is its
  black hole without the gas that makes it shine.
- **Remove a body** takes one out.
- **Keep this scenario** writes the system as it is at that moment to a file, under a name.
  It is then in the *Scenario* menu under *Your own*, and `--scenario <name>` starts with it.
  A name that is taken is not written over without being asked.

After a body has been put in or taken out, the whole is brought back to rest at its centre
of mass, the step becomes the one that suits the fastest orbit there now is, and the pace
follows, as when a scenario is loaded. *Undo all changes* goes back to the scenario as it
was loaded.

Scenarios are kept as text files ending in `.stf` in the program's directory for this user:
`~/Library/Application Support/Spacetime Fabric/scenarios` on macOS,
`%APPDATA%\Spacetime Fabric\scenarios` on Windows, `~/.config/spacetime-fabric/scenarios` on
Linux (`--scenarios-dir <dir>` names another, and `--list-scenarios` lists what is there).
They can be written by hand as well, and a file anywhere can be started with
`--scenario path/to/file.stf`:

```
# Two stars like the Sun, one astronomical unit apart.
scenario = two-stars            # its key; may be left out: the name of the file
name = Two stars                # may be left out: the key
description = Two stars like the Sun going round each other in eight and a half months.
epoch = 2451545.0               # Julian date (TDB) of the start; may be left out: J2000
step = 43200                    # integration step, seconds; may be left out: suited to the fastest orbit
source = Made up.               # where the numbers come from; may be left out

[body]
key = a                         # may be left out
name = A                        # may be left out: the key
kind = star                     # ordinary, star, white-dwarf, neutron-star, black-hole or spacecraft; may be left out: ordinary
gm = 1.3271244e20               # G times the mass, m^3/s^2
radius = 6.957e8                # m: for drawing, and for telling when two bodies touch; may be left out
color = 1 0.93 0.75             # red, green and blue from 0 to 1; may be left out
position = -7.479893535e10 0 0  # m
velocity = 0 -21061 0           # m/s
figure = 6.96e8 2.2e-7          # its shape, may be left out: reference radius in m, then J2, J3, ...
pole = 0.1224 -0.0310 0.9920    # the axis of that shape: x y z, or 'earth' for the Earth's as it turns;
                                # the z axis if left out

[body]
name = B
kind = star
gm = 1.3271244e20
radius = 6.957e8
position = 7.479893535e10 0 0
velocity = 0 21061 0
```

SI units throughout; `#` starts a comment. A body with `figure` pulls as a flattened body
would, through the zonal harmonics J₂, J₃, … of its field about its axis (docs/PHYSICS.md,
section 3.2), while *Shapes of the bodies* is on; the built-in Earth and Sun have theirs
(`stf scenario earth-moon` prints them). `framed = 2` among the first lines makes the first
view take in the first two bodies only, for a system with a far companion that would shrink
the rest to a dot. A black hole's radius is that of its horizon in the coordinates the
program works in, GM/c². The bodies are taken where, and as fast as, the file
says: nothing puts them at rest at their centre of mass for you. What is wrong with a file is said with the
number of the line, and a file in the directory that cannot be read is listed greyed, with
the reason. The program writes numbers so that a file read back gives the same simulation
bit for bit.

## The lattice

> **How true is it?** This program's own illustration, not a standard picture of physics. What
> it is built on is real: in Einstein's gravity there is more space around a mass than flat
> space would have, and the tidal field that makes the lines bright is measurable. But the
> way of drawing it (pulling the nodes of a grid in towards each body) was made for this
> program, and how much "more space" there is depends on how distance from the body is
> measured. Read it as a sketch of the idea; section 9 of [PHYSICS.md](PHYSICS.md) has the
> details.

The sheet graphs the curvature of time over one plane. The lattice shows the curvature of
**space**, in all three dimensions: a grid of lines that is regular where space is flat, drawn
in towards the masses.

Around a mass there is more room than flat space has: a small cube of coordinates holds more
space by the fraction 3GM/(c²r). Each node of the lattice is drawn nearer the body, by as
much as it takes for every cell of the lattice to hold the same amount of space. For one body
that is done exactly, whatever the exaggeration (the ball of radius r around the body holds
as much space as the ball out to the node holds in flat space); several bodies draw the
lattice in one after another, which is exact where the pulls are small, as the real ones are,
and never folds the lattice over where they are exaggerated.

- **Exaggeration.** In the coordinates used here the Earth draws space in by 7 mm and the
  Sun by 2 km (another common way of measuring distance from a body gives about a third of
  that). One factor
  for all bodies is fitted to the view and shown on screen, with the pull as drawn and as it
  is; the Fabric panel scales it, down to the regular grid of flat space.
- **Field.** By default a body far outside the lattice is left out: it draws all of the
  lattice in almost alike, which shows nothing of it and hides the rest. It comes in gradually
  as the view widens to reach it. *Every body* applies all pulls; near a planet the Sun's
  then dominates.
- **Brightness.** The lines are bright where spacetime is curved most: by the size of the
  tidal field, which stretches and squeezes whatever falls freely and cannot be made to vanish
  by falling. Or, by choice, by how much clocks run slow, as the depth of the sheet. These are
  real, measurable quantities; only the (logarithmic) scale is fitted to the view.
- **Newton's gravity** has flat space: with it the lattice is a regular grid.
- **What it cannot show.** Volumes are right; the shapes of the cells are not, because no
  drawing in flat space can have all lengths of a curved space right. [PHYSICS.md](PHYSICS.md), section 9,
  says exactly what is and is not.
- **Detail.** Lines are drawn as short straight pieces between exactly placed points, and
  every other line fades out before the spacing doubles on zooming out. Tests compare the
  pixels with the same lattice computed in double precision.
