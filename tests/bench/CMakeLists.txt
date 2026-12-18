# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# stf_bench: every kernel set of this build timed side by side. Run it from an optimised build
# (the headless-release or release preset); its results are recorded in docs/BENCHMARKS.md.
add_executable(stf_bench stf_bench.cpp)
target_link_libraries(stf_bench PRIVATE
    stf::core
    stf::dynamics
    stf::kernels
    stf::scenario
    Eigen3::Eigen)
stf_configure_target(stf_bench)

# A short run as a test: every kernel set of the build is there, gives the reference's results
# on the benchmark's inputs (the program fails otherwise) and gets its column.
set(_columns "scalar \\| eigen \\|")
if(STF_ENABLE_HIGHWAY)
    string(APPEND _columns " highway \\|")
endif()
if(STF_ENABLE_XSIMD)
    string(APPEND _columns " xsimd \\|")
endif()
add_test(NAME bench.runs_every_kernel_set COMMAND stf_bench --quick)
set_tests_properties(bench.runs_every_kernel_set PROPERTIES
    FAIL_REGULAR_EXPRESSION "DISAGREEMENT"
    PASS_REGULAR_EXPRESSION "\\| Bodies \\| ${_columns}\n.*\\| Points \\| ${_columns}\n.*\\| Scenario \\| ${_columns}\n.*earth-moon \\(2 bodies\\)")

add_test(NAME bench.rejects_unknown_options COMMAND stf_bench --faster)
set_tests_properties(bench.rejects_unknown_options PROPERTIES
    PASS_REGULAR_EXPRESSION "unknown option '--faster'.*Usage: stf_bench")

# stf_render_bench: every rendering library of this build timed side by side on the
# application's pictures. Run it from the release preset; its results are recorded in
# docs/RENDERERS.md.
if(TARGET stf_renderers)
    add_executable(stf_render_bench stf_render_bench.cpp)
    target_link_libraries(stf_render_bench PRIVATE
        stf::core
        stf::gfx
        stf::renderers
        stf::scenario
        stf::sim
        stf::spacetime
        stf::view)
    stf_configure_target(stf_render_bench)
    stf_place_dawn_runtime(stf_render_bench)

    # A short run as a test: every library of the build draws every picture, the pictures are
    # the same (the program fails otherwise) and each library gets its columns.
    set(_columns "")
    foreach(_renderer IN LISTS STF_RENDERER_LIST)
        string(APPEND _columns " ${_renderer}: handing over \\| ${_renderer}: drawn \\|")
    endforeach()
    add_test(NAME bench.times_every_renderer COMMAND stf_render_bench --quick --size 320x200)
    set_tests_properties(bench.times_every_renderer PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "DISAGREEMENT;error:"
        PASS_REGULAR_EXPRESSION "\\| Picture \\|${_columns}.*Solar system in the lattice, whole field \\| [0-9.]+ ms.*Solar system in shells, whole field \\| [0-9.]+ ms.*\\| Picture \\| Put together in \\|.*Earth and Moon, no fabric \\| [0-9.]+ ms.*Solar system in shells, whole field \\| [0-9.]+ ms")

    # The same with the flat grid that the application draws with its sheets.
    add_test(NAME bench.times_every_renderer_with_the_flat_grid COMMAND stf_render_bench --quick --size 320x200 --flat-grid)
    set_tests_properties(bench.times_every_renderer_with_the_flat_grid PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "DISAGREEMENT;error:"
        PASS_REGULAR_EXPRESSION "Sheets with their flat grid\\..*\\| Picture \\|${_columns}.*Solar system on the sheet, whole field \\| [0-9.]+ ms")

    add_test(NAME bench.render_bench_rejects_unknown_options COMMAND stf_render_bench --faster)
    set_tests_properties(bench.render_bench_rejects_unknown_options PROPERTIES
        PASS_REGULAR_EXPRESSION "unknown option '--faster'.*Usage: stf_render_bench")
    add_test(NAME bench.render_bench_rejects_a_bad_size COMMAND stf_render_bench --size 1440)
    set_tests_properties(bench.render_bench_rejects_a_bad_size PROPERTIES
        PASS_REGULAR_EXPRESSION "--size needs a width and a height, like 1440x900[;] got '1440'")
endif()
