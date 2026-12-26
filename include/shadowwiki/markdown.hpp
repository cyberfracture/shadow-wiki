#pragma once
#include <nlohmann/json.hpp>
#include <shadowwiki/source.hpp>
#include <string_view>

namespace shadowwiki {
nlohmann::json parseMarkdown(std::string_view relativePath, std::string_view text);
nlohmann::json catalog(const std::filesystem::path &directory);
Profile markdownProfile();
} // namespace shadowwiki
