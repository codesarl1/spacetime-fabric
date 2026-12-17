// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <string_view>

export module stf.core:version;

export namespace stf {

/// The project version, as set in the top-level CMakeLists.txt (for example "0.1.0").
[[nodiscard]] std::string_view version() noexcept;

} // namespace stf
