# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The engine's C interface (include/stf/stf.h): against the engine itself from C++, and used
# from a program in C, with the static library and with the shared one.
stf_add_test(stf_capi_tests
    SOURCES
        test_capi.cpp
        test_capi_changes.cpp
        test_capi_field.cpp
    DEPS
        stf::c
        stf::engine
        Eigen3::Eigen)

# stf_add_c_program(<name> <library>): test_c.c as a program of its own, in C11 without
# extensions and with the warnings our own code is held to.
function(stf_add_c_program name library)
    add_executable(${name} test_c.c)
    target_link_libraries(${name} PRIVATE ${library})
    if(UNIX AND NOT APPLE)
        target_link_libraries(${name} PRIVATE m)
    endif()
    set_target_properties(${name} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    if(NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
        if(STF_WARNINGS_AS_ERRORS)
            target_compile_options(${name} PRIVATE -Werror)
        endif()
    endif()
    stf_apply_sanitizers(${name})
endfunction()

stf_add_c_program(stf_capi_c_test stf::c)
add_test(NAME capi.a_program_in_c_uses_the_static_library COMMAND stf_capi_c_test)
set_tests_properties(capi.a_program_in_c_uses_the_static_library PROPERTIES
    LABELS capi
    PASS_REGULAR_EXPRESSION "^0 failure\\(s\\)\n$")

if(TARGET stf_c_shared)
    stf_add_c_program(stf_capi_c_shared_test stf::c_shared)
    add_test(NAME capi.a_program_in_c_uses_the_shared_library COMMAND stf_capi_c_shared_test)
    set_tests_properties(capi.a_program_in_c_uses_the_shared_library PROPERTIES
        LABELS capi
        PASS_REGULAR_EXPRESSION "^0 failure\\(s\\)\n$")
    if(WIN32)
        # Windows looks for a program's DLLs beside it and on the search path; the library is
        # built in another directory. (Without it, Windows shows a dialog and the test waits.)
        set_tests_properties(capi.a_program_in_c_uses_the_shared_library PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:stf_c_shared>")
    endif()

    # What the shared library shows of itself is the interface and nothing of the engine
    # behind it. (Where the linker is told so: see src/capi/CMakeLists.txt.)
    if(UNIX AND CMAKE_NM)
        add_test(NAME capi.the_shared_library_shows_only_its_interface
            COMMAND ${CMAKE_COMMAND}
                "-DLIBRARY=$<TARGET_FILE:stf_c_shared>"
                "-DNM=${CMAKE_NM}"
                "-DHEADER=${PROJECT_SOURCE_DIR}/include/stf/stf.h"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/check_exports.cmake")
        set_tests_properties(capi.the_shared_library_shows_only_its_interface PROPERTIES
            LABELS capi
            PASS_REGULAR_EXPRESSION "every function of the header, and nothing else")
    endif()

    # And from a language that is neither C nor C++. A library built with the sanitizers
    # cannot be loaded into a program that was not.
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND AND NOT STF_SANITIZERS_USED)
        add_test(NAME capi.python_uses_the_shared_library
            COMMAND ${Python3_EXECUTABLE} -I "${PROJECT_SOURCE_DIR}/examples/python/shells.py" "$<TARGET_FILE:stf_c_shared>")
        set_tests_properties(capi.python_uses_the_shared_library PROPERTIES
            LABELS capi
            PASS_REGULAR_EXPRESSION "Earth and Moon: 2 bodies.*after 27\\.3 d the Moon is 40[0-9] [0-9][0-9][0-9] km from the Earth.*shell of 1\\.0e-10: [0-9]+ corners, all between 4[0-9] [0-9][0-9][0-9] and 4[0-9] [0-9][0-9][0-9] km from the Earth")
    endif()
endif()
