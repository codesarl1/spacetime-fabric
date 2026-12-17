#!/bin/sh
# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Download the reference state vectors in data/horizons/ from the JPL Horizons system.
#
# For each body: geometric position and velocity relative to the solar-system barycentre, in
# the ecliptic-of-J2000 frame, in km and km/s, at these instants of barycentric dynamical
# time (TDB):
#
#   JD 2451545.0    2000-Jan-01 12:00  J2000.0, the epoch of the built-in scenarios
#   JD 2451575.0    +30 days           validation
#   JD 2451910.25   +365.25 days       validation
#   JD 2455197.5    +10 Julian years   validation
#
# Bodies with moons other than the Earth are represented by the barycentre of their system
# (Horizons ids 4-9), matching the "system" GM values of the DE440 ephemeris.
#
# The files are committed to the repository, so this script is only needed to add bodies or
# epochs, or to check that JPL still returns the same numbers.
#
# Usage: tools/fetch_horizons.sh   (from the repository root; needs curl)

set -eu

OUT=data/horizons
EPOCHS="'2451545.0','2451575.0','2451910.25','2455197.5'"

fetch() {
    name=$1
    id=$2
    curl -sS -G "https://ssd.jpl.nasa.gov/api/horizons.api" \
        --max-time 120 \
        --data-urlencode "format=text" \
        --data-urlencode "COMMAND='${id}'" \
        --data-urlencode "OBJ_DATA='NO'" \
        --data-urlencode "MAKE_EPHEM='YES'" \
        --data-urlencode "EPHEM_TYPE='VECTORS'" \
        --data-urlencode "CENTER='500@0'" \
        --data-urlencode "REF_PLANE='ECLIPTIC'" \
        --data-urlencode "REF_SYSTEM='ICRF'" \
        --data-urlencode "VEC_TABLE='2'" \
        --data-urlencode "VEC_CORR='NONE'" \
        --data-urlencode "OUT_UNITS='KM-S'" \
        --data-urlencode "CSV_FORMAT='YES'" \
        --data-urlencode "VEC_LABELS='NO'" \
        --data-urlencode "TLIST_TYPE='JD'" \
        --data-urlencode "TIME_TYPE='TDB'" \
        --data-urlencode "TLIST=${EPOCHS}" \
        -o "${OUT}/${name}.txt"
    grep -q '^\$\$SOE' "${OUT}/${name}.txt" || { echo "error: no data for ${name}" >&2; exit 1; }
    echo "${name}: $(grep 'Target body name' "${OUT}/${name}.txt")"
    sleep 1
}

mkdir -p "${OUT}"
fetch sun 10
fetch mercury 199
fetch venus 299
fetch earth 399
fetch moon 301
fetch mars 4
fetch jupiter 5
fetch saturn 6
fetch uranus 7
fetch neptune 8
fetch pluto 9
# A spacecraft: the Ulysses probe, on an orbit over the Sun's poles (its trajectory after the
# end of its mission, 2009-Jun-29, is JPL's prediction).
fetch ulysses -55
