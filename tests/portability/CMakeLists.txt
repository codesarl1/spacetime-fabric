# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

# The canary: one file that uses every C++23 feature the code base is allowed to rely on.
# If a platform's compiler or standard library lacks one of them, this is what fails first,
# with an obvious cause, instead of something deep inside a physics module.
stf_add_test(stf_portability_tests
    SOURCES
        cxx23_subset.cpp)
