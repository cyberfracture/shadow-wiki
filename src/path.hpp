#pragma once
#include <filesystem>
#include <string_view>
namespace shadowwiki {
inline std::filesystem::path fromUtf8(std::string_view bytes) {
    return std::filesystem::path(std::u8string(bytes.begin(), bytes.end()));
}
} // namespace shadowwiki
