/*
 * Copyright (c) 2026 Jaydeep Saravaiya
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

/* The engine's C interface used from C: that the header is C, and that a program in C with
 * nothing but the header and the library can run a simulation, read the field and find the
 * shells. What each function returns is tested in full from C++ (test_capi*.cpp), against the
 * engine itself; this is the proof that C is enough. */

#include "stf/stf.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAILED, line %d: %s\n", __LINE__, #condition);                                                     \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (0)

static double distance(const double* a, const double* b) {
    const double x = a[0] - b[0];
    const double y = a[1] - b[1];
    const double z = a[2] - b[2];
    return sqrt(x * x + y * y + z * z);
}

int main(void) {
    const double day = 86400.0;

    CHECK(stf_api_version() == STF_API_VERSION);
    CHECK(strlen(stf_version()) > 0);
    CHECK(stf_speed_of_light() == 299792458.0);

    /* The scenarios that are built in, and one that is not. */
    CHECK(stf_scenario_count() >= 13);
    CHECK(strcmp(stf_scenario_key(0), "earth-moon") == 0);
    CHECK(stf_scenario_key(stf_scenario_count()) == NULL);
    CHECK(stf_simulation_create("nowhere") == NULL);
    CHECK(strstr(stf_last_error(), "nowhere") != NULL);

    stf_simulation* simulation = stf_simulation_create("earth-moon");
    CHECK(simulation != NULL);
    if (simulation == NULL) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    CHECK(strlen(stf_last_error()) == 0);
    CHECK(stf_body_count(simulation) == 2);
    CHECK(strcmp(stf_body_key(simulation, 0), "earth") == 0);
    CHECK(strcmp(stf_body_name(simulation, 1), "Moon") == 0);
    CHECK(stf_body_find(simulation, "moon") == 1);

    /* The effects beyond point masses: those the build has are on to begin with. */
    for (size_t i = 0; i < stf_effects_count(); ++i) {
        CHECK(stf_effect(simulation, stf_effects_key(i)) == 1);
        CHECK(strlen(stf_effects_name(i)) > 0);
    }
    CHECK(stf_effect(simulation, "magic") == -1);
    CHECK(stf_set_effect(simulation, "magic", 0) == 0);
    CHECK(stf_body_kind_of(simulation, 0) == STF_BODY_ORDINARY);
    CHECK(fabs(stf_body_gm(simulation, 0) / 3.986004355e14 - 1.0) < 1e-9);

    /* The Moon goes once round the Earth in 27.32 days, and is then about where it was. */
    double start[6];
    double velocity[6];
    CHECK(stf_state(simulation, NULL, NULL, 0) == 2); /* asks how many */
    CHECK(stf_state(simulation, start, velocity, 2) == 2);
    const double apart = distance(start, start + 3);
    CHECK(apart > 3.5e8 && apart < 4.1e8);

    const double step = stf_step_size(simulation);
    CHECK(step > 0.0);
    const int64_t steps = (int64_t)(27.32 * day / step);
    CHECK(stf_step(simulation, steps, 1) == steps);
    CHECK(stf_steps_taken(simulation) == steps);
    CHECK(fabs(stf_time(simulation) - (double)steps * step) < 1e-6 * step);
    double now[6];
    CHECK(stf_state(simulation, now, NULL, 2) == 2);
    const double moon_from_earth_then[3] = {start[3] - start[0], start[4] - start[1], start[5] - start[2]};
    const double moon_from_earth_now[3] = {now[3] - now[0], now[4] - now[1], now[5] - now[2]};
    CHECK(distance(moon_from_earth_then, moon_from_earth_now) < 0.1 * apart);

    stf_conserved conserved;
    CHECK(stf_conserved_now(simulation, &conserved) == 1);
    CHECK(fabs(conserved.energy_error) < 1e-11);

    /* Clocks on the ground run slow by seven parts in ten billion. */
    const double ground[3] = {now[0] + stf_body_radius(simulation, 0), now[1], now[2]};
    double slowing = 0.0;
    CHECK(stf_clock_slowing(simulation, ground, 1, &slowing) == 1);
    CHECK(slowing > 6.9e-10 && slowing < 7.0e-10);
    double pull[3];
    CHECK(stf_pull(simulation, ground, 1, pull) == 1);
    CHECK(pull[0] < -9.7 && pull[0] > -9.9); /* towards the Earth, at 9.8 m/s^2 */

    /* The shell on which they run slow by a tenth of that: a sphere ten Earth radii out. */
    stf_shell_grid grid;
    memset(&grid, 0, sizeof grid);
    grid.center[0] = now[0];
    grid.center[1] = now[1];
    grid.center[2] = now[2];
    grid.axis[2] = 1.0;
    grid.inner_radius = stf_body_radius(simulation, 0);
    grid.outer_radius = 30.0 * stf_body_radius(simulation, 0);
    grid.layers = 24;
    grid.parallels = 12;
    grid.meridians = 24;
    grid.to_center = 1;
    const double level = 0.1 * slowing;
    stf_shells* shells = stf_shells_find(simulation, &grid, NULL, &level, 1);
    CHECK(shells != NULL);
    CHECK(stf_shells_count(shells) == 1);
    stf_shell shell;
    CHECK(stf_shells_get(shells, 0, &shell) == 1);
    CHECK(shell.slowing == level);
    CHECK(shell.vertex_count > 100 && shell.index_count % 3 == 0 && shell.index_count >= 3 * shell.vertex_count);
    CHECK(stf_shells_vertex_count(shells) == shell.vertex_count);
    const double* corners = stf_shells_positions(shells);
    const uint32_t* indices = stf_shells_indices(shells);
    CHECK(corners != NULL && indices != NULL);
    if (corners != NULL && indices != NULL) {
        for (uint32_t corner = 0; corner < shell.vertex_count; ++corner) {
            const double away = distance(corners + 3 * corner, now);
            if (!(fabs(away / (10.0 * stf_body_radius(simulation, 0)) - 1.0) < 0.01)) { /* the Moon dents it a little */
                printf("FAILED: corner %u is %g m from the Earth\n", (unsigned)corner, away);
                ++failures;
                break;
            }
        }
        for (size_t index = 0; index < stf_shells_index_count(shells); ++index) {
            if (indices[index] >= shell.vertex_count) {
                printf("FAILED: index %u is not a corner\n", (unsigned)indices[index]);
                ++failures;
                break;
            }
        }
    }
    stf_shells_destroy(shells);

    /* The system as text, and a simulation that goes on from it. */
    char* text = stf_simulation_scenario_text(simulation);
    CHECK(text != NULL && strstr(text, "moon") != NULL);
    stf_simulation* copy = stf_simulation_create_from_text(text);
    CHECK(copy != NULL);
    if (copy != NULL) {
        double there[6];
        CHECK(stf_state(copy, there, NULL, 2) == 2);
        CHECK(distance(there + 3, now + 3) < 1e-3); /* written with every digit that matters */
        stf_simulation_destroy(copy);
    }
    stf_free(text);

    /* A spacecraft put in low orbit; then the Moon taken away. */
    stf_new_body probe;
    memset(&probe, 0, sizeof probe);
    probe.key = "probe";
    probe.name = "Probe";
    probe.radius = 2.0;
    probe.kind = STF_BODY_SPACECRAFT;
    const double height = 7.0e6;
    const double speed = sqrt(stf_body_gm(simulation, 0) / height);
    double earth_velocity[6];
    CHECK(stf_state(simulation, NULL, earth_velocity, 2) == 2);
    const double place[3] = {now[0] + height, now[1], now[2]};
    const double motion[3] = {earth_velocity[0], earth_velocity[1] + speed, earth_velocity[2]};
    CHECK(stf_add_body(simulation, &probe, place, motion) == 2);
    CHECK(stf_body_count(simulation) == 3);
    CHECK(stf_body_gm(simulation, 2) == 0.0);
    CHECK(stf_remove_body(simulation, 1) == 1);
    CHECK(stf_body_count(simulation) == 2);
    CHECK(strcmp(stf_body_key(simulation, 1), "probe") == 0);
    CHECK(stf_set_step_size(simulation, 30.0) == 1);
    CHECK(stf_step(simulation, 200, 1) == 200);
    double orbit[6];
    CHECK(stf_state(simulation, orbit, NULL, 2) == 2);
    CHECK(fabs(distance(orbit, orbit + 3) / height - 1.0) < 0.01); /* still on its circle */
    /* Time went on through the changes. (By less than 200 times 30 s: this close to the
     * Earth the engine takes shorter steps than it was told, of its own accord.) */
    CHECK(stf_steps_taken(simulation) == steps + 200);
    const double since = stf_time(simulation) - (double)steps * step;
    CHECK(since > 1000.0 && since <= 200.0 * 30.0 + 1e-6);

    /* What cannot be done is refused, with a reason. */
    CHECK(stf_step(simulation, 1, 0) == 0);
    CHECK(strlen(stf_last_error()) > 0);
    CHECK(stf_set_step_size(simulation, -1.0) == 0);
    CHECK(stf_body_name(simulation, 7) == NULL);
    CHECK(stf_body_count(NULL) == 0);
    CHECK(strstr(stf_last_error(), "null pointer") != NULL);

    stf_simulation_destroy(simulation);
    stf_simulation_destroy(NULL);
    stf_free(NULL);

    printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
