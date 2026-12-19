/*
 * Copyright (c) 2026 Jaydeep Saravaiya
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

/* Spacetime Fabric: the engine, in plain C.
 *
 * Everything the engine computes, without any of the program that displays it: bodies moving
 * under gravity (Newton's, or general relativity at first post-Newtonian order), the field
 * that the "fabric" is a picture of, and the surfaces in space on which clocks run equally
 * slow. A program that draws for itself, in any language that can call C, needs this header
 * and the library (libstf) and nothing else.
 *
 * Conventions
 *   - SI units throughout: metres, seconds, metres per second. A mass is given by its
 *     gravitational parameter GM [m^3/s^2], which is what is measured; divide by
 *     stf_gravitational_constant() for kilograms.
 *   - Positions and velocities are in the scenario's coordinates (for the solar system:
 *     barycentric, along the axes of the ecliptic of J2000). Time is in seconds since the
 *     start of the simulation; stf_julian_date() gives the date (TDB).
 *   - Arrays of vectors are x, y, z of the first, x, y, z of the second, and so on.
 *   - A function that can fail says so in what it returns (0, a null pointer, or as
 *     described) and leaves the reason, in words, for stf_last_error(). Nothing is thrown
 *     and nothing is printed.
 *   - A simulation may be used from one thread at a time. Different simulations may be used
 *     from different threads at once. stf_set_kernels() is for the whole process.
 *   - Text is UTF-8. A text that a function returns as `const char*` belongs to the library
 *     and stays valid until the simulation it came from is changed or destroyed (for
 *     stf_last_error(): until the same thread's next call). A text returned as `char*` is
 *     the caller's, to be given back with stf_free().
 */
#ifndef STF_STF_H
#define STF_STF_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) && defined(STF_SHARED)
#  if defined(STF_BUILDING)
#    define STF_API __declspec(dllexport)
#  else
#    define STF_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define STF_API __attribute__((visibility("default")))
#else
#  define STF_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------------------------
 * The library
 * ------------------------------------------------------------------------------------------- */

/* The version of this interface: raised when something in this header changes meaning. */
#define STF_API_VERSION 1

/* The version the library was built with, to compare with STF_API_VERSION. */
STF_API int stf_api_version(void);
/* The version of the program the library is part of, e.g. "0.1.0". */
STF_API const char* stf_version(void);

/* Why the call that this thread made last, and that failed, failed. Read it right after a call
 * says it failed: a call that cannot fail, or did not, may leave an older reason in place. */
STF_API const char* stf_last_error(void);

/* Gives back what a function returned as `char*`. A null pointer is ignored. */
STF_API void stf_free(char* text);

/* The constants the engine uses. */
STF_API double stf_speed_of_light(void);         /* [m/s], exact */
STF_API double stf_gravitational_constant(void); /* [m^3/(kg s^2)], CODATA 2018: for display only */
STF_API double stf_astronomical_unit(void);      /* [m], exact */

/* The implementations of the inner loops in this build ("scalar", "eigen", and with them
 * "highway" and "xsimd" where the library was built with those). They give the same results:
 * bit for bit for the field at a point, within a few units in the last place for sums. */
STF_API size_t stf_kernels_count(void);
STF_API const char* stf_kernels_name(size_t index); /* null if there is no such one */
STF_API const char* stf_kernels(void);              /* the one in use */
STF_API int stf_set_kernels(const char* name);      /* 0 if there is no such one */

/* ---------------------------------------------------------------------------------------------
 * The scenarios that are built in
 * ------------------------------------------------------------------------------------------- */

STF_API size_t stf_scenario_count(void);
/* What stf_simulation_create() takes, e.g. "sun-earth-moon". Null if there is no such one,
 * as for the three below. */
STF_API const char* stf_scenario_key(size_t index);
STF_API const char* stf_scenario_name(size_t index);  /* "Sun, Earth and Moon" */
STF_API const char* stf_scenario_group(size_t index); /* "Solar system" */
STF_API const char* stf_scenario_description(size_t index);

/* ---------------------------------------------------------------------------------------------
 * A simulation
 * ------------------------------------------------------------------------------------------- */

typedef struct stf_simulation stf_simulation;

/* A simulation of a built-in scenario, at its start. Null if there is no such scenario. */
STF_API stf_simulation* stf_simulation_create(const char* scenario_key);
/* A simulation of a scenario written as text, in the format of the program's scenario files
 * (see docs/USER_GUIDE.md: "Scenarios of your own"). Null if the text is not one, with the line and
 * the reason in stf_last_error(). */
STF_API stf_simulation* stf_simulation_create_from_text(const char* scenario_text);
/* The same, read from a file. */
STF_API stf_simulation* stf_simulation_create_from_file(const char* path);
/* Ends a simulation. A null pointer is ignored. */
STF_API void stf_simulation_destroy(stf_simulation* simulation);

/* The simulation as it is now, as the text of a scenario that starts from here:
 * stf_simulation_create_from_text() of it goes on from the same state. */
STF_API char* stf_simulation_scenario_text(const stf_simulation* simulation);
/* The same, written to a file. */
STF_API int stf_simulation_save(const stf_simulation* simulation, const char* path);

STF_API const char* stf_simulation_name(const stf_simulation* simulation);

/* --- The bodies --------------------------------------------------------------------------- */

enum stf_body_kind {
    STF_BODY_ORDINARY = 0, /* a planet, a moon: a ball of rock, ice or gas */
    STF_BODY_STAR = 1,
    STF_BODY_WHITE_DWARF = 2,
    STF_BODY_NEUTRON_STAR = 3,
    STF_BODY_BLACK_HOLE = 4, /* its radius is that of its horizon in these coordinates, GM/c^2 */
    STF_BODY_SPACECRAFT = 5  /* no mass to speak of: it moves in the others' field */
};

STF_API size_t stf_body_count(const stf_simulation* simulation);
STF_API const char* stf_body_key(const stf_simulation* simulation, size_t body);  /* "earth" */
STF_API const char* stf_body_name(const stf_simulation* simulation, size_t body); /* "Earth" */
STF_API double stf_body_gm(const stf_simulation* simulation, size_t body);        /* [m^3/s^2] */
STF_API double stf_body_radius(const stf_simulation* simulation, size_t body);    /* [m] */
/* An enum stf_body_kind; -1 if there is no such body. */
STF_API int stf_body_kind_of(const stf_simulation* simulation, size_t body);
/* The index of the body with this key; -1 if there is none. */
STF_API int stf_body_find(const stf_simulation* simulation, const char* key);

/* --- Where things are --------------------------------------------------------------------- */

/* Seconds since the simulation started. Negative after steps backwards. */
STF_API double stf_time(const stf_simulation* simulation);
/* The date now, as a Julian date in barycentric dynamical time (TDB). */
STF_API double stf_julian_date(const stf_simulation* simulation);

/* The positions [m] and the velocities [m/s] of all bodies now: three numbers for each, into
 * arrays with room for `capacity` bodies. Either array may be null. Returns the number of
 * bodies; nothing is written if `capacity` is less than that. */
STF_API size_t stf_state(const stf_simulation* simulation, double* positions, double* velocities, size_t capacity);

/* The same at a time between the latest two steps, for a picture between them: interpolated,
 * which is good for display and nothing else. 0 if `time` is not between them. */
STF_API int stf_state_between_steps(const stf_simulation* simulation, double time, double* positions,
                                    double* velocities, size_t capacity);

/* --- Moving on ---------------------------------------------------------------------------- */

/* The length of a step [s]. Steps never follow the display: a picture is made of the state
 * after a whole number of them. A step too long for the system, more than a 32nd of the time
 * in which the quickest pair of bodies changes its motion (falling together, or crossing its
 * own distance), is halved by the engine of its own accord, as often as it takes: always for
 * a step set too long, and for a while when two bodies pass close to each other (stf_time()
 * tells how much time went on). */
STF_API double stf_step_size(const stf_simulation* simulation);
STF_API int stf_set_step_size(stf_simulation* simulation, double seconds); /* more than zero */

/* Takes steps: `count` of them, forwards (direction 1) or backwards in time (-1). Returns how
 * many were taken. Fewer than asked for means that the next one could not be: because two
 * bodies have met (see stf_impact()), or because the step is far too long for the system
 * (then stf_last_error() says so). The state is that after the last step taken. */
STF_API int64_t stf_step(stf_simulation* simulation, int64_t count, int direction);

/* Steps taken since the start, forwards and backwards alike. */
STF_API int64_t stf_steps_taken(const stf_simulation* simulation);

/* Whether the simulation has stopped because two bodies touch (what a collision does is not
 * modelled). If so, and the pointers are not null: which two, when, and how far apart their
 * centres are. */
STF_API int stf_impact(const stf_simulation* simulation, size_t* first, size_t* second, double* time, double* distance);

/* Back to the start: the state at creation, or at the latest change made with the functions
 * under "Changing the system". */
STF_API void stf_reset(stf_simulation* simulation);

/* --- The law of gravity ------------------------------------------------------------------- */

enum stf_model {
    STF_NEWTON = 0,    /* the inverse-square law, for comparison */
    STF_RELATIVITY = 1 /* general relativity at first post-Newtonian order: the default */
};

STF_API int stf_model(const stf_simulation* simulation);
STF_API int stf_set_model(stf_simulation* simulation, int model);

/* The parameters beta and gamma of the post-Newtonian formalism; both 1 in general relativity. */
STF_API void stf_ppn(const stf_simulation* simulation, double* beta, double* gamma);
STF_API int stf_set_ppn(stf_simulation* simulation, double beta, double gamma);

/* --- Effects beyond point masses ---------------------------------------------------------- */

/* What the motion takes into account beyond the pull of point masses, each named by a key:
 * "figures" (the shapes of the bodies: the flattening of the Earth and the Sun). A build has
 * those the CMake option STF_EFFECTS chose; each it has is on in a new simulation. An effect
 * acts where the system has something for it to act through: the shapes where the Earth or
 * the Sun is. Switching one changes what follows, as a change of law does. */
STF_API size_t stf_effects_count(void);             /* how many this build has */
STF_API const char* stf_effects_key(size_t index);  /* null if there is no such one */
STF_API const char* stf_effects_name(size_t index); /* e.g. "Shapes of the bodies" */
/* 1 if on, 0 if off; -1 if this build has no effect of that key. */
STF_API int stf_effect(const stf_simulation* simulation, const char* key);
/* 1 if it is on and acts on the bodies of this system now, 0 if not; -1 as above. */
STF_API int stf_effect_acting(const stf_simulation* simulation, const char* key);
/* Switches an effect on (on != 0) or off: 1 if done, 0 if this build has no effect of that key. */
STF_API int stf_set_effect(stf_simulation* simulation, const char* key, int on);

/* --- What is conserved, and the clocks ---------------------------------------------------- */

typedef struct stf_conserved {
    double energy_error;           /* change of the total energy since the start, relative to its size */
    double momentum_error;         /* of the total momentum, relative to the sum of the bodies' */
    double angular_momentum_error; /* of the total angular momentum, relative */
    double barycenter_drift;       /* departure of the centre of mass from uniform motion [m] */
    double barycenter[3];          /* the centre of mass now [m] */
    double barycenter_velocity[3]; /* [m/s] */
} stf_conserved;

STF_API int stf_conserved_now(const stf_simulation* simulation, stf_conserved* out);

/* For each body, the fraction by which its own clock runs slow against coordinate time now,
 * (v^2/2 + the others' GM/r) / c^2, and the time [s] it has lost that way since the start
 * (through changes to the system too: a body put in starts at nothing).
 * Either array may be null. Returns the number of bodies, as stf_state() does. */
STF_API size_t stf_clocks(const stf_simulation* simulation, double* rates, double* lags, size_t capacity);

/* --- Changing the system ------------------------------------------------------------------ */

/* Each of these changes the system as it is now and goes on from there. What is conserved is
 * counted from the change, and stf_reset() returns to it. */

/* Puts a body somewhere else, moving otherwise. Either may be null: left as it is. */
STF_API int stf_set_body_state(stf_simulation* simulation, size_t body, const double position[3],
                               const double velocity[3]);
/* Gives a body another mass. A black hole's radius changes with it. */
STF_API int stf_set_body_gm(stf_simulation* simulation, size_t body, double gm);

typedef struct stf_new_body {
    const char* key; /* made to differ from the others' and from "barycentre", "barycenter" and
                        "every", and to read back from text: on one line, without '#' */
    const char* name;
    double gm;      /* [m^3/s^2]; 0 for a spacecraft or any other test particle */
    double radius;  /* [m]; for a black hole, 0 means its horizon's */
    int kind;       /* enum stf_body_kind */
    float color[3]; /* red, green, blue from 0 to 1: what the program draws it in */
} stf_new_body;

/* Adds a body. Returns its index, or -1. */
STF_API int stf_add_body(stf_simulation* simulation, const stf_new_body* body, const double position[3],
                         const double velocity[3]);
/* Takes a body out. The indices of those after it go down by one. */
STF_API int stf_remove_body(stf_simulation* simulation, size_t body);

/* ---------------------------------------------------------------------------------------------
 * The field: what the fabric is a picture of
 * ------------------------------------------------------------------------------------------- */

/* The fraction by which a clock at rest at each of `count` points runs slow because of the
 * bodies as they are now: the sum of GM / (c^2 r) over them. This is the depth of the sheet
 * and the quantity the shells are surfaces of. Inside a body it is that of a ball of even
 * density, so that it can be drawn; that is not a model of its interior. */
STF_API int stf_clock_slowing(const stf_simulation* simulation, const double* points, size_t count, double* slowing);

/* The pull at each point [m/s^2], by Newton's law: three numbers for each. */
STF_API int stf_pull(const stf_simulation* simulation, const double* points, size_t count, double* pull);

/* The tide at each point [1/s^2]: six numbers for each, xx, xy, xz, yy, yz, zz of the
 * symmetric matrix E. Something at a small offset d from a freely falling particle is pulled
 * away from it by -E d: this is how the pull changes from place to place, and it is
 * spacetime's curvature there. */
STF_API int stf_tide(const stf_simulation* simulation, const double* points, size_t count, double* tide);

/* How far the node of a lattice at each point is to be drawn from where it is in flat space
 * [m]: three numbers for each. Around a mass there is more room than Euclid allows, by the
 * fraction 3 gamma w / c^2 of each volume (w the potential, gamma 1 in general relativity:
 * the simulation's own is used). Moved by this much, the nodes of a regular grid stand
 * closer together near masses by that much, `exaggeration` times over: 1 is what is real,
 * parts in a hundred million. Nothing less than zero. (Each node is moved towards every
 * body by 1.5 gamma GM / c^2 at any distance, 2.2 km for the Sun: it is the difference from
 * node to node that shows.) */
STF_API int stf_lattice_displacement(const stf_simulation* simulation, const double* points, size_t count,
                                     double exaggeration, double* displacement);

/* What one who falls with a body does not notice of the others: the value of their field
 * where the body is and how it changes from there, evenly. Taken off the field
 * (stf_shells_find() does, given this) what is left is the body's own field and the others'
 * tide. */
typedef struct stf_trend {
    double about[3];    /* [m] */
    double value;       /* of the slowing there */
    double gradient[3]; /* [1/m] */
} stf_trend;

STF_API int stf_trend_at_body(const stf_simulation* simulation, size_t body, stf_trend* out);

/* ---------------------------------------------------------------------------------------------
 * The shells: surfaces in space on which clocks run equally slow
 * ------------------------------------------------------------------------------------------- */

/* Where the surfaces are looked for: between two spheres around a point, on a grid of
 * `layers` spheres whose spacing grows with their size, cut into cells by `parallels` circles
 * from pole to pole and `meridians` half-circles around the axis. More cells make more and
 * smaller triangles; every corner of every triangle is on its surface to rounding error
 * whatever their number. */
typedef struct stf_shell_grid {
    double center[3];    /* [m] */
    double axis[3];      /* the poles of the grid are on it: a direction, of any length but 0 */
    double inner_radius; /* [m], more than 0 */
    double outer_radius; /* [m], more than the inner */
    uint32_t layers;     /* at least 1; 48 is a good start */
    uint32_t parallels;  /* at least 2; 24 */
    uint32_t meridians;  /* at least 3; 48. All three multiplied: at most 2^24 */
    int to_center;       /* not 0: surfaces inside the innermost sphere are closed too */
} stf_shell_grid;

typedef struct stf_shells stf_shells;

/* One surface: its corners and its triangles within the arrays of all of them. */
typedef struct stf_shell {
    double slowing; /* the level it is the surface of */
    uint32_t first_vertex;
    uint32_t vertex_count;
    uint32_t first_index;
    uint32_t index_count; /* three for each triangle */
} stf_shell;

/* The surfaces on which the slowing of clocks has each of `count` values, within the grid.
 * `trend` may be null: the whole field. Null if something asked for cannot be. */
STF_API stf_shells* stf_shells_find(const stf_simulation* simulation, const stf_shell_grid* grid,
                                    const stf_trend* trend, const double* levels, size_t count);
STF_API void stf_shells_destroy(stf_shells* shells);

STF_API size_t stf_shells_count(const stf_shells* shells); /* one for each level, in the order asked */
STF_API int stf_shells_get(const stf_shells* shells, size_t index, stf_shell* out);
STF_API size_t stf_shells_vertex_count(const stf_shells* shells);
STF_API const double* stf_shells_positions(const stf_shells* shells); /* [m], three for each corner */
/* Unit vectors pointing to where clocks run less slow. */
STF_API const double* stf_shells_normals(const stf_shells* shells);
STF_API size_t stf_shells_index_count(const stf_shells* shells);
STF_API const uint32_t* stf_shells_indices(const stf_shells* shells); /* three corners for each triangle */

/* Round values between two slowings, at most `most` of them, as the program chooses them:
 * 1, 1.5, 2, 3, 5 and 7 times powers of ten, fewer to the decade if those are too many, and
 * evenly spaced where the two are less than a factor of three apart. Returns how many there
 * are, and writes them, rising, if `capacity` is that many or more. */
STF_API size_t stf_round_levels(double lowest, double highest, size_t most, double* levels, size_t capacity);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* STF_STF_H */
