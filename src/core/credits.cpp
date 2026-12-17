// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include "credits_text.hpp"

#include <algorithm>
#include <string>
#include <string_view>

module stf.core;

namespace stf {

namespace {

std::string_view text(std::string_view key) noexcept {
    const auto* found = std::ranges::find(embedded::credit_files, key, &embedded::EmbeddedText::key);
    return found == std::end(embedded::credit_files) ? std::string_view{} : found->content;
}

} // namespace

std::string_view credits() noexcept {
    return text("credits");
}

std::string_view references() noexcept {
    return text("references");
}

std::string_view licence() noexcept {
    return text("licence");
}

std::string_view third_party_notices() noexcept {
    return text("notices");
}

std::string credits_document() {
    constexpr std::string_view rule =
        "\n--------------------------------------------------------------------------------\n\n";
    std::string document;
    document.append(credits()).append(rule);
    document.append(references()).append(rule);
    document.append(third_party_notices()).append(rule);
    document.append("SPACETIME FABRIC'S OWN LICENCE\n\n").append(licence());
    return document;
}

} // namespace stf
