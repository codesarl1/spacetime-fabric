// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The part of Markdown the program's own documents are written in (CREDITS.md,
// docs/REFERENCES.md), drawn with Dear ImGui: headings, paragraphs, lists, a line across,
// blocks of code, **strong** and *emphasised* words, `code`, and links, written
// [so](https://...) or as a bare address, which open in the browser. A link to another file of
// the project is shown as its words. What is not in that part is shown as it is written.

module;

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module stf.ui;

import :widgets;

namespace stf::ui {

namespace {

enum class Look : std::uint8_t { plain, strong, emphasis, code, link };

// Text of one look. A link's text has its address.
struct Piece {
    std::string text;
    Look look = Look::plain;
    std::string address;
};

// What is kept on one line: pieces with no space between them ("**Eigen**," is two).
using Word = std::vector<Piece>;

enum class Kind : std::uint8_t { heading, paragraph, item, code, rule };

struct Block {
    Kind kind = Kind::paragraph;
    int level = 0;      // a heading's, from 1; how deep a list item is, from 0
    std::string marker; // a numbered item's number ("3."); empty: a bullet
    std::string text;   // as written, the lines of a paragraph or an item joined
    std::vector<Word> words;
};

Block block_of(Kind kind, std::string_view text = {}, int level = 0, std::string_view marker = {}) {
    return {.kind = kind, .level = level, .marker = std::string(marker), .text = std::string(text), .words = {}};
}

bool is_address(std::string_view text) {
    return text.starts_with("https://") || text.starts_with("http://");
}

// The pieces of a paragraph's text, each of one look; their text still has its spaces.
std::vector<Piece> pieces_of(std::string_view text) {
    std::vector<Piece> pieces;
    bool strong = false;
    bool emphasis = false;
    std::string current;
    const auto look = [&] { return strong ? Look::strong : emphasis ? Look::emphasis : Look::plain; };
    const auto finish = [&] {
        if (!current.empty()) {
            pieces.push_back({.text = std::move(current), .look = look(), .address = {}});
            current.clear();
        }
    };
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (c == '\\' && i + 1 < text.size() && std::ispunct(static_cast<unsigned char>(text[i + 1])) != 0) {
            current += text[i + 1]; // written to be taken as it is
            i += 2;
            continue;
        }
        // A mark that opens something counts only if something later closes it.
        if (text.substr(i, 2) == "**" && (strong || text.find("**", i + 2) != std::string_view::npos)) {
            finish();
            strong = !strong;
            i += 2;
            continue;
        }
        if (c == '*' && (emphasis || text.find('*', i + 1) != std::string_view::npos)) {
            finish();
            emphasis = !emphasis;
            ++i;
            continue;
        }
        if (c == '`') {
            if (const std::size_t end = text.find('`', i + 1); end != std::string_view::npos) {
                finish();
                pieces.push_back(
                    {.text = std::string(text.substr(i + 1, end - i - 1)), .look = Look::code, .address = {}});
                i = end + 1;
                continue;
            }
        }
        if (c == '[') {
            // "[1] see [the source](https://...)": the first bracket is not a link's.
            const std::size_t middle = text.find(']', i);
            const std::size_t end = middle == std::string_view::npos || text.substr(middle, 2) != "]("
                                        ? std::string_view::npos
                                        : text.find(')', middle + 2);
            if (end != std::string_view::npos) {
                finish();
                const std::string_view words = text.substr(i + 1, middle - i - 1);
                const std::string_view address = text.substr(middle + 2, end - middle - 2);
                // Another file of the project is not somewhere to go from here: its name is said.
                pieces.push_back({.text = std::string(words),
                                  .look = is_address(address) ? Look::link : look(),
                                  .address = is_address(address) ? std::string(address) : std::string()});
                i = end + 1;
                continue;
            }
        }
        current += c;
        ++i;
    }
    finish();
    return pieces;
}

// Adds a piece of a word to it; a bare address in it becomes a link, without what punctuates
// the sentence after it.
void add_piece(Word& word, std::string_view text, Look look, const std::string& address) {
    const std::size_t at = look == Look::link || look == Look::code
                               ? std::string_view::npos
                               : std::min(text.find("https://"), text.find("http://"));
    if (at == std::string_view::npos) {
        word.push_back({.text = std::string(text), .look = look, .address = address});
        return;
    }
    std::size_t end = text.size();
    const bool has_bracket = text.substr(at).find('(') != std::string_view::npos;
    while (end > at &&
           (std::string_view(".,;:!?'\"").contains(text[end - 1]) || (text[end - 1] == ')' && !has_bracket))) {
        --end;
    }
    if (at > 0) {
        word.push_back({.text = std::string(text.substr(0, at)), .look = look, .address = {}});
    }
    const std::string bare(text.substr(at, end - at));
    word.push_back({.text = bare, .look = Look::link, .address = bare});
    if (end < text.size()) {
        word.push_back({.text = std::string(text.substr(end)), .look = look, .address = {}});
    }
}

std::vector<Word> words_of(std::string_view text) {
    std::vector<Word> words;
    Word word;
    for (const Piece& piece : pieces_of(text)) {
        std::size_t start = 0;
        for (std::size_t i = 0; i <= piece.text.size(); ++i) {
            if (i < piece.text.size() && piece.text[i] != ' ') {
                continue;
            }
            if (i > start) {
                add_piece(word, std::string_view(piece.text).substr(start, i - start), piece.look, piece.address);
            }
            if (i < piece.text.size() && !word.empty()) {
                words.push_back(std::move(word));
                word.clear();
            }
            start = i + 1;
        }
    }
    if (!word.empty()) {
        words.push_back(std::move(word));
    }
    return words;
}

std::vector<Block> blocks_of(std::string_view text) {
    std::vector<Block> blocks;
    bool continues = false; // the last block is a paragraph or an item that the next line goes on
    bool in_code = false;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        const std::size_t indent = std::min(line.find_first_not_of(' '), line.size());
        const std::string_view trimmed = line.substr(indent);
        if (in_code) {
            if (trimmed.starts_with("```")) {
                in_code = false;
            } else {
                blocks.back().text += std::string(line) + '\n';
            }
            continue;
        }
        if (trimmed.empty()) {
            continues = false;
            continue;
        }
        if (trimmed.starts_with("```")) {
            blocks.push_back(block_of(Kind::code));
            in_code = true;
            continues = false;
            continue;
        }
        const std::size_t hashes = std::min(trimmed.find_first_not_of('#'), trimmed.size());
        if (indent == 0 && hashes >= 1 && hashes <= 6 && trimmed.substr(hashes).starts_with(' ')) {
            blocks.push_back(block_of(Kind::heading, trimmed.substr(hashes + 1), static_cast<int>(hashes)));
            continues = false;
            continue;
        }
        if (trimmed == "---" || trimmed == "***" || trimmed == "___") {
            blocks.push_back(block_of(Kind::rule));
            continues = false;
            continue;
        }
        const std::size_t digits = std::min(trimmed.find_first_not_of("0123456789"), trimmed.size());
        const bool bullet = trimmed.starts_with("- ") || trimmed.starts_with("* ") || trimmed.starts_with("+ ");
        // As in CommonMark, numbering breaks into running text only from 1: "  061102. (The"
        // on the second line of a reference goes on with it.
        const bool numbered = digits > 0 && digits <= 9 && trimmed.substr(digits).starts_with(". ") &&
                              (!continues || trimmed.starts_with("1. "));
        if (bullet || numbered) {
            const std::size_t marker = bullet ? 1 : digits + 1;
            blocks.push_back(block_of(Kind::item, trimmed.substr(marker + 1), static_cast<int>(indent / 2),
                                      numbered ? trimmed.substr(0, marker) : std::string_view()));
            continues = true;
            continue;
        }
        if (continues) {
            blocks.back().text += ' ';
            blocks.back().text += trimmed;
        } else {
            blocks.push_back(block_of(Kind::paragraph, trimmed));
            continues = true;
        }
    }
    for (Block& block : blocks) {
        if (block.kind != Kind::code && block.kind != Kind::rule) {
            block.words = words_of(block.text);
        }
    }
    return blocks;
}

// Without an italic cut, emphasis is a warmer white than the text around it: blue is for links.
constexpr ImU32 emphasis_color = IM_COL32(230, 215, 190, 255);
constexpr ImU32 code_color = IM_COL32(235, 200, 140, 255);

// The heavier cut, at the size of the text around it.
struct Strong {
    explicit Strong(bool on) : on_(on) {
        if (on_) {
            ImGui::PushFont(heading_font(), 0.0F);
        }
    }
    ~Strong() {
        if (on_) {
            ImGui::PopFont();
        }
    }
    Strong(const Strong&) = delete;
    Strong& operator=(const Strong&) = delete;

private:
    bool on_;
};

float width_of(const Piece& piece) {
    const Strong strong(piece.look == Look::strong);
    return ImGui::CalcTextSize(piece.text.data(), piece.text.data() + piece.text.size()).x;
}

void draw(const Piece& piece, int& links) {
    const char* begin = piece.text.data();
    const char* end = begin + piece.text.size();
    switch (piece.look) {
    case Look::plain:
        ImGui::TextUnformatted(begin, end);
        break;
    case Look::strong: {
        const Strong strong(true);
        ImGui::TextUnformatted(begin, end);
        break;
    }
    case Look::emphasis:
    case Look::code:
        ImGui::PushStyleColor(ImGuiCol_Text, piece.look == Look::code ? code_color : emphasis_color);
        ImGui::TextUnformatted(begin, end);
        ImGui::PopStyleColor();
        break;
    case Look::link:
        ImGui::PushID(links++); // the same words may link twice
        ImGui::TextLinkOpenURL(piece.text.c_str(), piece.address.c_str());
        ImGui::PopID();
        ImGui::SetItemTooltip("%s", piece.address.c_str());
        break;
    }
}

// The words one after the other, on as many lines as it takes: a word that does not fit on
// a line begins the next one, at the left edge in force (ImGui::Indent).
void flow(const std::vector<Word>& words, int& links) {
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    const float space = ImGui::CalcTextSize(" ").x;
    bool first = true;
    for (const Word& word : words) {
        float width = 0.0F;
        for (const Piece& piece : word) {
            width += width_of(piece);
        }
        if (!first && ImGui::GetItemRectMax().x + space + width <= right) {
            ImGui::SameLine(0.0F, space);
        }
        first = false;
        for (std::size_t p = 0; p < word.size(); ++p) {
            if (p > 0) {
                ImGui::SameLine(0.0F, 0.0F);
            }
            draw(word[p], links);
        }
    }
}

} // namespace

void markdown(std::string_view document) {
    // Read once for each document (they are the program's own, and live as long as it).
    static std::map<const char*, std::vector<Block>> read;
    auto found = read.find(document.data());
    if (found == read.end()) {
        found = read.emplace(document.data(), blocks_of(document)).first;
    }

    int links = 0;
    bool first = true;
    Kind previous = Kind::paragraph;
    for (const Block& block : found->second) {
        // A blank line's worth between blocks, except between the items of one list.
        if (!first && !(block.kind == Kind::item && previous == Kind::item)) {
            ImGui::Spacing();
            ImGui::Spacing();
        }
        first = false;
        previous = block.kind;
        switch (block.kind) {
        case Kind::heading: {
            if (block.level <= 2) {
                ImGui::Spacing();
            }
            const float size = block.level == 1 ? 1.45F : block.level == 2 ? 1.2F : 1.0F;
            ImGui::PushFont(heading_font(), size * ImGui::GetStyle().FontSizeBase);
            flow(block.words, links);
            ImGui::PopFont();
            if (block.level == 1) {
                ImGui::Separator();
            }
            break;
        }
        case Kind::paragraph:
            flow(block.words, links);
            break;
        case Kind::item: {
            // The bullet or number, then the words, whose further lines begin under the first
            // word rather than under the bullet.
            const float depth = ImGui::GetStyle().IndentSpacing * static_cast<float>(block.level);
            const float space = ImGui::CalcTextSize(" ").x;
            const float hang = block.marker.empty() ? ImGui::GetFontSize() + 2.0F * ImGui::GetStyle().FramePadding.x
                                                    : ImGui::CalcTextSize(block.marker.c_str()).x + space;
            if (depth > 0.0F) {
                ImGui::Indent(depth); // (Indent(0) would indent by the default step)
            }
            if (block.marker.empty()) {
                ImGui::Bullet(); // and goes on on the same line, as far on as the hang
            } else {
                ImGui::TextUnformatted(block.marker.c_str());
                ImGui::SameLine(0.0F, space);
            }
            ImGui::Indent(hang); // where the first word already is
            flow(block.words, links);
            ImGui::Unindent(hang);
            if (depth > 0.0F) {
                ImGui::Unindent(depth);
            }
            break;
        }
        case Kind::code:
            ImGui::PushStyleColor(ImGuiCol_Text, code_color);
            ImGui::TextUnformatted(block.text.data(), block.text.data() + block.text.size());
            ImGui::PopStyleColor();
            break;
        case Kind::rule:
            ImGui::Separator();
            break;
        }
    }
}

} // namespace stf::ui
