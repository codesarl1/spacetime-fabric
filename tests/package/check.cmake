# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The engine as someone else gets it: installed, moved to another place, and used from there
# by a project that knows nothing of this one's build (examples/).
#
#   cmake -DBUILD_DIR=<this project's build> -DSOURCE_DIR=<this project> -DWORK=<a directory to use>
#         -DCONFIG=<build type> -DGENERATOR=<generator> -DC_COMPILER=<path> -DCXX_COMPILER=<path>
#         [-DTOOLCHAIN=<file>] [-DPYTHON=<interpreter>] [-DSHARED=ON] [-DFP_FLAG=<flag>]
#         [-DKERNELS=<list as a|b|c>] [-DSTATIC_RUNTIME=ON] -P check.cmake
#
# Prints "an outside project builds against the installed engine" if all of it works.
function(run what)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE _status OUTPUT_VARIABLE _output ERROR_VARIABLE _errors)
    if(NOT _status EQUAL 0)
        message(FATAL_ERROR "${what} ended with status ${_status}.\n--- printed:\n${_output}--- said:\n${_errors}")
    endif()
    set(output "${_output}" PARENT_SCOPE)
endfunction()

function(expect what pattern)
    if(NOT output MATCHES "${pattern}")
        message(FATAL_ERROR "${what} did not print: ${pattern}\n--- printed:\n${output}")
    endif()
endfunction()

file(REMOVE_RECURSE "${WORK}")
run("Installing" "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --config "${CONFIG}" --prefix "${WORK}/installed")

# It can be moved, and used where this project's sources are not: nothing in it says where
# it was built or where it was put first. With one exception that is CMake's own: beside each
# module's installed interface it records where that file was when the library was built
# (cxx-modules/target-*.cmake). Those records are made to point nowhere here, to show that
# nothing reads them.
file(RENAME "${WORK}/installed" "${WORK}/moved")
set(_prefix "${WORK}/moved")
file(GLOB_RECURSE _package_files "${_prefix}/lib/cmake/*.cmake")
if(NOT _package_files)
    message(FATAL_ERROR "No package files under ${_prefix}/lib/cmake")
endif()
foreach(_file IN LISTS _package_files)
    file(READ "${_file}" _text)
    if(_file MATCHES "/cxx-modules/target-[^/]*\\.cmake$")
        string(REPLACE "${SOURCE_DIR}/" "/not/where/it/was/built/" _text "${_text}")
        file(WRITE "${_file}" "${_text}")
    endif()
    foreach(_place IN ITEMS "${SOURCE_DIR}" "${BUILD_DIR}" "${WORK}/installed")
        string(FIND "${_text}" "${_place}" _found)
        if(NOT _found EQUAL -1)
            message(FATAL_ERROR "${_file} names ${_place}: the package could not be moved")
        endif()
    endforeach()
endforeach()
foreach(_needed IN ITEMS include/stf/stf.h include/stf/eigen3/Eigen/Core lib/cmake/SpacetimeFabric/SpacetimeFabricConfig.cmake
                         lib/cmake/SpacetimeFabric/modules/engine/engine.cppm)
    if(NOT EXISTS "${_prefix}/${_needed}")
        message(FATAL_ERROR "Not installed: ${_needed}")
    endif()
endforeach()

# The examples, as a project of their own.
set(_configure "${CMAKE_COMMAND}" -S "${SOURCE_DIR}/examples" -B "${WORK}/build" -G "${GENERATOR}"
    "-DCMAKE_BUILD_TYPE=${CONFIG}" "-DCMAKE_PREFIX_PATH=${_prefix}"
    "-DCMAKE_C_COMPILER=${C_COMPILER}" "-DCMAKE_CXX_COMPILER=${CXX_COMPILER}")
if(TOOLCHAIN)
    list(APPEND _configure "-DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN}")
endif()
# On Windows a program and the libraries it links have to use the same C runtime: the
# engine's, if it was built with the static one.
if(STATIC_RUNTIME)
    list(APPEND _configure "-DSTF_STATIC_RUNTIME=ON")
endif()
run("Configuring the examples" ${_configure})

# The rule the engine's arithmetic is compiled by (no multiply and add fused into one
# operation, see ARCHITECTURE.md) goes with its modules: whatever of the outside project
# is compiled as C++ with them, and the modules' interfaces themselves, are compiled by it.
if(FP_FLAG AND GENERATOR MATCHES "Ninja")
    file(STRINGS "${WORK}/build/build.ninja" _compiled REGEX "^  FLAGS = .*-std=(c|gnu)\\+\\+")
    list(LENGTH _compiled _count)
    if(_count LESS 3)
        message(FATAL_ERROR "Expected the examples to compile C++ in several places; found ${_count}")
    endif()
    foreach(_flags IN LISTS _compiled)
        string(FIND "${_flags}" "${FP_FLAG}" _found)
        if(_found EQUAL -1)
            message(FATAL_ERROR "Compiled without ${FP_FLAG}: ${_flags}")
        endif()
        string(FIND "${_flags}" "-Werror" _found)
        if(NOT _found EQUAL -1)
            message(FATAL_ERROR "This project's warnings were handed to the outside one: ${_flags}")
        endif()
    endforeach()
endif()

# What the package says of itself.
if(KERNELS)
    file(WRITE "${WORK}/ask/CMakeLists.txt" "cmake_minimum_required(VERSION 3.30)\nproject(ask LANGUAGES NONE)\n"
        "find_package(SpacetimeFabric 0.1 REQUIRED)\n"
        "list(JOIN SpacetimeFabric_KERNELS \"|\" _kernels)\n"
        "message(STATUS \"kernels: \${_kernels}.\")\n"
        "message(STATUS \"compiler: \${SpacetimeFabric_CXX_COMPILER_ID} \${SpacetimeFabric_CXX_COMPILER_VERSION}.\")\n"
        "foreach(_target IN ITEMS stf::c stf::engine stf::core stf::kernels stf::dynamics stf::scenario stf::spacetime stf::sim stf::eigen)\n"
        "    if(NOT TARGET \${_target})\n        message(FATAL_ERROR \"no target \${_target}\")\n    endif()\nendforeach()\n")
    run("Asking the package" "${CMAKE_COMMAND}" -S "${WORK}/ask" -B "${WORK}/ask/build" -G "${GENERATOR}" "-DCMAKE_PREFIX_PATH=${_prefix}")
    string(FIND "${output}" "kernels: ${KERNELS}." _found)
    if(_found EQUAL -1)
        message(FATAL_ERROR "The package does not say that its kernels are ${KERNELS}:\n${output}")
    endif()
    if(NOT output MATCHES "compiler: [A-Za-z]+ [0-9]+\\.[0-9.]+\\.")
        message(FATAL_ERROR "The package does not say which compiler built it:\n${output}")
    endif()
endif()

run("Building the examples" "${CMAKE_COMMAND}" --build "${WORK}/build")

run("The C++ example" "${WORK}/build/clocks")
expect("The C++ example" "^Sun, Earth and Moon, 30 d later \\(720 steps\\)\n  the clock of the Sun +runs slow by [0-9.]+e-14 [^\n]*\n  the clock of the Earth +runs slow by 1\\.5[0-9]+e-08 and has lost 39\\.[0-9]+ ms\n")
# The energy changes by its rounding at most, which can be nothing at all.
expect("The C++ example" "the energy changed by (0\\.0e\\+00|-?[0-9.]+e-1[5-9]) of its size\n$")
run("The C example" "${WORK}/build/moon")
expect("The C example" "^Earth and Moon, in steps of 3600 s\n")
# The Earth's moving axis changes the energy of the Earth and the Moon by about 1e-13 a month.
expect("The C example" "\n 28 +4046[0-9][0-9]\\.[0-9]+ +[-+][0-9.]+\nthe energy changed by (0\\.0e\\+00|-?[0-9.]+e-1[3-9]) of its size\n$")
set(_static "${output}")
if(SHARED)
    if(CMAKE_HOST_WIN32)
        # A program finds its DLLs beside it or on the search path: there the library is
        # installed in bin, as programs that use it are told to do.
        set(ENV{PATH} "${_prefix}/bin;$ENV{PATH}")
    endif()
    run("The C example with the shared library" "${WORK}/build/moon_shared")
    if(NOT output STREQUAL _static)
        message(FATAL_ERROR "The shared library gives other numbers than the static one.\n--- static:\n${_static}--- shared:\n${output}")
    endif()
    if(PYTHON)
        file(GLOB _library "${_prefix}/lib/libstf.dylib" "${_prefix}/lib/libstf.so" "${_prefix}/bin/stf.dll")
        run("The Python example" "${PYTHON}" -I "${SOURCE_DIR}/examples/python/shells.py" ${_library})
        expect("The Python example" "^Earth and Moon: 2 bodies\nafter 27\\.3 d the Moon is 40[0-9] [0-9][0-9][0-9] km from the Earth\nshell of 1\\.0e-10: [0-9]+ corners, all between 44 [0-9][0-9][0-9] and 44 [0-9][0-9][0-9] km from the Earth\n$")
    endif()
endif()

# And the program that was installed with it: with point masses, where the digits are the
# same whichever effects the build has.
file(GLOB _stf "${_prefix}/bin/stf" "${_prefix}/bin/stf.exe")
run("The installed stf" ${_stf} run earth-moon --for 2h --effects none)
expect("The installed stf" "\n7200,2451545\\.08333[0-9]*,moon,-283442095\\.6953761,")

file(REMOVE_RECURSE "${WORK}")
message(STATUS "an outside project builds against the installed engine")
