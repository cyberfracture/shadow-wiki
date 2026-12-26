#include "shadowwiki/source.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <nuski/core/process.h>
#include <nuski/desktop/open_external.h>
#include <string_view>
#include <vector>
namespace shadowwiki {
namespace {
namespace fs = std::filesystem;
std::string utf8(const fs::path &path) {
    const auto bytes = path.u8string();
    return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}

fs::path native(std::string_view text) { return fs::path(std::u8string(text.begin(), text.end())); }

fs::path setting(const char *name, const fs::path &fallback = {}) {
#ifdef _MSC_VER
    wchar_t *value = nullptr;
    std::size_t length{};
    const auto error = _wdupenv_s(&value, &length, native(name).c_str());
    const std::unique_ptr<wchar_t, decltype(&std::free)> storage(value, std::free);
    if (!error && length > 1)
        return value;
#else
    if (const auto *value = std::getenv(name); value && *value)
        return native(value);
#endif
    return fallback;
}

} // namespace
namespace {
bool textSource(const fs::path &path, bool explicitEditor) {
    // An association for a script can run it. Only send those files to an
    // explicitly configured editor, never to a desktop handler.
    constexpr std::string_view extensions[] = {".md",    ".markdown", ".txt", ".json", ".ini",  ".toml",
                                               ".cmake", ".cpp",      ".c",   ".cc",   ".hpp",  ".h",
                                               ".hh",    ".hxx",      ".mm",  ".inl",  ".vert", ".frag",
                                               ".glsl",  ".comp",     ".inc", ".mesh", ".task"};
    auto suffix = utf8(path.extension());
    std::transform(suffix.begin(), suffix.end(), suffix.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    if (suffix == ".py" || suffix == ".tmpl")
        return explicitEditor;
    return std::find(std::begin(extensions), std::end(extensions), suffix) != std::end(extensions);
}

std::vector<std::string> editorArguments(const fs::path &editor, const std::string &file, int line) {
    if (line <= 0)
        return {file};
    const auto name = utf8(editor.stem());
    if (name == "code" || name == "code-insiders" || name == "codium")
        return {"--goto", file + ":" + std::to_string(line)};
    return {"+" + std::to_string(line), file};
}
} // namespace

bool openSource(const fs::path &path, int line) {
    std::error_code error;
    if (!path.is_absolute() || !fs::is_regular_file(path, error) || fs::canonical(path, error) != path)
        return false;
    const auto editor = setting("SHADOW_WIKI_EDITOR");
    if (!textSource(path, !editor.empty()))
        return false;
    if (!editor.empty())
        return nuski::core::Process::spawnDetached(editor, editorArguments(editor, utf8(path), line));
    return nuski::desktop::openExternal(utf8(path));
}
} // namespace shadowwiki
