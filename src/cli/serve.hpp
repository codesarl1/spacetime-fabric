// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// stf serve: see serve.cpp. Only in builds with the automation module (STF_AUTOMATION).
#pragma once

#include <span>
#include <string_view>

namespace stf::cli {

/// Serves a session to another program through the standard input and output until the
/// input ends. `arguments` is what followed "serve" on the command line. Returns the status
/// the program ends with: 0, or 1 if the scenario cannot be had, or 2 if asked wrongly (with
/// the reason in `error`'s place: printed here).
int serve(std::span<const std::string_view> arguments);

} // namespace stf::cli
