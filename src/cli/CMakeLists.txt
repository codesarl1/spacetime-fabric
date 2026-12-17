# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# stf: the engine from the command line, without a window or a GPU.
add_executable(stf_cli main.cpp)
set_target_properties(stf_cli PROPERTIES OUTPUT_NAME stf)
target_link_libraries(stf_cli PRIVATE stf::engine Eigen3::Eigen)
# `stf serve`: a session driven through the standard input and output.
if(STF_AUTOMATION)
    target_sources(stf_cli PRIVATE serve.cpp)
    target_link_libraries(stf_cli PRIVATE stf::control stf::view)
    target_compile_definitions(stf_cli PRIVATE STF_HAS_AUTOMATION=1)
endif()
stf_configure_target(stf_cli)
