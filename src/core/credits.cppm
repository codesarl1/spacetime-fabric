// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Who made the program and with what: the credits, the scientific references, the program's
// own licence, and the licences of the open-source code compiled into it. The texts are the
// files CREDITS.md, docs/REFERENCES.md and LICENSE, and the THIRD_PARTY_NOTICES.txt made for
// this build (cmake/Credits.cmake), compiled in so that every program built on the engine
// can show them.
module;

#include <string>
#include <string_view>

export module stf.core:credits;

export namespace stf {

/// Who made Spacetime Fabric and how, a note on how far its physics can be trusted, and the
/// open-source projects and data it is built on (CREDITS.md).
[[nodiscard]] std::string_view credits() noexcept;

/// The sources of every equation, constant and measurement the engine uses
/// (docs/REFERENCES.md).
[[nodiscard]] std::string_view references() noexcept;

/// Spacetime Fabric's own licence, the Mozilla Public License 2.0 (LICENSE).
[[nodiscard]] std::string_view licence() noexcept;

/// The name, licence and full licence text of every open-source component compiled into
/// this build (THIRD_PARTY_NOTICES.txt).
[[nodiscard]] std::string_view third_party_notices() noexcept;

/// All four, one after the other under headings: what `--credits` prints.
[[nodiscard]] std::string credits_document();

} // namespace stf
