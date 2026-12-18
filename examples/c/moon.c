/*
 * Copyright (c) 2026 Jaydeep Saravaiya
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

/* The engine of Spacetime Fabric from C: the Moon's distance from the Earth, day by day for
 * a month, by general relativity and by Newton's law.
 *
 * Needs the header include/stf/stf.h and the library: see examples/CMakeLists.txt, or
 *
 *     cc moon.c -I<prefix>/include -L<prefix>/lib -lstf -lm -o moon
 */
#include <stf/stf.h>

#include <math.h>
#include <stdio.h>

static double moon_distance(const stf_simulation* simulation) {
    double position[6];
    stf_state(simulation, position, NULL, 2);
    const double x = position[3] - position[0];
    const double y = position[4] - position[1];
    const double z = position[5] - position[2];
    return sqrt(x * x + y * y + z * z);
}

int main(void) {
    stf_simulation* einstein = stf_simulation_create("earth-moon");
    stf_simulation* newton = stf_simulation_create("earth-moon");
    if (einstein == NULL || newton == NULL || !stf_set_model(newton, STF_NEWTON)) {
        fprintf(stderr, "error: %s\n", stf_last_error());
        return 1;
    }

    const double day = 86400.0;
    printf("%s, in steps of %g s\n", stf_simulation_name(einstein), stf_step_size(einstein));
    printf("day  distance [km]   Newton's is off by [m]\n");
    for (int days = 0; days <= 28; days += 4) {
        while (stf_time(einstein) < days * day) {
            if (stf_step(einstein, 1, 1) != 1 || stf_step(newton, 1, 1) != 1) {
                fprintf(stderr, "error: %s\n", stf_last_error());
                return 1;
            }
        }
        const double distance = moon_distance(einstein);
        printf("%3d  %13.3f   %+.3f\n", days, distance / 1e3, moon_distance(newton) - distance);
    }

    /* With point masses alone the energy changes by its rounding. With the shapes of the bodies
       (on unless the build leaves them out) it changes by about 1e-13 a month: the Earth's axis
       moves (precession and nutation), and with it the energy of the pull of its bulge. */
    stf_conserved conserved;
    stf_conserved_now(einstein, &conserved);
    printf("the energy changed by %.1e of its size\n", conserved.energy_error);

    stf_simulation_destroy(newton);
    stf_simulation_destroy(einstein);
    return 0;
}
