#!/usr/bin/env python3
# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

"""The engine of Spacetime Fabric from Python, through its C interface (include/stf/stf.h).

    python3 shells.py <path to libstf.dylib, libstf.so or stf.dll>

Runs the Earth and the Moon for a month, then finds the surface around the Earth on which
clocks run slow by one part in ten billion. Needs nothing but Python's own ctypes.
"""
import ctypes
import math
import sys


def load(path):
    stf = ctypes.CDLL(path)
    c = ctypes
    simulation = c.c_void_p
    shells = c.c_void_p
    doubles = c.POINTER(c.c_double)

    class Grid(c.Structure):
        _fields_ = [("center", c.c_double * 3), ("axis", c.c_double * 3), ("inner_radius", c.c_double),
                    ("outer_radius", c.c_double), ("layers", c.c_uint32), ("parallels", c.c_uint32),
                    ("meridians", c.c_uint32), ("to_center", c.c_int)]

    class Shell(c.Structure):
        _fields_ = [("slowing", c.c_double), ("first_vertex", c.c_uint32), ("vertex_count", c.c_uint32),
                    ("first_index", c.c_uint32), ("index_count", c.c_uint32)]

    # What each function takes and gives: ctypes assumes int otherwise, which cuts pointers
    # and doubles short.
    for name, result, arguments in [
        ("stf_api_version", c.c_int, []),
        ("stf_last_error", c.c_char_p, []),
        ("stf_simulation_create", simulation, [c.c_char_p]),
        ("stf_simulation_destroy", None, [simulation]),
        ("stf_simulation_name", c.c_char_p, [simulation]),
        ("stf_body_count", c.c_size_t, [simulation]),
        ("stf_body_name", c.c_char_p, [simulation, c.c_size_t]),
        ("stf_body_radius", c.c_double, [simulation, c.c_size_t]),
        ("stf_step_size", c.c_double, [simulation]),
        ("stf_step", c.c_int64, [simulation, c.c_int64, c.c_int]),
        ("stf_time", c.c_double, [simulation]),
        ("stf_state", c.c_size_t, [simulation, doubles, doubles, c.c_size_t]),
        ("stf_shells_find", shells, [simulation, c.POINTER(Grid), c.c_void_p, doubles, c.c_size_t]),
        ("stf_shells_destroy", None, [shells]),
        ("stf_shells_get", c.c_int, [shells, c.c_size_t, c.POINTER(Shell)]),
        ("stf_shells_positions", doubles, [shells]),
    ]:
        function = getattr(stf, name)
        function.restype = result
        function.argtypes = arguments
    return stf, Grid, Shell


def spaced(number):
    """An integer with spaces between its thousands: 384 400."""
    return f"{number:,.0f}".replace(",", " ")


def main(path):
    stf, Grid, Shell = load(path)
    if stf.stf_api_version() != 1:
        sys.exit(f"this example was written for version 1 of the interface; the library has {stf.stf_api_version()}")

    simulation = stf.stf_simulation_create(b"earth-moon")
    if not simulation:
        sys.exit(stf.stf_last_error().decode())
    count = stf.stf_body_count(simulation)
    print(f"{stf.stf_simulation_name(simulation).decode()}: {count} bodies")

    day = 86400.0
    steps = round(27.3 * day / stf.stf_step_size(simulation))
    if stf.stf_step(simulation, steps, 1) != steps:
        sys.exit(stf.stf_last_error().decode())

    positions = (ctypes.c_double * (3 * count))()
    stf.stf_state(simulation, positions, None, count)
    earth, moon = positions[0:3], positions[3:6]
    print(f"after {stf.stf_time(simulation) / day:.1f} d the {stf.stf_body_name(simulation, 1).decode()} is "
          f"{spaced(math.dist(earth, moon) / 1e3)} km from the {stf.stf_body_name(simulation, 0).decode()}")

    radius = stf.stf_body_radius(simulation, 0)
    grid = Grid(center=tuple(earth), axis=(0.0, 0.0, 1.0), inner_radius=radius, outer_radius=30.0 * radius,
                layers=32, parallels=16, meridians=32, to_center=1)
    level = (ctypes.c_double * 1)(1.0e-10)
    found = stf.stf_shells_find(simulation, ctypes.byref(grid), None, level, 1)
    if not found:
        sys.exit(stf.stf_last_error().decode())
    shell = Shell()
    stf.stf_shells_get(found, 0, ctypes.byref(shell))
    corners = stf.stf_shells_positions(found)
    away = [math.dist(corners[3 * i:3 * i + 3], earth) for i in range(shell.vertex_count)]
    print(f"shell of {shell.slowing:.1e}: {shell.vertex_count} corners, all between "
          f"{spaced(min(away) / 1e3)} and {spaced(max(away) / 1e3)} km from the Earth")

    stf.stf_shells_destroy(found)
    stf.stf_simulation_destroy(simulation)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
