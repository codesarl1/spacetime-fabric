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

# fetch NAME ID [DIRECTORY [EPOCHS]]
fetch() {
    name=$1
    id=$2
    out=${3:-${OUT}}
    epochs=${4:-${EPOCHS}}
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
        --data-urlencode "TLIST=${epochs}" \
        -o "${out}/${name}.txt"
    grep -q '^\$\$SOE' "${out}/${name}.txt" || { echo "error: no data for ${name}" >&2; exit 1; }
    echo "${name}: $(grep 'Target body name' "${out}/${name}.txt")"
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

# The missions: each spacecraft at the start of its scenario and at the instants its course is
# checked at, and the Sun, the planets, the Moon and Pluto at each start (in missions/). Every
# start comes after the last burn of the engines before what the scenario shows, since the
# simulation fires none.
MISSIONS="'2441987.5','2443905.5','2444786.5','2447892.5','2451405.5','2456566.5','2456823.5','2457188.5','2457572.5','2458709.75','2459900.5','2460157.75','2460615.5'"
mkdir -p "${OUT}/missions"
for body in "sun 10" "mercury 199" "venus 299" "earth 399" "moon 301" "mars 4" "jupiter 5" "saturn 6" \
            "uranus 7" "neptune 8" "pluto 9"; do
    set -- ${body}
    fetch "$1" "$2" "${OUT}/missions" "${MISSIONS}"
done
fetch voyager-1 -31 "${OUT}" "'2443905.5','2443964.5','2447892.5','2451545.0','2461041.5'"
fetch voyager-2 -32 "${OUT}" "'2444786.5','2444878.5','2447892.5','2451545.0','2461041.5'"
fetch pioneer-10 -23 "${OUT}" "'2441987.5','2442062.5'"
fetch new-horizons -98 "${OUT}" "'2457188.5','2457249.5'"
fetch cassini -82 "${OUT}" "'2451405.5','2451436.5'"
fetch juno -61 "${OUT}" "'2456566.5','2456611.5'"
fetch parker-solar-probe -96 "${OUT}" "'2460615.5','2460690.5'"
fetch mangalyaan -3 "${OUT}" "'2456823.5','2456923.5'"
fetch chandrayaan-1 -86 "${OUT}" "'2457572.5','2457579.5'"
fetch chandrayaan-2 -152 "${OUT}" "'2458709.75','2458715.625'"
fetch chandrayaan-3 -158 "${OUT}" "'2460157.75','2460162.0'"
fetch artemis-1 -1023 "${OUT}" "'2459900.5','2459905.0'"
