# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# What a test's output is expected to hold (PASS_REGULAR_EXPRESSION) is a list to CTest: the
# test passes if its output matches any one of the patterns in it. A semicolon inside what was
# meant as one pattern therefore makes it several, each a fragment that is far easier to
# match, and the test passes when it should not.
#
# stf_check_test_patterns(<directory>) looks at every test defined in that directory and below
# and stops the configuration if one of them expects more than one pattern. Where the output
# has a semicolon, write [;] in the pattern: CMake does not split a list inside brackets, and
# to the pattern it is a semicolon.
function(stf_check_test_patterns directory)
    get_property(_tests DIRECTORY "${directory}" PROPERTY TESTS)
    foreach(_test IN LISTS _tests)
        get_property(_patterns TEST "${_test}" DIRECTORY "${directory}" PROPERTY PASS_REGULAR_EXPRESSION)
        list(LENGTH _patterns _count)
        if(_count GREATER 1)
            message(FATAL_ERROR
                "Test ${_test} expects ${_count} patterns, any one of which lets it pass:\n"
                "  ${_patterns}\n"
                "If that is one pattern with semicolons in it, write [;] for each of them.")
        endif()
    endforeach()
    get_property(_subdirectories DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(_subdirectory IN LISTS _subdirectories)
        stf_check_test_patterns("${_subdirectory}")
    endforeach()
endfunction()
