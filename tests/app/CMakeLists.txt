# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# Tests that run the application executable.
#
# Those labelled "gpu" need a GPU (or CPU) adapter and a display, so they are excluded from the
# default test presets and run with: ctest --preset dev-gpu

add_test(NAME app.prints_version COMMAND spacetime_fabric --version)
set_tests_properties(app.prints_version PROPERTIES
    PASS_REGULAR_EXPRESSION "^spacetime_fabric [0-9]+\\.[0-9]+\\.[0-9]+\nCopyright \\(c\\) 2026 Jaydeep Saravaiya\\. Mozilla Public License 2\\.0[^\n]*\nWritten with Claude, an AI model by Anthropic\\. Credits and licences: --credits\n")

add_test(NAME app.prints_credits COMMAND spacetime_fabric --credits)
set_tests_properties(app.prints_credits PROPERTIES
    PASS_REGULAR_EXPRESSION "^# Credits\n.*Claude, an AI model made by Anthropic.*THIRD-PARTY SOFTWARE NOTICES\n.*Dear ImGui .*SPACETIME FABRIC'S OWN LICENCE")

add_test(NAME app.prints_help COMMAND spacetime_fabric --help)
set_tests_properties(app.prints_help PROPERTIES
    PASS_REGULAR_EXPRESSION "--scenario.*--time-warp.*--list-gpu.*--gpu-api.*--no-vsync.*--frame-limit.*--shader-math.*exact.*geometry.*fast.*--fast-shader-math.*--shader-cache.*--no-shader-cache.*--clear-shader-cache.*--preferences.*--frames.*--screenshot")

add_test(NAME app.help_names_the_view_options COMMAND spacetime_fabric --help)
set_tests_properties(app.help_names_the_view_options PROPERTIES
    PASS_REGULAR_EXPRESSION "--zoom.*--pitch.*--look-from.*oblique.*above.*side.*isometric.*--orthographic.*--pan.*--fabric.*log.*linear.*shells.*lattice.*off.*--cut-shells.*--field.*local.*whole.*--lattice-color.*curvature.*slowing.*--no-flat-grid")

add_test(NAME app.help_names_the_other_switches COMMAND spacetime_fabric --help)
set_tests_properties(app.help_names_the_other_switches PROPERTIES
    PASS_REGULAR_EXPRESSION "--panel.*diagnostics.*--simd.*scalar.*--list-simd.*--renderer.*dawn.*bgfx.*--renew-renderer.*--switch-renderer")

# The kernel sets of the build, each with the instructions it uses here; the one STF_SIMD chose
# is marked.
set(_kernel_sets "Kernels +Instructions\nscalar +as the compiler chooses[^\n]*\neigen +[^\n]+\n")
if(STF_ENABLE_HIGHWAY)
    string(APPEND _kernel_sets "highway +[^\n]+\n")
endif()
if(STF_ENABLE_XSIMD)
    string(APPEND _kernel_sets "xsimd +[^\n]+\n")
endif()
add_test(NAME app.lists_kernel_sets COMMAND spacetime_fabric --list-simd)
set_tests_properties(app.lists_kernel_sets PROPERTIES PASS_REGULAR_EXPRESSION "^${_kernel_sets}$")
add_test(NAME app.marks_the_default_kernel_set COMMAND spacetime_fabric --list-simd)
set_tests_properties(app.marks_the_default_kernel_set PROPERTIES
    PASS_REGULAR_EXPRESSION "\n${STF_SIMD} +[^\n]+  \\(default\\)\n"
    FAIL_REGULAR_EXPRESSION "default.*default")

# The typefaces of the build (STF_FONTS), the first marked as the one used unless another is
# asked for; and Dear ImGui's own, which is always there.
set(_typefaces "Typeface +Name\n")
foreach(_font IN LISTS STF_FONT_LIST)
    string(APPEND _typefaces "${_font} +[^\n]+\n")
endforeach()
string(APPEND _typefaces "classic +[^\n]+\n")
add_test(NAME app.lists_typefaces COMMAND spacetime_fabric --list-fonts)
set_tests_properties(app.lists_typefaces PROPERTIES PASS_REGULAR_EXPRESSION "^${_typefaces}$")
add_test(NAME app.marks_the_default_typeface COMMAND spacetime_fabric --list-fonts)
set_tests_properties(app.marks_the_default_typeface PROPERTIES
    PASS_REGULAR_EXPRESSION "^Typeface +Name\n[a-z0-9]+ +[^\n]+  \\(default\\)\n"
    FAIL_REGULAR_EXPRESSION "default.*default")
add_test(NAME app.help_names_the_typeface_options COMMAND spacetime_fabric --help)
set_tests_properties(app.help_names_the_typeface_options PROPERTIES PASS_REGULAR_EXPRESSION "--font.*--list-fonts")

add_test(NAME app.help_names_the_explaining_options COMMAND spacetime_fabric --help)
set_tests_properties(app.help_names_the_explaining_options PROPERTIES
    PASS_REGULAR_EXPRESSION "--panel.*cross-section, guide or.*what-if.*--what-if <body>,<from>,<speed>.*--cut.*--guide.*1 to 6")

add_test(NAME app.lists_scenarios COMMAND spacetime_fabric --list-scenarios)
set_tests_properties(app.lists_scenarios PROPERTIES
    PASS_REGULAR_EXPRESSION "^Solar system\n +earth-moon +Earth and Moon +\\(default\\).*sun-earth-moon.*solar-system.*\n +ulysses +Ulysses over the Sun's poles\n.*\n\nStars, pulsars and black holes\n +sgr-a-star.*double-pulsar.*oj-287")

# What is wrong on the command line is said, with the usage text, and nothing is opened.
# Each is asked for as a run of one frame, so that a command line which is wrongly accepted
# ends at once, failing for not having said what is wrong, instead of waiting in a window
# for someone to close it.
# The program must also end with status 2: tests/cli/expect.cmake holds it to both.
function(stf_app_rejects name expected)
    list(JOIN ARGN "|" _arguments)
    add_test(NAME app.rejects_${name}
        COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:spacetime_fabric>" "-DARGUMENTS=--frames|1|${_arguments}"
                "-DSTATUS=2" "-DERRORS=${expected}" -P "${PROJECT_SOURCE_DIR}/tests/cli/expect.cmake")
    set_tests_properties(app.rejects_${name} PROPERTIES PASS_REGULAR_EXPRESSION "as expected" TIMEOUT 120)
endfunction()
stf_app_rejects(unknown_option "unknown option '--no-such-option'" --no-such-option)
stf_app_rejects(unknown_gpu_api "unknown GPU API 'abacus'" --gpu-api=abacus)
stf_app_rejects(unknown_typeface "--font needs one of .*classic[;] got 'comic'" --font comic)
stf_app_rejects(bad_frame_count "--frames needs a positive integer, got '0'" --frames=0)
stf_app_rejects(frame_count_as_next_argument "--frames needs a positive integer, got 'many'" --frames many)
stf_app_rejects(frame_limit_too_high "--frame-limit needs a whole number of pictures a second from 0 .no limit. to 1000, got '1001'" --frame-limit 1001)
stf_app_rejects(frame_limit_not_a_number "--frame-limit needs a whole number [^\n]*, got 'sixty'" --frame-limit=sixty)
stf_app_rejects(missing_value "--scenario needs a value" --scenario)
stf_app_rejects(empty_value "--screenshot needs a file name" --screenshot=)
stf_app_rejects(bad_time_warp "--time-warp needs a number, got 'fast'" --time-warp fast)
stf_app_rejects(bad_body_scale "--body-scale needs a positive number, got '-3'" --body-scale=-3)
stf_app_rejects(bad_run_time "--run-for needs a positive number of seconds, got '0'" --run-for 0)
stf_app_rejects(run_time_that_never_ends "--run-for needs a positive number of seconds, got 'nan'" --run-for nan)
stf_app_rejects(infinite_time_warp "--time-warp needs a number, got 'inf'" --time-warp=inf)
stf_app_rejects(time_warp_too_large_for_a_number "--time-warp needs a number, got '1e999'" --time-warp 1e999)
stf_app_rejects(infinite_zoom "--zoom needs a positive number, got 'inf'" --zoom inf)
stf_app_rejects(pitch_that_is_no_number "--pitch needs a number of degrees from -90 to 90, got 'nan'" --pitch=nan)
stf_app_rejects(pan_that_is_no_number "--pan needs two numbers as x,y, got 'nan,0'" --pan nan,0)
stf_app_rejects(body_scale_that_is_no_number "--body-scale needs a positive number, got 'nan'" --body-scale nan)
stf_app_rejects(bad_zoom "--zoom needs a positive number, got '0'" --zoom 0)
stf_app_rejects(bad_pitch "--pitch needs a number of degrees from -90 to 90, got '91'" --pitch=91)
stf_app_rejects(bad_outlook "--look-from needs oblique, above, side or isometric, got 'below'" --look-from below)
stf_app_rejects(bad_pan "--pan needs two numbers as x,y, got '0.5'" --pan 0.5)
stf_app_rejects(pan_that_is_not_numbers "--pan needs two numbers as x,y, got 'left,up'" --pan=left,up)
stf_app_rejects(bad_fabric "--fabric needs off, log, linear, shells or lattice, got 'wavy'" --fabric wavy)
stf_app_rejects(bad_lattice_color "--lattice-color needs curvature or slowing, got 'red'" --lattice-color=red)
stf_app_rejects(bad_field "--field needs local or whole, got 'everything'" --field=everything)
stf_app_rejects(unknown_panel "--panel needs the name of a panel, got 'cockpit'" --panel cockpit)
stf_app_rejects(bad_guide_step "--guide needs a step from 1 to 6, got '7'" --guide 7)
stf_app_rejects(guide_step_that_is_not_a_number "--guide needs a step from 1 to 6, got 'first'" --guide=first)
set(_what_if_needs "--what-if needs two different bodies and up to three factors, as body,from,speed\\[,distance\\[,mass\\]\\][;] got")
stf_app_rejects(what_if_without_a_factor "${_what_if_needs} 'moon,earth'" --what-if moon,earth)
stf_app_rejects(what_if_of_one_body "${_what_if_needs} 'moon,moon,2'" --what-if moon,moon,2)
stf_app_rejects(what_if_with_a_name_missing "${_what_if_needs} ',earth,2'" --what-if=,earth,2)
stf_app_rejects(what_if_factor_that_is_not_a_number "${_what_if_needs} 'moon,earth,fast'" --what-if moon,earth,fast)
stf_app_rejects(what_if_at_no_distance "${_what_if_needs} 'moon,earth,1,0'" --what-if moon,earth,1,0)
stf_app_rejects(what_if_with_negative_mass "${_what_if_needs} 'moon,earth,1,1,-2'" --what-if=moon,earth,1,1,-2)
stf_app_rejects(what_if_with_too_much "${_what_if_needs} 'moon,earth,1,1,1,1'" --what-if moon,earth,1,1,1,1)
stf_app_rejects(what_if_of_an_unknown_body "scenario 'earth-moon' has no body 'mars'" --scenario earth-moon --what-if mars,earth,2)
stf_app_rejects(what_if_from_an_unknown_body "scenario 'earth-moon' has no body 'sun'" --scenario earth-moon --what-if moon,sun,2)
stf_app_rejects(cut_through_one_body "--cut needs two or three bodies as a,b or a,b,c, got 'earth'" --cut earth)
stf_app_rejects(cut_with_a_name_missing "--cut needs two or three bodies as a,b or a,b,c, got 'earth,'" --cut=earth,)
stf_app_rejects(cut_through_four_bodies "--cut needs two or three bodies as a,b or a,b,c, got 'a,b,c,d'" --cut a,b,c,d)
stf_app_rejects(cut_through_an_unknown_body "scenario 'earth-moon' has no body 'mars'" --scenario earth-moon --cut earth,mars)
stf_app_rejects(unknown_kernels "--simd needs one of scalar, eigen.*[;] got 'abacus'" --simd=abacus)
# A kernel set that the build switches left out is not there to be chosen.
if(NOT STF_ENABLE_HIGHWAY)
    stf_app_rejects(kernels_not_built "--simd needs one of scalar, eigen[^h]*[;] got 'highway'" --simd=highway)
endif()
if(NOT STF_ENABLE_XSIMD)
    stf_app_rejects(xsimd_kernels_not_built "--simd needs one of scalar, eigen[^x]*[;] got 'xsimd'" --simd=xsimd)
endif()
stf_app_rejects(bad_renewal "--renew-renderer needs a positive integer, got '0'" --renew-renderer 0)
stf_app_rejects(bad_switch "--switch-renderer needs a positive integer, got 'soon'" --switch-renderer=soon)
# The rendering libraries of the build are named, in its order, and only they can be chosen.
list(JOIN STF_RENDERER_LIST ", " _renderers)
stf_app_rejects(unknown_renderer "--renderer needs one of ${_renderers}[;] got 'abacus'" --renderer abacus)
foreach(_renderer IN ITEMS dawn bgfx)
    if(NOT _renderer IN_LIST STF_RENDERER_LIST)
        stf_app_rejects(${_renderer}_not_built "--renderer needs one of ${_renderers}[;] got '${_renderer}'"
            --renderer=${_renderer})
    endif()
endforeach()
stf_app_rejects(unknown_scenario "unknown scenario 'flat-earth'.*--list-scenarios" --scenario flat-earth)
stf_app_rejects(unknown_focus "scenario 'earth-moon' has no body 'jupiter'" --scenario earth-moon --focus jupiter)
stf_app_rejects(unknown_trail_color "--trail-color needs a quantity" --trail-color colour)
stf_app_rejects(trail_color_with_too_much "--trail-color needs a quantity" --trail-color speed,earth,moon,sun)
stf_app_rejects(trail_color_from_an_unknown_body "scenario 'earth-moon' has no body 'mars'"
    --scenario earth-moon --trail-color speed,mars)
stf_app_rejects(trail_color_of_an_unknown_body "scenario 'earth-moon' has no body 'barycentre'"
    --scenario earth-moon --trail-color speed,earth,barycentre)

# Scenarios of the user's own are files: found in their directory, where each is known by the
# name of its file, or given by their path. What is wrong with one is said with its line.
set(_own "${CMAKE_CURRENT_SOURCE_DIR}/scenarios")
add_test(NAME app.lists_the_users_scenarios COMMAND spacetime_fabric --list-scenarios --scenarios-dir "${_own}")
set_tests_properties(app.lists_the_users_scenarios PROPERTIES
    PASS_REGULAR_EXPRESSION "oj-287[^\n]*\n[^\n]*\n\nYour own, in [^\n]*scenarios\n +broken +cannot be used: [^\n]*broken\\.stf: line 3: gm needs a number that is not negative, got 'heavy'\n +two-stars +Two stars\n +Two stars like the Sun, one astronomical unit apart\\.\n$")
add_test(NAME app.lists_no_scenarios_of_the_users_where_there_are_none
    COMMAND spacetime_fabric --list-scenarios "--scenarios-dir=${CMAKE_CURRENT_BINARY_DIR}/no-such-directory")
set_tests_properties(app.lists_no_scenarios_of_the_users_where_there_are_none PROPERTIES
    PASS_REGULAR_EXPRESSION "\n\nYour own, in [^\n]*no-such-directory\n +\\(none yet[^\n]*\n$")
add_test(NAME app.clears_no_shaders_where_none_are_kept
    COMMAND spacetime_fabric --clear-shader-cache "--shader-cache=${CMAKE_CURRENT_BINARY_DIR}/no-such-directory")
set_tests_properties(app.clears_no_shaders_where_none_are_kept PROPERTIES
    PASS_REGULAR_EXPRESSION "^Deleted nothing from [^\n]*no-such-directory\n$")
add_test(NAME app.help_names_the_scenario_options COMMAND spacetime_fabric --help)
set_tests_properties(app.help_names_the_scenario_options PROPERTIES
    PASS_REGULAR_EXPRESSION "--scenario <name>.*or a scenario file.*--list-scenarios.*and your own.*--scenarios-dir <dir>")
stf_app_rejects(broken_scenario_file "error: [^\n]*broken\\.stf: line 3: gm needs a number that is not negative, got 'heavy'"
    --scenario "${_own}/broken.stf")
stf_app_rejects(broken_scenario_by_its_name "error: [^\n]*broken\\.stf: line 3: gm needs a number that is not negative"
    --scenario broken --scenarios-dir "${_own}")
stf_app_rejects(missing_scenario_file "error: cannot read the scenario file '[^\n]*nothing\\.stf'" --scenario "${_own}/nothing.stf")
stf_app_rejects(unknown_scenario_beside_the_users "unknown scenario 'three-stars'.*--list-scenarios"
    --scenario three-stars --scenarios-dir "${_own}")
stf_app_rejects(scenarios_directory_without_a_value "--scenarios-dir needs a value" --scenarios-dir=)
stf_app_rejects(unknown_shader_arithmetic "--shader-math needs exact, geometry or fast, got 'sloppy'" --shader-math sloppy)
stf_app_rejects(shader_arithmetic_without_a_value "--shader-math needs exact, geometry or fast, got ''" --shader-math=)
stf_app_rejects(preferences_without_a_file "--preferences needs a value" --preferences=)

# Preferences as the Preferences panel leaves them, for the runs below: one file for each
# rendering library of the build that asks for it and for exact geometry, and one that asks
# for what no build has and for a graphics interface this system has not.
set(_preferences "${CMAKE_CURRENT_BINARY_DIR}/preferences")
foreach(_renderer IN LISTS STF_RENDERER_LIST)
    file(WRITE "${_preferences}/${_renderer}.ini" "# For the tests.\nrenderer = ${_renderer}\nshader-arithmetic = geometry\n")
endforeach()
file(WRITE "${_preferences}/unusable.ini"
    "renderer = glide\nkernels = abacus\ntypeface = runes\nvsync = maybe\nshader-arithmetic = fast\n")
if(APPLE)
    set(_absent_api vulkan)
else()
    set(_absent_api metal)
endif()
file(WRITE "${_preferences}/absent-api.ini" "gpu-api = ${_absent_api}\nshader-arithmetic = geometry\n")

# From here on a window is opened and something is drawn: once with each rendering library of
# the build.
foreach(_renderer IN LISTS STF_RENDERER_LIST)
    add_test(NAME app.${_renderer}.lists_gpu_adapters COMMAND spacetime_fabric --list-gpu --renderer ${_renderer})
    set_tests_properties(app.${_renderer}.lists_gpu_adapters PROPERTIES
        LABELS gpu
        PASS_REGULAR_EXPRESSION "(^|\n)Renderer +API +Type +Device\n(${_renderer} +[a-z0-9]+ +[^\n]+\n)+$")

    # Opens a window, runs the simulation for a number of frames, reads the last one back from the
    # GPU and writes it as a PNG. The application exits non-zero if the GPU reported any error.
    add_test(NAME app.${_renderer}.renders_and_saves_a_frame
        COMMAND spacetime_fabric --renderer ${_renderer} --frames=10 "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/app_${_renderer}_smoke.png")
    set_tests_properties(app.${_renderer}.renders_and_saves_a_frame PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Wrote .*app_${_renderer}_smoke\\.png.*simulated 4 h, 0 GPU error")

    # Every scenario and the options that shape the session, in both ways of giving a value.
    add_test(NAME app.${_renderer}.runs_the_solar_system
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario solar-system --focus=earth --body-scale 50 --time-warp=-864000
                --frames 6)
    set_tests_properties(app.${_renderer}.runs_the_solar_system PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 6 frames.*simulated -24 h, 0 GPU error")

    # A scenario of the user's own, by the path of its file and by its name in their directory:
    # at the pace that suits it, ten days a second; and the What if panel with a place to keep in.
    add_test(NAME app.${_renderer}.runs_a_scenario_from_a_file
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario "${_own}/two-stars.stf" --focus=b --frames 6)
    set_tests_properties(app.${_renderer}.runs_a_scenario_from_a_file PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 6 frames.*simulated 24 h, 0 GPU error")
    add_test(NAME app.${_renderer}.runs_a_scenario_of_the_users_by_name
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario=two-stars --scenarios-dir "${_own}" --panel what-if --frames 6)
    set_tests_properties(app.${_renderer}.runs_a_scenario_of_the_users_by_name PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 6 frames.*simulated 24 h, 0 GPU error")

    add_test(NAME app.${_renderer}.starts_paused
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario=sun-earth-moon --paused --frames=3)
    set_tests_properties(app.${_renderer}.starts_paused PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 3 frames.*simulated 0 s, 0 GPU error")

    # In real time, as when someone is watching: the wall clock drives the simulation, and the
    # physics has a share of each frame to compute in. An hour of simulated time per second.
    add_test(NAME app.${_renderer}.runs_in_real_time
        COMMAND spacetime_fabric --renderer ${_renderer} --run-for 1.5 --time-warp 3600)
    set_tests_properties(app.${_renderer}.runs_in_real_time PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew [0-9]+ frames.*simulated [0-9.]+ (min|h), 0 GPU error")

    # Under a limit on pictures a second, out of step with the display (which would otherwise
    # leave it to draw as fast as it can): 30 a second for two seconds, the start included,
    # is at most 60 pictures.
    add_test(NAME app.${_renderer}.keeps_to_a_frame_limit
        COMMAND spacetime_fabric --renderer ${_renderer} --no-vsync --frame-limit 30 --run-for 2)
    set_tests_properties(app.${_renderer}.keeps_to_a_frame_limit PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew ([1-9]|[1-5][0-9]|6[0-2]) frames in 2\\.[0-9]+ s[^\n]*, 0 GPU error")

    # What Dawn compiles for the GPU is kept where it is told, and drawn with at the next start.
    if(_renderer STREQUAL "dawn")
        add_test(NAME app.dawn.keeps_the_shaders_it_compiles
            COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:spacetime_fabric>"
                    "-DDIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/shader-cache" -P "${CMAKE_CURRENT_SOURCE_DIR}/shader_cache.cmake")
        set_tests_properties(app.dawn.keeps_the_shaders_it_compiles PROPERTIES
            LABELS gpu PASS_REGULAR_EXPRESSION "as expected" TIMEOUT 600)
    endif()

    # The sheet in each of its forms, and the camera placed from the command line.
    add_test(NAME app.${_renderer}.draws_the_sheet_in_true_proportion
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --focus earth --zoom 150 --pitch=55 --fabric linear
                --field=whole --frames 6)
    set_tests_properties(app.${_renderer}.draws_the_sheet_in_true_proportion PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 6 frames.*0 GPU error")

    add_test(NAME app.${_renderer}.draws_the_sheet_under_the_solar_system
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario solar-system --fabric=log --field local --zoom=0.5 --pitch -20 --frames 6)
    set_tests_properties(app.${_renderer}.draws_the_sheet_under_the_solar_system PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 6 frames.*0 GPU error")

    add_test(NAME app.${_renderer}.runs_without_the_sheet
        COMMAND spacetime_fabric --renderer ${_renderer} --fabric=off --frames 4)
    set_tests_properties(app.${_renderer}.runs_without_the_sheet PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 4 frames.*0 GPU error")

    # The views of a technical drawing, which are orthographic; a view moved off its body;
    # and the lattice and a bare scene without perspective.
    foreach(_outlook IN ITEMS above side isometric oblique)
        add_test(NAME app.${_renderer}.draws_the_view_from_${_outlook}
            COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --focus earth --zoom 150 --look-from ${_outlook}
                    --panel view --frames 6)
        set_tests_properties(app.${_renderer}.draws_the_view_from_${_outlook} PROPERTIES
            LABELS gpu
            FAIL_REGULAR_EXPRESSION "GPU error:;error:"
            PASS_REGULAR_EXPRESSION "Drew 6 frames.*0 GPU error")
    endforeach()

    # The interface set in each typeface of the build, with panels full of numbers and signs.
    foreach(_font IN LISTS STF_FONT_LIST ITEMS classic)
        add_test(NAME app.${_renderer}.draws_the_interface_in_${_font}
            COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --font ${_font}
                    --panel fabric --panel physics --panel bodies --frames 6)
        set_tests_properties(app.${_renderer}.draws_the_interface_in_${_font} PROPERTIES
            LABELS gpu
            FAIL_REGULAR_EXPRESSION "GPU error:;error:"
            PASS_REGULAR_EXPRESSION "Drew 6 frames.*0 GPU error")
    endforeach()

    # The guide to what the sheet is, started at each of its steps; and the sheet in profile.
    foreach(_step RANGE 1 6)
        add_test(NAME app.${_renderer}.shows_step_${_step}_of_the_guide
            COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --guide ${_step} --frames 8)
        set_tests_properties(app.${_renderer}.shows_step_${_step}_of_the_guide PROPERTIES
            LABELS gpu
            FAIL_REGULAR_EXPRESSION "GPU error:;error:"
            PASS_REGULAR_EXPRESSION "Drew 8 frames.*0 GPU error")
    endforeach()
    # What if: the Moon stopped beside the Earth falls onto it in five days, and the run says
    # so; with half as much speed again it leaves, and the run carries on.
    add_test(NAME app.${_renderer}.stops_where_the_moon_meets_the_earth
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --what-if moon,earth,0 --focus earth
                --time-warp 864000 --panel what-if --frames 60)
    set_tests_properties(app.${_renderer}.stops_where_the_moon_meets_the_earth PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "The Moon and the Earth met 5\\.[0-9]+ d after the start\\. The simulation stopped there\\.\nDrew 60 frames.*simulated 5\\.[0-9]+ d, 0 GPU error")
    add_test(NAME app.${_renderer}.lets_the_moon_leave
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario earth-moon --what-if=moon,earth,1.5 --what-if moon,earth,1,1,2
                --time-warp 864000 --panel what-if --frames 60)
    set_tests_properties(app.${_renderer}.lets_the_moon_leave PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:;stopped there"
        PASS_REGULAR_EXPRESSION "Drew 60 frames.*simulated 10 d, 0 GPU error")
    # Several changes are made one after the other: faster first, then stopped, it falls.
    add_test(NAME app.${_renderer}.makes_each_change_in_turn
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --what-if=moon,earth,1.5 --what-if moon,earth,0
                --focus earth --time-warp 864000 --frames 60)
    set_tests_properties(app.${_renderer}.makes_each_change_in_turn PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "The Moon and the Earth met 5\\.[0-9]+ d after the start\\. The simulation stopped there\\.\nDrew 60 frames.*0 GPU error")
    add_test(NAME app.${_renderer}.cuts_the_sheet
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --focus earth --zoom 60 --cut=earth,moon,sun
                --frames 8)
    set_tests_properties(app.${_renderer}.cuts_the_sheet PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 8 frames.*0 GPU error")
    add_test(NAME app.${_renderer}.shows_the_cut_where_there_is_no_sheet
        COMMAND spacetime_fabric --renderer ${_renderer} --fabric lattice --cut earth,moon --panel cross-section --frames 6)
    set_tests_properties(app.${_renderer}.shows_the_cut_where_there_is_no_sheet PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 6 frames.*0 GPU error")

    add_test(NAME app.${_renderer}.draws_a_view_moved_off_its_body
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario earth-moon --pan=0.3,-0.2 --pitch 90 --frames 6)
    set_tests_properties(app.${_renderer}.draws_a_view_moved_off_its_body PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 6 frames.*0 GPU error")

    add_test(NAME app.${_renderer}.draws_the_lattice_without_perspective
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --fabric lattice --orthographic --pan -0.1,0.1
                --frames 6)
    set_tests_properties(app.${_renderer}.draws_the_lattice_without_perspective PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 6 frames.*0 GPU error")

    add_test(NAME app.${_renderer}.draws_bare_space_without_perspective
        COMMAND spacetime_fabric --renderer ${_renderer} --fabric=off --orthographic --frames 4)
    set_tests_properties(app.${_renderer}.draws_bare_space_without_perspective PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 4 frames.*0 GPU error")

    # The lattice instead of the sheet, in each of its forms, and through a renewal of the renderer.
    # The sheet alone, without the flat grid that is drawn with it otherwise.
    add_test(NAME app.${_renderer}.draws_the_sheet_without_its_flat_grid
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --no-flat-grid --panel fabric --frames 6)
    set_tests_properties(app.${_renderer}.draws_the_sheet_without_its_flat_grid PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 6 frames.*0 GPU error")

    add_test(NAME app.${_renderer}.draws_the_lattice
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --focus earth --zoom 150 --fabric lattice --panel fabric
                --frames 6 "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/app_${_renderer}_lattice.png")
    set_tests_properties(app.${_renderer}.draws_the_lattice PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Wrote .*app_${_renderer}_lattice\\.png.*Drew 6 frames.*0 GPU error")

    add_test(NAME app.${_renderer}.draws_the_lattice_of_the_whole_field
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario solar-system --fabric=lattice --field whole --lattice-color=slowing
                --frames 8 --renew-renderer 4)
    set_tests_properties(app.${_renderer}.draws_the_lattice_of_the_whole_field PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 8 frames.*0 GPU error")

    # The shells: around the body followed, and those of the whole field cut open, through a
    # renewal of the renderer (their corners are sent to the GPU anew with every picture).
    add_test(NAME app.${_renderer}.draws_the_shells
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario sun-earth-moon --focus earth --zoom 150 --fabric shells --panel fabric
                --frames 6 "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/app_${_renderer}_shells.png")
    set_tests_properties(app.${_renderer}.draws_the_shells PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Wrote .*app_${_renderer}_shells\\.png.*Drew 6 frames.*0 GPU error")

    add_test(NAME app.${_renderer}.draws_the_shells_of_the_whole_field_cut_open
        COMMAND spacetime_fabric --renderer ${_renderer} --scenario solar-system --fabric=shells --field whole --cut-shells
                --frames 8 --renew-renderer 4)
    set_tests_properties(app.${_renderer}.draws_the_shells_of_the_whole_field_cut_open PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew 8 frames.*0 GPU error")

    # With the arithmetic of the shaders left to the GPU, through a renewal of the renderer. The
    # program says so; without the option it does not (see the next test).
    add_test(NAME app.${_renderer}.runs_with_fast_shader_arithmetic
        COMMAND spacetime_fabric --renderer ${_renderer} --fast-shader-math --scenario solar-system --field whole
                --frames 6 --renew-renderer 3)
    set_tests_properties(app.${_renderer}.runs_with_fast_shader_arithmetic PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "GPU: [^\n]*\\(${_renderer}, (fast shader arithmetic|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n.*GPU: [^\n]*\\(${_renderer}, (fast shader arithmetic|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n.*Drew 6 frames.*0 GPU error")

    # With only the shaders that place things computing as written, likewise.
    add_test(NAME app.${_renderer}.runs_with_exact_geometry
        COMMAND spacetime_fabric --renderer ${_renderer} --shader-math geometry --scenario solar-system --field whole
                --frames 6 --renew-renderer 3)
    set_tests_properties(app.${_renderer}.runs_with_exact_geometry PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "GPU: [^\n]*\\(${_renderer}, (shader arithmetic exact for geometry only|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n.*GPU: [^\n]*\\(${_renderer}, (shader arithmetic exact for geometry only|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n.*Drew 6 frames.*0 GPU error")
    add_test(NAME app.${_renderer}.says_nothing_of_exact_shader_arithmetic
        COMMAND spacetime_fabric --renderer ${_renderer} --shader-math exact --frames 3)
    set_tests_properties(app.${_renderer}.says_nothing_of_exact_shader_arithmetic PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:;fast shader arithmetic;exact for geometry"
        PASS_REGULAR_EXPRESSION "GPU: [^\n]*\\(${_renderer}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*Drew 3 frames.*0 GPU error")

    # A run told where its preferences are starts with them: the library and the arithmetic
    # the file asks for. What the command line asks for comes first, for that run.
    add_test(NAME app.${_renderer}.starts_with_the_preferences_of_a_file
        COMMAND spacetime_fabric --preferences "${_preferences}/${_renderer}.ini" --frames 4)
    set_tests_properties(app.${_renderer}.starts_with_the_preferences_of_a_file PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:;note:"
        PASS_REGULAR_EXPRESSION "GPU: [^\n]*\\(${_renderer}, (shader arithmetic exact for geometry only|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n.*Drew 4 frames.*0 GPU error")
    add_test(NAME app.${_renderer}.puts_the_command_line_before_the_preferences
        COMMAND spacetime_fabric --preferences=${_preferences}/${_renderer}.ini --shader-math fast --frames 4)
    set_tests_properties(app.${_renderer}.puts_the_command_line_before_the_preferences PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:;note:"
        PASS_REGULAR_EXPRESSION "GPU: [^\n]*\\(${_renderer}, (fast shader arithmetic|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n.*Drew 4 frames.*0 GPU error")

    # A renderer that returns at once instead of waiting for the display (bgfx, when its window
    # cannot be seen) does not have the program run thousands of frames a second: a frame is
    # held to half the time between two pictures on the fastest display, or to 4 ms if none
    # says (asleep), so in the one second this runs there are fewer than 300 where the displays
    # show up to 150 pictures a second.
    add_test(NAME app.${_renderer}.does_not_race_when_nothing_holds_it_back
        COMMAND spacetime_fabric --renderer ${_renderer} --run-for 1)
    set_tests_properties(app.${_renderer}.does_not_race_when_nothing_holds_it_back PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "Drew ([1-9]|[1-9][0-9]|[12][0-9][0-9]) frames.*0 GPU error")

    # The renderer replaced by a new one in the middle of a run, as when another GPU API is chosen
    # in the Performance panel: the run carries on and the picture can still be read back.
    add_test(NAME app.${_renderer}.replaces_the_renderer
        COMMAND spacetime_fabric --renderer ${_renderer} --frames=8 --renew-renderer 4
                "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/app_${_renderer}_renewed.png")
    set_tests_properties(app.${_renderer}.replaces_the_renderer PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "GPU: [^\n]*\\(${_renderer}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*GPU: [^\n]*\\(${_renderer}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*Wrote .*app_${_renderer}_renewed\\.png.*Drew 8 frames.*0 GPU error")

    # The other implementations of the inner loops, and panels brought to the front.
    set(_kernel_sets scalar eigen)
    if(STF_ENABLE_HIGHWAY)
        list(APPEND _kernel_sets highway)
    endif()
    if(STF_ENABLE_XSIMD)
        list(APPEND _kernel_sets xsimd)
    endif()
    foreach(_set IN LISTS _kernel_sets)
        add_test(NAME app.${_renderer}.runs_with_the_${_set}_kernels
            COMMAND spacetime_fabric --renderer ${_renderer} --simd ${_set} --scenario solar-system --panel bodies --panel=Performance --frames 6)
        set_tests_properties(app.${_renderer}.runs_with_the_${_set}_kernels PROPERTIES
            LABELS gpu
            FAIL_REGULAR_EXPRESSION "GPU error:;error:"
            PASS_REGULAR_EXPRESSION "Drew 6 frames.*simulated 2\\.4 h, 0 GPU error")
    endforeach()
endforeach()

# Preferences that cannot be had are no reason not to start: what is wrong with them is said,
# what can be used of them is used (the arithmetic), and the rest is as the program chooses.
# Each of these is two tests, because the notes and the run's own words are written apart.
add_test(NAME app.says_what_it_cannot_use_of_the_preferences
    COMMAND spacetime_fabric --preferences "${_preferences}/unusable.ini" --frames 3)
set_tests_properties(app.says_what_it_cannot_use_of_the_preferences PROPERTIES
    LABELS gpu
    PASS_REGULAR_EXPRESSION "note: preferences in '[^\n]*unusable\\.ini': line 4: 'vsync = maybe' is not a preference this program knows[;] left as the program chooses\nnote: [^\n]*: this build has no renderer 'glide'[;] [^\n]*\nnote: [^\n]*: this build has no kernels 'abacus'[;] [^\n]*\nnote: [^\n]*: this build has no typeface 'runes'[;] left as the program chooses\n")
add_test(NAME app.starts_with_what_it_can_use_of_the_preferences
    COMMAND spacetime_fabric --preferences "${_preferences}/unusable.ini" --frames 3)
set_tests_properties(app.starts_with_what_it_can_use_of_the_preferences PROPERTIES
    LABELS gpu
    FAIL_REGULAR_EXPRESSION "GPU error:;error:"
    PASS_REGULAR_EXPRESSION "GPU: [^\n]*, (fast shader arithmetic|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n.*Drew 3 frames.*0 GPU error")
add_test(NAME app.says_which_graphics_interface_of_the_preferences_it_cannot_have
    COMMAND spacetime_fabric --preferences "${_preferences}/absent-api.ini" --frames 3)
set_tests_properties(app.says_which_graphics_interface_of_the_preferences_it_cannot_have PROPERTIES
    LABELS gpu
    PASS_REGULAR_EXPRESSION "note: preferences in '[^\n]*absent-api\\.ini': cannot draw with [a-z]+ on ${_absent_api} \\([^\n]*\\)[;] left as the program chooses\n")
add_test(NAME app.starts_without_the_graphics_interface_of_the_preferences
    COMMAND spacetime_fabric --preferences "${_preferences}/absent-api.ini" --frames 3)
set_tests_properties(app.starts_without_the_graphics_interface_of_the_preferences PROPERTIES
    LABELS gpu
    FAIL_REGULAR_EXPRESSION "GPU error:;error:"
    PASS_REGULAR_EXPRESSION "GPU: [^\n]*, (shader arithmetic exact for geometry only|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n.*Drew 3 frames.*0 GPU error")
# The graphics interface asked for on the command line is another matter: that is an error,
# and no preferences are spoken of.
add_test(NAME app.refuses_a_graphics_interface_it_cannot_have
    COMMAND spacetime_fabric --gpu-api ${_absent_api} --frames 3)
set_tests_properties(app.refuses_a_graphics_interface_it_cannot_have PROPERTIES
    LABELS gpu
    FAIL_REGULAR_EXPRESSION "note:"
    PASS_REGULAR_EXPRESSION "error: [^\n]*\\(see --list-gpu\\)")

# With more than one rendering library: from one to the next in the middle of a run, as when
# another is chosen in the Preferences panel, and what --list-gpu says without a choice.
list(LENGTH STF_RENDERER_LIST _renderer_count)
if(_renderer_count GREATER 1)
    list(GET STF_RENDERER_LIST 0 _first)
    list(GET STF_RENDERER_LIST 1 _second)
    add_test(NAME app.switches_between_renderers
        COMMAND spacetime_fabric --frames=12 --switch-renderer 4 --renew-renderer 8
                "--screenshot=${CMAKE_CURRENT_BINARY_DIR}/app_switched.png")
    set_tests_properties(app.switches_between_renderers PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "GPU: [^\n]*\\(${_first}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*GPU: [^\n]*\\(${_second}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*GPU: [^\n]*\\(${_second}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*Wrote .*app_switched\\.png.*Drew 12 frames.*0 GPU error")

    add_test(NAME app.switches_back_to_the_first_renderer
        COMMAND spacetime_fabric --renderer ${_second} --scenario solar-system --fabric lattice --frames=6
                --switch-renderer 3)
    set_tests_properties(app.switches_back_to_the_first_renderer PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "GPU: [^\n]*\\(${_second}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*GPU: [^\n]*\\(${_first}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*Drew 6 frames.*0 GPU error")

    add_test(NAME app.lists_the_adapters_of_every_renderer COMMAND spacetime_fabric --list-gpu)
    set_tests_properties(app.lists_the_adapters_of_every_renderer PROPERTIES
        LABELS gpu
        PASS_REGULAR_EXPRESSION "(^|\n)Renderer +API +Type +Device\n(${_first} +[^\n]+\n)+(${_second} +[^\n]+\n)+$")
else()
    # With one, "the next" is the same again.
    add_test(NAME app.switches_to_the_only_renderer COMMAND spacetime_fabric --frames=6 --switch-renderer 3)
    set_tests_properties(app.switches_to_the_only_renderer PROPERTIES
        LABELS gpu
        FAIL_REGULAR_EXPRESSION "GPU error:;error:"
        PASS_REGULAR_EXPRESSION "GPU: .*GPU: .*Drew 6 frames.*0 GPU error")
endif()

# --- Driven by another program ---------------------------------------------------------------
# With --serve the program takes messages on its standard input and answers them on its
# standard output, a line for a line, between two frames. What the messages mean is the
# business of the tests of stf.control; here it is that the program with the window is one
# at the other end of a pipe: that it does what only it can do (its picture and its window
# as files, its panels, how it runs), that what the command line asked for is what a
# program is told is there, and that nothing but answers is on its output. Each is an
# automated run of more frames than it could need: it ends when its input does, and it
# touches nothing of the user's.
if(TARGET stf_control)
    add_test(NAME app.help_names_being_driven COMMAND spacetime_fabric --help)
    set_tests_properties(app.help_names_being_driven PROPERTIES
        PASS_REGULAR_EXPRESSION "\n  --serve +Let another program drive this one: its messages [^\n]*\n[^\n]*standard input[^\n]*\n[^\n]*standard output[^\n]*\n[^\n]*docs/AUTOMATION.md")

    set(_sessions "${CMAKE_CURRENT_SOURCE_DIR}/serve")
    function(stf_app_serves name)
        cmake_parse_arguments(PARSE_ARGV 1 ARG "" "ARGUMENTS;OUTPUT;ERRORS;NOT_OUTPUT;LINES;INPUT" "")
        if(NOT DEFINED ARG_INPUT)
            message(FATAL_ERROR "app.${name}: without INPUT it would wait for someone to type")
        endif()
        set(_definitions "-DPROGRAM=$<TARGET_FILE:spacetime_fabric>"
                         "-DARGUMENTS=--serve|--paused|--no-vsync|--frames|100000|${ARG_ARGUMENTS}")
        foreach(_what IN ITEMS OUTPUT ERRORS NOT_OUTPUT LINES INPUT)
            if(DEFINED ARG_${_what})
                # (A '[' that is not closed would swallow the definitions after it: see tests/cli.)
                string(REGEX REPLACE "[^[]" "" _opened "${ARG_${_what}}")
                string(REGEX REPLACE "[^]]" "" _closed "${ARG_${_what}}")
                string(LENGTH "${_opened}" _opened)
                string(LENGTH "${_closed}" _closed)
                if(NOT _opened EQUAL _closed)
                    message(FATAL_ERROR "app.${name}: ${_what} has ${_opened} '[' and ${_closed} ']': write a '.' for a bracket that stands alone")
                endif()
                list(APPEND _definitions "-D${_what}=${ARG_${_what}}")
            endif()
        endforeach()
        add_test(NAME app.${name}
            COMMAND ${CMAKE_COMMAND} ${_definitions} -P "${CMAKE_CURRENT_SOURCE_DIR}/../cli/expect.cmake")
        set_tests_properties(app.${name} PROPERTIES LABELS gpu PASS_REGULAR_EXPRESSION "as expected" TIMEOUT 300)
    endfunction()

    foreach(_renderer IN LISTS STF_RENDERER_LIST)
        set(_started "GPU: [^\n]*\\(${_renderer}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*Driven through the standard input and output [^\n]*\n")
        # A picture described without the cut's line in it, and with it: three trails, and the cut.
        set(_no_cut "{[^\n]*\"result\":{\"width\":[^\n]*\"drawn\":{\"spheres\":3,\"lines\":3,[^\n]*\n")
        set(_cut "{[^\n]*\"result\":{\"width\":[^\n]*\"drawn\":{\"spheres\":3,\"lines\":4,[^\n]*\n")

        # A request is answered under its id, a notification is done and not answered, what
        # is no JSON is said to be none; quitting ends the program, and what comes after it
        # is answered by nobody. Four steps of an hour were taken, and nothing else moved time.
        stf_app_serves(${_renderer}.is_driven_through_a_pipe
            ARGUMENTS "--renderer|${_renderer}|--scenario|earth-moon"
            INPUT "${_sessions}/session.jsonl"
            LINES 5
            OUTPUT "^{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{[^\n]*\"steps_taken\":0,\"paused\":true,[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"steps\":3,\"time\":10800.0,[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"panel\":\"cross-section\"}}\n{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":5,\"result\":{\"quitting\":true}}\n$"
            ERRORS "${_started}.*Drew [0-9]+ frames[^\n]*simulated 4 h, 0 GPU error")

        # As tools of MCP: with those that only a program with a window has.
        stf_app_serves(${_renderer}.offers_what_only_it_can_do
            ARGUMENTS "--renderer|${_renderer}"
            INPUT "${_sessions}/tools.jsonl"
            LINES 2
            OUTPUT "\"tools\":.{\"name\":\"scenarios_list\",[^\n]*{\"name\":\"guide_steps\",[^\n]*{\"name\":\"picture_save\",[^\n]*{\"name\":\"panel_list\",[^\n]*{\"name\":\"panel_show\",[^\n]*{\"name\":\"panel_hide\",[^\n]*{\"name\":\"preferences_get\",[^\n]*{\"name\":\"preferences_set\",[^\n]*{\"name\":\"quit\","
            ERRORS "${_started}.*Drew [0-9]+ frames[^\n]*, 0 GPU error")

        # The fabric the command line asks for is the fabric in the picture: told by the
        # program itself, of what it composed.
        stf_app_serves(${_renderer}.shows_the_shells_cut_open_as_asked
            ARGUMENTS "--renderer|${_renderer}|--scenario|sun-earth-moon|--fabric|shells|--cut-shells"
            INPUT "${_sessions}/describe.jsonl"
            LINES 2
            OUTPUT "\"fabric\":\"shells\",\"sheet\":null,\"lattice\":null,\"shells\":{[^\n]*\"cut\":true,[^\n]*\n[^\n]*\"form\":\"shells\",[^\n]*\"shell_cut\":true,")
        stf_app_serves(${_renderer}.shows_the_shells_whole_unless_asked
            ARGUMENTS "--renderer|${_renderer}|--scenario|sun-earth-moon|--fabric=shells"
            INPUT "${_sessions}/describe.jsonl"
            LINES 2
            OUTPUT "\"fabric\":\"shells\",\"sheet\":null,\"lattice\":null,\"shells\":{[^\n]*\"cut\":false,[^\n]*\n[^\n]*\"form\":\"shells\",[^\n]*\"shell_cut\":false,")
        stf_app_serves(${_renderer}.colors_the_trails_as_asked
            ARGUMENTS "--renderer|${_renderer}|--scenario|sun-earth-moon|--trail-color|distance,earth,moon"
            INPUT "${_sessions}/describe.jsonl"
            LINES 2
            OUTPUT "\"trails\":{\"colored_by\":\"distance\",\"measured_from\":\"earth\",\"colored\":\"moon\",[^\n]*\n[^\n]*\"trail_color\":\"distance\",\"trail_measured_from\":\"earth\",\"trail_colored\":\"moon\",")
        stf_app_serves(${_renderer}.shows_the_lattice_as_asked
            ARGUMENTS "--renderer|${_renderer}|--scenario|sun-earth-moon|--fabric|lattice|--lattice-color|slowing|--field|whole"
            INPUT "${_sessions}/describe.jsonl"
            LINES 2
            OUTPUT "\"fabric\":\"lattice\",\"sheet\":null,\"lattice\":{[^\n]*\"colored_by\":\"slowing\"[^\n]*\n[^\n]*\"form\":\"lattice\",\"field\":\"whole\",[^\n]*\"lattice_color\":\"slowing\",")
        stf_app_serves(${_renderer}.shows_the_sheet_in_true_proportion_as_asked
            ARGUMENTS "--renderer|${_renderer}|--scenario|sun-earth-moon|--fabric|linear|--no-flat-grid|--field=local"
            INPUT "${_sessions}/describe.jsonl"
            LINES 2
            OUTPUT "\"fabric\":\"sheet\",\"sheet\":{[^\n]*\"lattice\":null,\"shells\":null,[^\n]*\n[^\n]*\"form\":\"sheet\",\"field\":\"local\",[^\n]*\"transform\":\"linear\",[^\n]*\"show_flat_grid\":false,")
        stf_app_serves(${_renderer}.shows_the_sheet_with_its_flat_grid_unless_asked
            ARGUMENTS "--renderer|${_renderer}|--scenario|sun-earth-moon|--fabric=log"
            INPUT "${_sessions}/describe.jsonl"
            LINES 2
            OUTPUT "\"fabric\":\"sheet\",\"sheet\":{[^\n]*\n[^\n]*\"form\":\"sheet\",[^\n]*\"transform\":\"logarithmic\",[^\n]*\"show_flat_grid\":true,")
        stf_app_serves(${_renderer}.shows_no_fabric_when_asked
            ARGUMENTS "--renderer|${_renderer}|--scenario|sun-earth-moon|--fabric|off"
            INPUT "${_sessions}/describe.jsonl"
            LINES 2
            OUTPUT "\"fabric\":\"none\",\"sheet\":null,\"lattice\":null,\"shells\":null,[^\n]*\n[^\n]*\"form\":\"none\",")

        # The guide: its second step shows the shells, and leaving it brings the sheet back.
        stf_app_serves(${_renderer}.goes_through_the_guide_when_told
            ARGUMENTS "--renderer|${_renderer}|--scenario|sun-earth-moon"
            INPUT "${_sessions}/guide.jsonl"
            LINES 6
            OUTPUT "^{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"step\":2,\"of\":6,[^\n]*\"fabric\":\"shells\"}}\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{[^\n]*\"fabric\":\"shells\",[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"step\":5,\"of\":6,[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":{[^\n]*\"at\":5}}\n{\"jsonrpc\":\"2.0\",\"id\":5,\"result\":{\"left\":true}}\n{\"jsonrpc\":\"2.0\",\"id\":6,\"result\":{[^\n]*\"form\":\"sheet\","
            ERRORS "${_started}.*Drew [0-9]+ frames[^\n]*, 0 GPU error")

        # The cut through the sheet is made for the Cross-section panel. Nothing is cut at
        # the start; asked for by command, the cut is there at once and its panel with it,
        # and stays while pictures are asked for; it goes with the panel and comes with it.
        stf_app_serves(${_renderer}.cuts_the_sheet_when_told_and_shows_the_panel_for_it
            ARGUMENTS "--renderer|${_renderer}|--scenario|sun-earth-moon"
            INPUT "${_sessions}/cut.jsonl"
            LINES 20
            OUTPUT "^${_no_cut}${_no_cut}${_no_cut}{[^\n]*\"section\":{\"shown\":false,[^\n]*\n{[^\n]*\"id\":5,\"result\":{[^\n]*\"section\":{\"shown\":true,[^\n]*\n{[^\n]*{\"name\":\"Cross-section\",\"open\":true}[^\n]*\n${_cut}${_cut}${_cut}{[^\n]*\"section\":{\"shown\":true,[^\n]*\n{[^\n]*\"id\":11,\"result\":{\"panel\":\"cross-section\"}}\n${_no_cut}{[^\n]*\"section\":{\"shown\":false,[^\n]*\n{[^\n]*\"id\":14,\"result\":{\"panel\":\"Cross-section\"}}\n${_cut}${_cut}${_cut}{[^\n]*\"section\":{\"shown\":true,[^\n]*\n{[^\n]*\"id\":19,\"result\":{[^\n]*\"section\":{\"shown\":false,[^\n]*\n{[^\n]*{\"name\":\"Cross-section\",\"open\":false}[^\n]*\n$")

        # How it runs: told, changed between two frames (the renderer is replaced by one
        # whose shaders compute as they like, the inner loops and the typeface are others),
        # told again; and it goes on drawing. What there is none of changes nothing.
        stf_app_serves(${_renderer}.changes_how_it_runs_when_told
            ARGUMENTS "--renderer|${_renderer}"
            INPUT "${_sessions}/preferences.jsonl"
            LINES 6
            OUTPUT "^{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"in_use\":{\"renderer\":\"${_renderer}\",\"gpu_api\":\"[a-z0-9]+\",\"shader_arithmetic\":\"exact\",\"vsync\":false,\"frame_limit\":0,\"kernels\":\"${STF_SIMD}\",\"typeface\":\"[a-z0-9]+\"},\"choices\":{\"renderer\":.[^\n]*\"${_renderer}\"[^\n]*\"kernels\":.\"scalar\",\"eigen\"[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"asked_for\":{[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"in_use\":{\"renderer\":\"${_renderer}\",\"gpu_api\":\"[a-z0-9]+\",\"shader_arithmetic\":\"fast\",\"vsync\":false,\"frame_limit\":0,\"kernels\":\"scalar\",\"typeface\":\"classic\"},[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":{\"width\":[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":5,\"error\":{\"code\":1,\"message\":\"there is no rendering library \\\\\"glide\\\\\": there are [^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":6,\"result\":{\"in_use\":{\"renderer\":\"${_renderer}\",[^\n]*\"shader_arithmetic\":\"fast\",\"vsync\":false,\"frame_limit\":0,\"kernels\":\"scalar\",\"typeface\":\"classic\"},[^\n]*\n$"
            ERRORS "GPU: [^\n]*\\(${_renderer}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*GPU: [^\n]*\\(${_renderer}, (fast shader arithmetic|shader arithmetic as [a-z0-9]+ has it: [a-z]+)\\)\n.*Drew [0-9]+ frames[^\n]*, 0 GPU error")

        # Its picture and its window as files, of the sizes asked for and answered.
        add_test(NAME app.${_renderer}.saves_its_picture_and_its_window_when_told
            COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:spacetime_fabric>" -DRENDERER=${_renderer}
                    "-DDIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/served" -P "${CMAKE_CURRENT_SOURCE_DIR}/serve_pictures.cmake")
        set_tests_properties(app.${_renderer}.saves_its_picture_and_its_window_when_told PROPERTIES
            LABELS gpu PASS_REGULAR_EXPRESSION "as expected" TIMEOUT 300)

        # What a program asks of the preferences is for that run: a file of preferences is
        # neither made nor changed by it. (What a person chooses in the panel is remembered.)
        add_test(NAME app.${_renderer}.leaves_the_preferences_file_alone_when_a_program_chooses
            COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:spacetime_fabric>" -DRENDERER=${_renderer}
                    "-DDIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/served" -P "${CMAKE_CURRENT_SOURCE_DIR}/serve_preferences.cmake")
        set_tests_properties(app.${_renderer}.leaves_the_preferences_file_alone_when_a_program_chooses PROPERTIES
            LABELS gpu PASS_REGULAR_EXPRESSION "as expected" TIMEOUT 300)
    endforeach()

    # With more than one rendering library: from one to the other when a command asks for it.
    if(_renderer_count GREATER 1)
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/served/switch.jsonl"
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"preferences_set\",\"params\":{\"renderer\":\"${_second}\"}}\n"
            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"preferences_get\"}\n"
            "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"picture_describe\"}\n")
        stf_app_serves(goes_over_to_another_renderer_when_told
            ARGUMENTS "--renderer|${_first}"
            INPUT "${CMAKE_CURRENT_BINARY_DIR}/served/switch.jsonl"
            LINES 3
            OUTPUT "\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"in_use\":{\"renderer\":\"${_second}\",[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"width\":"
            ERRORS "GPU: [^\n]*\\(${_first}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*GPU: [^\n]*\\(${_second}(, shader arithmetic as [a-z0-9]+ has it: [a-z]+)?\\)\n.*Drew [0-9]+ frames[^\n]*, 0 GPU error")
    endif()
else()
    # Built without automation, the program has no such option.
    stf_app_rejects(being_driven_without_automation "unknown option '--serve'" --serve)
endif()
