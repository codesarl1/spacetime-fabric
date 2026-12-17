# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The credits, references and licences, compiled in (see credits.cppm).
stf_embed_text("${CMAKE_CURRENT_BINARY_DIR}/generated/credits_text.hpp"
    NAMESPACE stf::embedded
    ARRAY credit_files
    FILES
        "credits=${PROJECT_SOURCE_DIR}/CREDITS.md"
        "references=${PROJECT_SOURCE_DIR}/docs/REFERENCES.md"
        "licence=${PROJECT_SOURCE_DIR}/LICENSE"
        "notices=${STF_THIRD_PARTY_NOTICES}")

stf_add_library(core
    MODULES
        core.cppm
        constants.cppm
        credits.cppm
        numerics.cppm
        ppn.cppm
        soa.cppm
        time.cppm
        types.cppm
        version.cppm
    SOURCES
        credits.cpp
        time.cpp
        version.cpp
    DEPS
        Eigen3::Eigen)

target_compile_definitions(stf_core PRIVATE STF_VERSION_STRING="${PROJECT_VERSION}")
# (For building it here only: an installed copy's interface needs none of it.)
target_include_directories(stf_core PRIVATE "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>")
