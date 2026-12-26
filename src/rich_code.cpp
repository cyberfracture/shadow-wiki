#include "shadowwiki/rich_blocks.hpp"

#include <cctype>
#include <string_view>

namespace shadowwiki {
namespace {
using namespace nuski;
using namespace nuski::richtext;
using Text = std::string_view;

// Colour the original UTF-8 bytes in place, so clipboard and search offsets
// remain identical to the authored example even when it contains escapes.
struct Token {
    std::size_t length;
    Color ink;
};

std::size_t literal(Text s) {
    for (std::size_t i = 1; i < s.size(); ++i) {
        if (s[i] == '\n')
            return i;
        if (s[i] == s.front())
            return i + 1;
        if (s[i] == '\\')
            ++i;
    }
    return s.size();
}

bool word(char c) {
    return c == '_' || std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 128;
}

bool keyword(Text name) {
    constexpr Text words =
        " alignas auto bool break case catch class const constexpr continue default delete "
        "do double else enum explicit false float for from if import in int long namespace "
        "new noexcept not nullptr override private protected public return sizeof static "
        "static_cast struct switch template throw true try typename unsigned using virtual "
        "void while AND OR OFF ON ifdef endif include pragma def None True False export null ";
    return name.size() < 16 && words.find(" " + std::string(name) + " ") != Text::npos;
}

struct Palette {
    Color body, comment, string, number, reserved, symbol;
    bool hashComments;

    Token next(Text s) const {
        if (s.starts_with("//") || (hashComments && s.front() == '#'))
            return {s.substr(0, s.find('\n')).size(), comment};
        if (s.front() == '"' || s.front() == '\'' || s.front() == '`')
            return {literal(s), string};
        if (!word(s.front()))
            return {1, body};
        std::size_t n = 1;
        while (n < s.size() && word(s[n]))
            ++n;
        if (std::isdigit(static_cast<unsigned char>(s.front())))
            return {n, number};
        if (keyword(s.substr(0, n)))
            return {n, reserved};
        if (n < s.size() && s[n] == '(')
            return {n, symbol};
        return {n, body};
    }
};
} // namespace

void highlightCode(Block &block, const std::string &language, bool dark) {
    const bool hash = language != "cpp" && language != "c" && language != "glsl";
    const Palette palette = dark ? Palette{{220, 228, 242},
                                           {148, 163, 185},
                                           {146, 226, 189},
                                           {255, 201, 139},
                                           {200, 172, 255},
                                           {143, 205, 255},
                                           hash}
                                 : Palette{{32, 47, 71},   {80, 97, 119}, {4, 106, 70}, {148, 63, 8},
                                           {111, 53, 181}, {13, 88, 164}, hash};
    auto &spans = block.spans;
    for (std::size_t at = 0; at < block.text.size();) {
        auto token = palette.next(Text(block.text).substr(at));
        if (spans.empty() || spans.back().style.foreground != token.ink) {
            auto &span = spans.emplace_back();
            span.start = at;
            span.style.foreground = token.ink;
            span.style.fontSizePx = 14;
            span.style.monospace = true;
        }
        spans.back().length += token.length;
        at += token.length;
    }
}
} // namespace shadowwiki
