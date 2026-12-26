#pragma once

#include <nlohmann/json_fwd.hpp>
#include <nuski/richtext/document.h>

#include <map>

namespace shadowwiki {

struct RichArticle {
    nuski::richtext::RichDocument body;
    std::map<std::string, std::size_t> targets;
    std::map<std::size_t, std::string> sections, code;
};

RichArticle formatArticle(const nlohmann::json &page, bool dark);
void highlightCode(nuski::richtext::Block &block, const std::string &language, bool dark);

} // namespace shadowwiki
