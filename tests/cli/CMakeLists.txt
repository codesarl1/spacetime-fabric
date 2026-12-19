# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# stf, the engine from the command line: what it prints, what it says on the error output and
# the status it ends with, for each thing it can be asked. (What the numbers are is the
# engine's own tests' business; here it is that they come out, and the right ones.)
#
# stf_cli_test(<name> [ARGUMENTS <a|b|c>] [STATUS <n>] [OUTPUT <regex>] [ERRORS <regex>]
#              [NOT_OUTPUT <regex>] [LINES <n>] [INPUT <file>])
#
# See expect.cmake for what each means. Without ARGUMENTS the program is given none.
function(stf_cli_test name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "ARGUMENTS;STATUS;OUTPUT;ERRORS;NOT_OUTPUT;LINES;INPUT" "")
    if(NOT DEFINED ARG_ARGUMENTS)
        set(ARG_ARGUMENTS "")
    endif()
    set(_definitions "-DPROGRAM=$<TARGET_FILE:stf_cli>" "-DARGUMENTS=${ARG_ARGUMENTS}")
    foreach(_what IN ITEMS STATUS OUTPUT ERRORS NOT_OUTPUT LINES INPUT)
        if(DEFINED ARG_${_what})
            # In a CMake list a ';' between a '[' and its ']' separates nothing: after a
            # pattern with a '[' that is not closed, the definitions that follow would be
            # read as part of it (and a program waiting for INPUT would wait for ever).
            string(REGEX REPLACE "[^[]" "" _opened "${ARG_${_what}}")
            string(REGEX REPLACE "[^]]" "" _closed "${ARG_${_what}}")
            string(LENGTH "${_opened}" _opened)
            string(LENGTH "${_closed}" _closed)
            if(NOT _opened EQUAL _closed)
                message(FATAL_ERROR "cli.${name}: ${_what} has ${_opened} '[' and ${_closed} ']': write a '.' for a bracket that stands alone")
            endif()
            list(APPEND _definitions "-D${_what}=${ARG_${_what}}")
        endif()
    endforeach()
    add_test(NAME cli.${name} COMMAND ${CMAKE_COMMAND} ${_definitions} -P "${CMAKE_CURRENT_SOURCE_DIR}/expect.cmake")
    set_tests_properties(cli.${name} PROPERTIES LABELS cli PASS_REGULAR_EXPRESSION "as expected" TIMEOUT 300)
endfunction()

set(_header "time_s,julian_date_tdb,body,x_m,y_m,z_m,vx_m_per_s,vy_m_per_s,vz_m_per_s\n")
set(_rocks "${CMAKE_CURRENT_SOURCE_DIR}/two_rocks.stf")
# Where the Moon is after two hours, which the Earth's shape changes by 1.5 cm: in a build with
# the effect "figures" a run uses it unless told not to.
if("figures" IN_LIST STF_EFFECT_LIST)
    set(_moon_after_2h "-283442095\\.680[0-9]*")
else()
    set(_moon_after_2h "-283442095\\.695[0-9]*")
endif()

# --- What there is ------------------------------------------------------------------------
stf_cli_test(says_its_version_and_its_inner_loops
    ARGUMENTS "--version"
    OUTPUT "^stf ${PROJECT_VERSION}\ninner loops: (scalar \\(in use\\), eigen|scalar, eigen[^\n]*\\(in use\\))[^\n]*\neffects beyond point masses: [^\n]+\nCopyright \\(c\\) 2026 Jaydeep Saravaiya\\. Mozilla Public License 2\\.0: https://mozilla\\.org/MPL/2\\.0/\nWritten with Claude, an AI model by Anthropic\\. Credits and licences: stf credits\n$")
stf_cli_test(gives_its_credits_and_licences
    ARGUMENTS "credits"
    OUTPUT "^# Credits\n.*Claude, an AI model made by Anthropic.*# References\n.*THIRD-PARTY SOFTWARE NOTICES\n.*Eigen 5\\.0\\.1\n.*SPACETIME FABRIC'S OWN LICENCE\n\nMozilla Public License Version 2\\.0")
stf_cli_test(shows_how_it_is_used
    ARGUMENTS "--help"
    OUTPUT "^Usage: stf <command> \\[options\\]\n.*  run --file <path> .*--model <law> .*status 3\\.\n$")
stf_cli_test(shows_how_it_is_used_when_asked_briefly
    ARGUMENTS "-h"
    OUTPUT "^Usage: stf <command> \\[options\\]\n.*status 3\\.\n$")
stf_cli_test(shows_how_it_is_used_when_asked_in_a_word
    ARGUMENTS "help"
    OUTPUT "^Usage: stf <command> \\[options\\]\n.*status 3\\.\n$")
stf_cli_test(lists_the_scenarios_in_their_groups
    ARGUMENTS "list"
    OUTPUT "^Solar system\n  earth-moon +Earth and Moon\n.*\nSpacecraft\n  ulysses +Ulysses[^\n]*\n.*  artemis-1-moon +Artemis I[^\n]*\nStars, pulsars and black holes\n.*  oj-287 +[^\n]+\n$"
    LINES 29)
stf_cli_test(prints_a_scenario_as_a_scenario_file
    ARGUMENTS "scenario|sun-earth-moon"
    OUTPUT "scenario = sun-earth-moon\nname = Sun, Earth and Moon\n.*\\[body\\]\nkey = sun\n.*\\[body\\]\nkey = earth\n.*\\[body\\]\nkey = moon\n.*velocity = [-0-9.e ]+\n$")

# --- Running ------------------------------------------------------------------------------
# The start and the end unless told how often: the header and two lines for each of two bodies.
stf_cli_test(runs_a_scenario_and_prints_start_and_end
    ARGUMENTS "run|earth-moon|--for|2h"
    OUTPUT "^${_header}0,2451545,earth,3543212\\.28[0-9]*,3341164\\.55[0-9]*,-440716\\.23[0-9]*,-7\\.819[0-9]*,8\\.881[0-9]*,0\\.1398[0-9]*\n0,2451545,moon,[^\n]*\n7200,2451545\\.08333[0-9]*,earth,3486348\\.27[0-9]*,[^\n]*\n7200,2451545\\.08333[0-9]*,moon,${_moon_after_2h},[^\n]*\n$"
    ERRORS "^2 steps, 2 h simulated \\(relativity's law, effects: [a-z, ]+, inner loops: [a-z]+\\)[;] the energy changed by -?[0-9]\\.[0-9]e-1[4-9] of its size\n$"
    LINES 5)
stf_cli_test(prints_as_often_as_asked
    ARGUMENTS "run|earth-moon|--for|6h|--every|2h"
    OUTPUT "\n0,[^\n]*\n0,[^\n]*\n7200,[^\n]*\n7200,[^\n]*\n14400,[^\n]*\n14400,[^\n]*\n21600,[^\n]*\n21600,[^\n]*\n$"
    LINES 9)
stf_cli_test(prints_the_end_too_when_it_falls_between
    ARGUMENTS "run|earth-moon|--for|5h|--every|2h"
    OUTPUT "\n0,[^\n]*\n0,[^\n]*\n7200,[^\n]*\n7200,[^\n]*\n14400,[^\n]*\n14400,[^\n]*\n18000,[^\n]*\n18000,[^\n]*\n$"
    LINES 9)
# Far more often than a step: after every step, and soon done.
stf_cli_test(prints_each_step_when_asked_more_often
    ARGUMENTS "run|earth-moon|--for|3h|--every|1e-20"
    OUTPUT "\n0,[^\n]*\n0,[^\n]*\n3600,[^\n]*\n3600,[^\n]*\n7200,[^\n]*\n7200,[^\n]*\n10800,[^\n]*\n10800,[^\n]*\n$"
    LINES 9)
stf_cli_test(runs_for_thirty_days_unless_told
    ARGUMENTS "run|earth-moon"
    OUTPUT "\n2592000,2451575,moon,[^\n]*\n$"
    ERRORS "^720 steps, 30 d simulated"
    LINES 5)
stf_cli_test(takes_the_step_it_is_given
    ARGUMENTS "run|earth-moon|--for|2h|--step|10min"
    OUTPUT "\n7200,2451545\\.08333[0-9]*,moon,${_moon_after_2h},[^\n]*\n$"
    ERRORS "^12 steps, 2 h simulated")
stf_cli_test(prints_after_the_first_step_past_an_instant
    ARGUMENTS "run|earth-moon|--for|2h|--every|50min"
    OUTPUT "\n0,[^\n]*\n0,[^\n]*\n3600,[^\n]*\n3600,[^\n]*\n7200,[^\n]*\n7200,[^\n]*\n$"
    LINES 7)
# Newton's law moves the Moon to another place: the same to a metre after two hours, not to
# the last digit. (-283442095.6953761 with relativity, both for point masses.)
stf_cli_test(runs_by_newtons_law_when_asked
    ARGUMENTS "run|earth-moon|--for|2h|--model|newton|--effects|none"
    OUTPUT "\n7200,2451545\\.08333[0-9]*,moon,-283442095\\.[0-9]+,[^\n]*\n$"
    NOT_OUTPUT "moon,-283442095\\.6953761,"
    ERRORS "^2 steps, 2 h simulated \\(Newton's law, ")
stf_cli_test(says_relativity_when_asked_for_it
    ARGUMENTS "run|earth-moon|--for|2h|--model|relativity|--effects|none"
    OUTPUT "\n7200,2451545\\.08333[0-9]*,moon,-283442095\\.6953761,"
    ERRORS "\\(relativity's law, ")
# The effects beyond point masses: none, or those named, or all this build has (the default).
stf_cli_test(runs_with_point_masses_alone_when_asked
    ARGUMENTS "run|earth-moon|--for|2h|--effects|none"
    OUTPUT "\n7200,2451545\\.08333[0-9]*,moon,-283442095\\.6953761,"
    ERRORS "\\(relativity's law, effects: none, ")
stf_cli_test(runs_with_all_the_effects_when_asked
    ARGUMENTS "run|earth-moon|--for|2h|--effects|all"
    OUTPUT "\n7200,2451545\\.08333[0-9]*,moon,${_moon_after_2h},")
if("figures" IN_LIST STF_EFFECT_LIST)
    stf_cli_test(runs_with_the_effects_it_is_given
        ARGUMENTS "run|earth-moon|--for|2h|--effects|figures"
        OUTPUT "\n7200,2451545\\.08333[0-9]*,moon,-283442095\\.680[0-9]*,"
        ERRORS "\\(relativity's law, effects: figures, ")
    # Two rocks have no shapes: the effect is on, and acts on nothing.
    stf_cli_test(says_no_effect_acts_where_nothing_is_for_it_to_act_on
        ARGUMENTS "run|--file|${_rocks}|--for|1min|--effects|figures"
        ERRORS "effects: none, ")
else()
    stf_cli_test(refuses_effects_this_build_has_not
        ARGUMENTS "run|earth-moon|--effects|figures"
        STATUS 2
        ERRORS "^error: --effects: this build does not have 'figures' \\(stf --version lists those it has\\)\n"
        LINES 0)
endif()
stf_cli_test(prints_one_object_a_line_as_json
    ARGUMENTS "run|earth-moon|--for|1h|--format|json"
    OUTPUT "^{\"time\":0,\"julian_date\":2451545,\"bodies\":\\[{\"key\":\"earth\",\"position\":\\[3543212\\.28[0-9]*,3341164\\.55[0-9]*,-440716\\.23[0-9]*\\],\"velocity\":\\[-7\\.819[0-9]*,8\\.881[0-9]*,0\\.1398[0-9]*\\]},{\"key\":\"moon\",\"position\":\\[[-0-9.e+,]+\\],\"velocity\":\\[[-0-9.e+,]+\\]}\\]}\n{\"time\":3600,\"julian_date\":2451545\\.04166[0-9]*,\"bodies\":\\[{[^\n]*}\\]}\n$"
    NOT_OUTPUT "time_s"
    LINES 2)
stf_cli_test(runs_with_the_inner_loops_asked_for
    ARGUMENTS "run|earth-moon|--for|1h|--simd|scalar"
    OUTPUT "\n3600,2451545\\.04166[0-9]*,moon,-285765086\\.98[0-9]*,"
    ERRORS "^1 step, 60 min simulated \\(relativity's law, effects: [a-z, ]+, inner loops: scalar\\)")
stf_cli_test(runs_with_other_inner_loops_when_asked
    ARGUMENTS "run|earth-moon|--for|1h|--simd|eigen"
    OUTPUT "\n3600,2451545\\.04166[0-9]*,moon,-285765086\\.98[0-9]*,"
    ERRORS "^1 step, 60 min simulated \\(relativity's law, effects: [a-z, ]+, inner loops: eigen\\)")
stf_cli_test(takes_times_in_every_unit
    ARGUMENTS "run|earth-moon|--for|0.5d|--every|21600|--step|30min"
    OUTPUT "\n21600,[^\n]*\n21600,[^\n]*\n43200,[^\n]*\n43200,[^\n]*\n$"
    ERRORS "^24 steps, 12 h simulated"
    LINES 7)
# A year is the astronomers' Julian year of 365.25 days. A thousandth of it is 31557.6 s, which
# four steps of 7887.5 s do not reach; a thousandth of 365 days is 31536 s, which they do.
# A step longer than the system allows is halved until it is short enough, and that is said:
# for the Earth and the Moon, anything from about 3.3 h up becomes 3 h.
stf_cli_test(says_when_the_steps_were_shortened
    ARGUMENTS "run|earth-moon|--for|1d|--step|12h"
    ERRORS "^8 steps, 24 h simulated [^\n]*\nthe steps were shortened: 12 h is too long for this system as it was \\(the last was 3 h\\)\n$")
stf_cli_test(counts_a_year_as_365_days_and_a_quarter
    ARGUMENTS "run|earth-moon|--for|0.001yr|--step|7887.5"
    OUTPUT "\n39437\\.5,[^\n]*\n39437\\.5,[^\n]*\n$"
    ERRORS "^5 steps, "
    LINES 5)
# Steps get shorter as the rocks near each other. Once they are shorter than the time between
# two prints, a step that passes no instant asked for is not printed: 181.875 s here.
stf_cli_test(prints_only_the_steps_that_pass_an_instant
    ARGUMENTS "run|--file|${_rocks}|--for|1d|--every|2.5|--step|60"
    STATUS 3
    OUTPUT "\n180,[^\n]*\n180,[^\n]*\n183\\.75,[^\n]*\n183\\.75,[^\n]*\n185\\.625,"
    LINES 149)
# A step that is far too long even after the engine has shortened it all it will (forty
# halvings: to 9e17 s here): the run says so and stops where it was. A run that is shorter
# than the step asked for is a run all the same.
stf_cli_test(says_when_a_step_is_too_long_to_take
    ARGUMENTS "run|earth-moon|--for|1e18|--step|1e30"
    STATUS 3
    OUTPUT "^${_header}0,2451545,earth,[^\n]*\n0,2451545,moon,[^\n]*\n$"
    ERRORS "^0 steps, [^\n]*\nstopped: a step could not be taken[;] it is too long for this system \\(see --step\\), or two bodies are at the same place\n$")
stf_cli_test(prints_the_start_alone_of_a_run_of_no_length
    ARGUMENTS "run|sun-earth-moon|--for|0"
    OUTPUT "^${_header}0,2451545,sun,[^\n]*\n0,2451545,earth,[^\n]*\n0,2451545,moon,[^\n]*\n$"
    ERRORS "^0 steps, ")

# A scenario of one's own, from a file; and one in which two bodies meet: the run says so,
# prints where it got to and ends with status 3.
stf_cli_test(stops_where_two_bodies_meet
    ARGUMENTS "run|--file|${_rocks}|--for|1d"
    STATUS 3
    OUTPUT "^${_header}0,2451545,a,-5e\\+05,0,0,0,0,0\n0,2451545,b,5e\\+05,0,0,0,0,0\n23[0-9]\\.[0-9]+,2451545\\.002[0-9]+,a,-10000[0-9]\\.[0-9]+,0,0,63[0-9][0-9]\\.[0-9]+,0,0\n23[0-9]\\.[0-9]+,[^\n]*,b,10000[0-9]\\.[0-9]+,0,0,-63[0-9][0-9]\\.[0-9]+,0,0\n$"
    ERRORS "simulated \\(relativity's law, [^\n]*\n(the steps were shortened: [^\n]*\n)?stopped: A and B have met, 3\\.9[0-9] min after the start\n$")
stf_cli_test(runs_a_file_to_the_end_when_nothing_stops_it
    ARGUMENTS "run|--file|${_rocks}|--for|2min|--format|json"
    OUTPUT "^{\"time\":0,[^\n]*\n{\"time\":1[0-9][0-9][.0-9]*,\"julian_date\":[^\n]*\"key\":\"b\"[^\n]*\n$"
    NOT_OUTPUT "stopped")
add_test(NAME cli.a_scenario_kept_in_a_file_runs_as_the_built_in_one
    COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:stf_cli>" -DKEY=sun-earth-moon "-DDIRECTORY=${CMAKE_CURRENT_BINARY_DIR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/same_from_a_file.cmake")
set_tests_properties(cli.a_scenario_kept_in_a_file_runs_as_the_built_in_one PROPERTIES
    LABELS cli
    PASS_REGULAR_EXPRESSION "the same 13 lines")

# --- What it refuses: status 2 for what was asked wrongly, 1 for what could not be done ------
stf_cli_test(refuses_nothing_at_all
    STATUS 2
    ERRORS "^error: no command was given\n\\(stf --help shows what there is\\)\n$"
    LINES 0)
stf_cli_test(refuses_a_command_it_does_not_know
    ARGUMENTS "frobnicate"
    STATUS 2
    ERRORS "^error: unknown command 'frobnicate'\n")
stf_cli_test(refuses_an_option_it_does_not_know
    ARGUMENTS "run|earth-moon|--frob"
    STATUS 2
    ERRORS "^error: unknown option '--frob'\n"
    LINES 0)
stf_cli_test(refuses_an_option_without_its_value
    ARGUMENTS "run|earth-moon|--for"
    STATUS 2
    ERRORS "^error: --for needs a time, like 30d or 3600\n")
stf_cli_test(refuses_a_time_that_is_none
    ARGUMENTS "run|earth-moon|--for|nonsense"
    STATUS 2
    ERRORS "^error: --for needs a time, like 30d or 3600[;] got 'nonsense'\n")
stf_cli_test(refuses_a_time_without_end
    ARGUMENTS "run|earth-moon|--every|inf"
    STATUS 2
    ERRORS "^error: --every needs a time, like 30d or 3600[;] got 'inf'\n")
stf_cli_test(refuses_a_time_its_unit_makes_endless
    ARGUMENTS "run|earth-moon|--for|1e305yr"
    STATUS 2
    ERRORS "^error: --for needs a time, like 30d or 3600[;] got '1e305yr'\n")
stf_cli_test(refuses_a_time_that_is_not_a_number
    ARGUMENTS "run|earth-moon|--for|nand"
    STATUS 2
    ERRORS "^error: --for needs a time, like 30d or 3600[;] got 'nand'\n")
stf_cli_test(refuses_a_time_in_a_unit_it_does_not_know
    ARGUMENTS "run|earth-moon|--every|3fortnights"
    STATUS 2
    ERRORS "^error: --every needs a time, like 30d or 3600[;] got '3fortnights'\n")
stf_cli_test(refuses_a_step_of_no_length
    ARGUMENTS "run|earth-moon|--step|0"
    STATUS 2
    ERRORS "^error: --step needs a time"
    LINES 0)
stf_cli_test(refuses_a_step_backwards
    ARGUMENTS "run|earth-moon|--step|-5"
    STATUS 2
    ERRORS "^error: --step needs a time, like 30d or 3600[;] got '-5'\n")
stf_cli_test(refuses_a_law_it_does_not_know
    ARGUMENTS "run|earth-moon|--model|aristotle"
    STATUS 2
    ERRORS "^error: --model needs relativity or newton[;] got 'aristotle'\n")
stf_cli_test(refuses_a_format_it_does_not_know
    ARGUMENTS "run|earth-moon|--format|xml"
    STATUS 2
    ERRORS "^error: --format needs csv or json[;] got 'xml'\n")
stf_cli_test(refuses_an_effect_it_does_not_know
    ARGUMENTS "run|earth-moon|--effects|magic,figures"
    STATUS 2
    ERRORS "^error: --effects: there is no effect called 'magic' \\(stf --version lists them\\)\n"
    LINES 0)
stf_cli_test(refuses_effects_without_a_list
    ARGUMENTS "run|earth-moon|--effects"
    STATUS 2
    ERRORS "^error: --effects needs all, none or the names of effects\n")
stf_cli_test(refuses_inner_loops_this_build_has_not
    ARGUMENTS "run|earth-moon|--simd|nonsense"
    STATUS 2
    ERRORS "^error: this build has no inner loops called 'nonsense' \\(stf --version lists them\\)\n"
    LINES 0)
stf_cli_test(refuses_to_run_nothing
    ARGUMENTS "run"
    STATUS 2
    ERRORS "^error: run needs a scenario: its key, or --file and a path\n")
stf_cli_test(refuses_two_scenarios_at_once
    ARGUMENTS "run|earth-moon|sun-earth-moon"
    STATUS 2
    ERRORS "^error: one scenario at a time: 'earth-moon' and 'sun-earth-moon' were given\n")
stf_cli_test(refuses_a_key_and_a_file_together
    ARGUMENTS "run|earth-moon|--file|${_rocks}"
    STATUS 2
    ERRORS "^error: run takes a built-in scenario or a file, not both\n")
stf_cli_test(refuses_list_with_anything_after_it
    ARGUMENTS "list|extra"
    STATUS 2
    ERRORS "^error: list takes nothing more[;] got 'extra'\n"
    LINES 0)
stf_cli_test(refuses_scenario_with_two_keys
    ARGUMENTS "scenario|earth-moon|sun-earth-moon"
    STATUS 2
    ERRORS "^error: scenario needs the key of one built-in scenario \\(see stf list\\)\n"
    LINES 0)
stf_cli_test(refuses_a_file_option_without_its_path
    ARGUMENTS "run|--file"
    STATUS 2
    ERRORS "^error: --file needs the path of a scenario file\n")
stf_cli_test(refuses_a_simd_option_without_its_name
    ARGUMENTS "run|earth-moon|--simd"
    STATUS 2
    ERRORS "^error: --simd needs a name \\(see stf --version\\)\n")
stf_cli_test(refuses_scenario_without_a_key
    ARGUMENTS "scenario"
    STATUS 2
    ERRORS "^error: scenario needs the key of one built-in scenario \\(see stf list\\)\n")
stf_cli_test(says_which_scenarios_there_are_when_asked_for_another
    ARGUMENTS "run|nowhere"
    STATUS 1
    ERRORS "^error: unknown scenario 'nowhere'[;] the built-in scenarios are: earth-moon, .*, oj-287\n$"
    LINES 0)
stf_cli_test(says_so_when_a_scenario_to_print_is_not_there
    ARGUMENTS "scenario|nowhere"
    STATUS 1
    ERRORS "^error: unknown scenario 'nowhere'"
    LINES 0)
stf_cli_test(says_so_when_a_file_is_not_there
    ARGUMENTS "run|--file|${CMAKE_CURRENT_BINARY_DIR}/no/such/file.stf"
    STATUS 1
    ERRORS "^error: cannot read the scenario file '[^\n]*no/such/file\\.stf'\n$"
    LINES 0)
stf_cli_test(says_what_is_wrong_with_a_file_that_is_no_scenario
    ARGUMENTS "run|--file|${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
    STATUS 1
    ERRORS "^error: [^\n]*line [0-9]+"
    LINES 0)

# --- Keys with something in them ------------------------------------------------------------
# A body's key is any text on one line, and some of what it may have in it means something
# in a table or in JSON: see awkward_keys.cmake.
add_test(NAME cli.writes_keys_so_that_they_read_back
    COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:stf_cli>" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/awkward"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/awkward_keys.cmake")
set_tests_properties(cli.writes_keys_so_that_they_read_back PROPERTIES LABELS cli PASS_REGULAR_EXPRESSION "as expected")

# --- Driven by another program ---------------------------------------------------------------
# stf serve answers messages on its standard input, a line for a line: what the messages
# mean is the business of the tests of stf.control; here it is that a session at the other
# end of a pipe is one, from the first line to the end of the input.
if(TARGET stf_control)
    set(_sessions "${CMAKE_CURRENT_SOURCE_DIR}/serve")
    set(_serving "^stf ${PROJECT_VERSION}: serving ")

    stf_cli_test(serve.shows_among_the_commands
        ARGUMENTS "--help"
        OUTPUT "\n  serve \\[<key>\\] +Lets another program drive a session.*--file <path>.*--scenarios-dir <path>.*--simd <name>")
    # A request is answered under its id; a notification is done and not answered; a line
    # that is no JSON is said to be none, and the next is answered as if nothing had been.
    stf_cli_test(serve.answers_a_line_with_a_line
        ARGUMENTS "serve|earth-moon"
        INPUT "${_sessions}/plain.jsonl"
        LINES 4
        OUTPUT "^{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"steps\":3,\"time\":10800.0,[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{[^\n]*\"bodies\":\\[\"earth\"\\],\"removed\":\"moon\"}}\n{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":\"last\",\"result\":{[^\n]*\"time\":3600.0,[^\n]*\"steps_taken\":1,[^\n]*\n$"
        ERRORS "${_serving}Earth and Moon on the standard input and output [^\n]*\n$")
    stf_cli_test(serve.ends_when_its_input_does
        ARGUMENTS "serve"
        INPUT "${_sessions}/nothing.jsonl"
        LINES 0
        ERRORS "${_serving}Sun, Earth and Moon on ")
    # MCP as clients of language models speak it today: a handshake, then tools. The tools
    # that need a display are not among them here.
    stf_cli_test(serve.speaks_mcp_with_a_handshake
        ARGUMENTS "serve|earth-moon"
        INPUT "${_sessions}/handshake.jsonl"
        LINES 4
        OUTPUT "^{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"protocolVersion\":\"2025-11-25\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"spacetime-fabric\",[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"tools\":.{\"name\":\"scenarios_list\",[^\n]*{\"name\":\"picture_describe\",[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"content\":.{\"type\":\"text\",\"text\":\"[^\n]*\"structuredContent\":{\"steps\":2,\"time\":7200.0,[^\n]*\"isError\":false}}\n{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":{\"content\":.{\"type\":\"text\",\"text\":\"there is no body with the key [^\n]*\"isError\":true}}\n$"
        NOT_OUTPUT "\"name\":\"(picture_save|panel_list|panel_show|panel_hide|quit|preferences_get|preferences_set)\"")
    # And as its revision of 2026 has it: no handshake, every request saying which revision
    # it is in, and one that names a revision that is none told which there are.
    stf_cli_test(serve.speaks_mcp_without_a_handshake
        ARGUMENTS "serve|earth-moon"
        INPUT "${_sessions}/without_handshake.jsonl"
        LINES 3
        OUTPUT "^{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"supportedVersions\":.\"2026-07-28\",[^\n]*\"resultType\":\"complete\",\"_meta\":{\"io.modelcontextprotocol/serverInfo\":{[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"content\":[^\n]*\"isError\":false,\"resultType\":\"complete\",[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":3,\"error\":{\"code\":-32022,\"message\":\"Unsupported protocol version\",\"data\":{\"supported\":.\"2026-07-28\",[^\n]*\"requested\":\"2031-01-01\"}}}\n$")
    stf_cli_test(serve.serves_a_scenario_file
        ARGUMENTS "serve|--file|${_rocks}"
        INPUT "${_sessions}/state.jsonl"
        LINES 1
        OUTPUT "^{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"scenario\":{\"key\":\"[^\"]*\",\"name\":\"Two rocks\",[^\n]*\"bodies\":.{\"number\":0,\"key\":\"a\","
        ERRORS "${_serving}Two rocks on ")
    # Scenarios are kept where it is told to keep them, and loaded from there by their keys.
    stf_cli_test(serve.keeps_scenarios_where_it_is_told
        ARGUMENTS "serve|earth-moon|--scenarios-dir|${CMAKE_CURRENT_BINARY_DIR}/kept"
        INPUT "${_sessions}/keep.jsonl"
        LINES 3
        OUTPUT "\"result\":{\"file\":\"[^\"]*/kept/kept-by-a-test.stf\",\"key\":\"kept-by-a-test\"}}\n[^\n]*\"kept\":.{\"key\":\"kept-by-a-test\",\"name\":\"Kept by a test\",[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"scenario\":\"kept-by-a-test\",\"name\":\"Kept by a test\",\"changed\":false,")
    # Left to itself it keeps them where the program with the window does, under the user's
    # own directory (which is one of the test's here).
    stf_cli_test(serve.keeps_scenarios_with_the_users_own_unless_told
        ARGUMENTS "serve|earth-moon"
        INPUT "${_sessions}/keep.jsonl"
        LINES 3
        OUTPUT "\"result\":{\"file\":\"[^\"]*home[^\"]*[Ss]pacetime[ -][Ff]abric[^\"]*scenarios[^\"]*kept-by-a-test.stf\",")
    set_tests_properties(cli.serve.keeps_scenarios_with_the_users_own_unless_told PROPERTIES
        ENVIRONMENT "HOME=${CMAKE_CURRENT_BINARY_DIR}/home;XDG_CONFIG_HOME=;APPDATA=${CMAKE_CURRENT_BINARY_DIR}/home")
    stf_cli_test(serve.uses_the_inner_loops_it_is_told
        ARGUMENTS "serve|earth-moon|--simd|scalar"
        INPUT "${_sessions}/state.jsonl"
        LINES 1
        OUTPUT "\"steps_taken\":0,\"paused\":true,")

    # The guide's scenes are views of a session: it is gone through without a window.
    stf_cli_test(serve.goes_through_the_guide
        ARGUMENTS "serve|earth-moon"
        INPUT "${_sessions}/guide.jsonl"
        OUTPUT "^{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"step\":2,\"of\":6,\"title\":\"[^\"]+\",\"text\":\"[^\n]*Earth[^\n]*\",\"fabric\":\"shells\"}}\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{[^\n]*\"fabric\":\"shells\",[^\n]*\n{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"introduction\":[^\n]*\"told_with\":.\"earth\",\"moon\".,\"steps\":[^\n]*\"at\":2}}\n{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":{\"left\":true}}\n{\"jsonrpc\":\"2.0\",\"id\":5,\"error\":{\"code\":1,\"message\":\"the guide is not running: there is nothing to leave\"}}\n$"
        LINES 5)

    # What it cannot serve it says before it reads a line.
    stf_cli_test(serve.refuses_a_scenario_there_is_none_of
        ARGUMENTS "serve|nowhere"
        INPUT "${_sessions}/state.jsonl"
        STATUS 1
        LINES 0
        ERRORS "^error: [^\n]*nowhere")
    stf_cli_test(serve.refuses_a_file_that_is_no_scenario
        ARGUMENTS "serve|--file|${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
        INPUT "${_sessions}/state.jsonl"
        STATUS 1
        LINES 0
        ERRORS "^error: [^\n]*line [0-9]+")
    stf_cli_test(serve.refuses_two_scenarios
        ARGUMENTS "serve|earth-moon|solar-system"
        INPUT "${_sessions}/state.jsonl"
        STATUS 2
        LINES 0
        ERRORS "^error: serve takes one scenario; got 'earth-moon' and 'solar-system'\n")
    stf_cli_test(serve.refuses_a_key_and_a_file
        ARGUMENTS "serve|earth-moon|--file|${_rocks}"
        INPUT "${_sessions}/state.jsonl"
        STATUS 2
        LINES 0
        ERRORS "^error: serve takes a built-in scenario or a file, not both\n")
    stf_cli_test(serve.refuses_an_option_it_does_not_know
        ARGUMENTS "serve|--port|80"
        INPUT "${_sessions}/state.jsonl"
        STATUS 2
        LINES 0
        ERRORS "^error: unknown option '--port'\n")
    stf_cli_test(serve.refuses_inner_loops_there_are_none_of
        ARGUMENTS "serve|--simd|abacus"
        INPUT "${_sessions}/state.jsonl"
        STATUS 2
        LINES 0
        ERRORS "^error: this build has no inner loops called 'abacus'")
    foreach(_option IN ITEMS file scenarios-dir simd)
        stf_cli_test(serve.refuses_${_option}_without_what_it_names
            ARGUMENTS "serve|earth-moon|--${_option}"
            INPUT "${_sessions}/state.jsonl"
            STATUS 2
            LINES 0
            ERRORS "^error: --${_option} needs ")
    endforeach()

    # Every command it offers is in the document that says what there is.
    add_test(NAME cli.serve.documents_every_command
        COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:stf_cli>" "-DINPUT=${_sessions}/commands.jsonl"
            "-DDOCUMENT=${PROJECT_SOURCE_DIR}/docs/AUTOMATION.md" -P "${CMAKE_CURRENT_SOURCE_DIR}/documented.cmake")
    set_tests_properties(cli.serve.documents_every_command PROPERTIES LABELS cli PASS_REGULAR_EXPRESSION "as expected")
else()
    # Built without automation, stf has no such command.
    stf_cli_test(serve.is_not_there_without_automation
        ARGUMENTS "serve"
        STATUS 2
        LINES 0
        ERRORS "^error: unknown command 'serve'\n")
    stf_cli_test(serve.is_not_among_the_commands_without_automation
        ARGUMENTS "--help"
        NOT_OUTPUT "serve")
endif()
