#include "path.hpp"
#include <shadowwiki/markdown.hpp>
#include <shadowwiki/reader.hpp>

#include <nuski/app/application.h>
#include <nuski/core/cli.h>
#include <nuski/ui/layout.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <cstdio>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#ifndef SHADOWWIKI_VERSION
#define SHADOWWIKI_VERSION "0.1.0"
#endif

namespace {
namespace fs = std::filesystem;
using shadowwiki::Reader;

void attachConsole() {
#ifdef _WIN32
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        auto redirect = [](DWORD handle, std::FILE *stream) {
            const auto type = GetFileType(GetStdHandle(handle));
            if (type != FILE_TYPE_UNKNOWN && type != FILE_TYPE_CHAR)
                return;
#ifdef _MSC_VER
            std::FILE *output = nullptr;
            freopen_s(&output, "CONOUT$", "w", stream);
#else
            std::freopen("CONOUT$", "w", stream);
#endif
        };
        redirect(STD_OUTPUT_HANDLE, stdout);
        redirect(STD_ERROR_HANDLE, stderr);
    }
#endif
}

void usage(std::ostream &out) {
    out << "Shadow Wiki " SHADOWWIKI_VERSION "\n"
           "Usage: shadow-wiki [DIRECTORY | --project DIRECTORY] [--open FILE[#HEADING]]\n"
           "       shadow-wiki [DIRECTORY] [--check | --catalog | --search QUERY]\n";
}

bool isMarkdownFile(const fs::path &path) {
    auto bytes = path.extension().generic_u8string();
    std::string ext(bytes.begin(), bytes.end());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return ext == ".md" || ext == ".markdown";
}

bool dirHasMarkdown(const fs::path &dir) {
    std::error_code ec;
    const auto opts = fs::directory_options::skip_permission_denied;
    for (const auto &entry : fs::directory_iterator(dir, opts, ec)) {
        if (!ec && entry.is_regular_file(ec) && isMarkdownFile(entry.path()))
            return true;
    }
    return false;
}

bool hasMarkdownAt(const fs::path &dir) {
    std::error_code ec;
    if (fs::is_regular_file(dir / ".shadow-wiki.json", ec))
        return true;
    if (dirHasMarkdown(dir))
        return true;
    return fs::is_directory(dir / "docs", ec) && dirHasMarkdown(dir / "docs");
}

fs::path homeDir() {
    std::error_code ec;
#ifdef _MSC_VER
    wchar_t *value = nullptr;
    std::size_t length{};
    const auto error = _wdupenv_s(&value, &length, L"USERPROFILE");
    const std::unique_ptr<wchar_t, decltype(&std::free)> storage(value, std::free);
    if (!error && length > 1)
        return fs::canonical(fs::path(value), ec);
#elif defined(_WIN32)
    if (const auto *value = std::getenv("USERPROFILE"); value && *value)
        return fs::canonical(shadowwiki::fromUtf8(value), ec);
#else
    if (const auto *value = std::getenv("HOME"); value && *value)
        return fs::canonical(shadowwiki::fromUtf8(value), ec);
#endif
    return {};
}

bool isBroadRoot(const fs::path &dir) {
    if (dir == dir.root_path())
        return true;
    const auto home = homeDir();
    return !home.empty() && dir == home;
}

fs::path executableDir() {
    std::error_code ec;
#ifdef _WIN32
    std::wstring buf(32768, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (len > 0 && len < buf.size()) {
        buf.resize(len);
        return fs::canonical(fs::path(buf), ec).parent_path();
    }
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    if (size > 0) {
        std::string buf(size, '\0');
        if (_NSGetExecutablePath(buf.data(), &size) == 0)
            return fs::canonical(shadowwiki::fromUtf8(buf.c_str()), ec).parent_path();
    }
#else
    const auto exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && !exe.empty())
        return fs::canonical(exe, ec).parent_path();
#endif
    return {};
}

fs::path bundledHandbook() {
    const auto exeDir = executableDir();
    if (exeDir.empty())
        return {};
    const fs::path candidates[] = {
        exeDir.parent_path() / "share" / "shadow-wiki",
        exeDir.parent_path() / "Resources" / "handbook",
        exeDir / "handbook",
        exeDir,
    };
    std::error_code ec;
    for (const auto &candidate : candidates) {
        if (fs::is_regular_file(candidate / ".shadow-wiki.json", ec))
            return fs::canonical(candidate, ec);
    }
    return {};
}

fs::path projectRoot(const nuski::CliResult &options, bool cliAction) {
    auto project = options.value("project");
    if (options.positionals.size() > 1 || (project && !options.positionals.empty()))
        throw std::invalid_argument("Choose one directory");
    if (project || !options.positionals.empty()) {
        const std::string_view folder = project ? *project : std::string_view(options.positionals.front());
        const auto root = shadowwiki::fromUtf8(folder);
        if (!fs::is_directory(root))
            throw std::invalid_argument("Expected a local documentation directory");
        return fs::canonical(root);
    }
    const auto cwd = fs::canonical(".");
    if (!cliAction && (isBroadRoot(cwd) || !hasMarkdownAt(cwd))) {
        if (const auto handbook = bundledHandbook(); !handbook.empty())
            return handbook;
    }
    return cwd;
}

int inspect(const nuski::CliResult &options, const fs::path &root) {
    auto book = std::make_shared<nlohmann::json>(shadowwiki::catalog(root));
    if (options.has("catalog")) {
        std::cout << book->dump(2) << '\n';
        return 0;
    }
    shadowwiki::Model model;
    model.reset(book);
    if (auto query = options.value("search")) {
        const auto matches = model.search(std::string(*query));
        for (const auto &hit : matches)
            std::cout << hit.url << ":" << hit.line << "  " << hit.title << '\n';
        return matches.empty() ? 1 : 0;
    }
    for (const auto &hit : model.health())
        std::cout << hit.subtitle << "  " << hit.title << '\n';
    const auto count = book->at("diagnostics").size();
    std::cout << "Pages " << book->at("pages").size() << " · Findings " << count << '\n';
    return count ? 1 : 0;
}

int run(const nuski::CliResult &options) {
    const int actions = int(options.has("check")) + int(options.has("catalog")) + int(options.has("search"));
    if (actions > 1 || (actions && options.has("open")))
        throw std::invalid_argument("Choose one action");
    auto project = projectRoot(options, actions > 0);
    if (actions)
        return inspect(options, project);
    nuski::app::Application app;
    auto window = nuski::app::defaultWindowConfig();
    window.title = "Shadow Wiki";
    window.appId = "com.cyberfracture.shadowwiki";
    window.width = 1350;
    window.height = 850;
    window.minWidth = 560;
    window.minHeight = 380;
    window.visible = false;
    auto root = std::make_unique<nuski::ui::OverlayStack>();
    auto &reader = root->emplace<Reader>(shadowwiki::markdownProfile(), project);
    const auto handle = app.createWindow(std::move(root), window);
    auto *session = app.session(handle);
    if (!session)
        throw std::runtime_error(app.lastError());
    reader.attach(session->context());
    if (auto url = options.value("open"))
        reader.open("book/" + std::string(*url));
    const auto timer = app.loop().addTimer(50, true, [&app, handle, &reader] {
        if (app.session(handle))
            reader.tick();
    });
    session->onClosing = [&app, timer] { app.loop().cancelTimer(timer); };
    session->show();
    app.run();
    return 0;
}

std::vector<char *> filterArgs(int argc, char **argv) {
    std::vector<char *> filtered;
    filtered.reserve(static_cast<std::size_t>(argc));
    for (int i = 0; i < argc; ++i) {
        if (i > 0 && std::string_view(argv[i]).starts_with("-psn_"))
            continue;
        filtered.push_back(argv[i]);
    }
    return filtered;
}
} // namespace

int main(int argc, char **argv) {
    if (argc > 1)
        attachConsole();
    try {
        auto args = filterArgs(argc, argv);
        nuski::CliParser parser;
        parser.addOption("project");
        parser.addFlag("check");
        parser.addFlag("catalog");
        parser.addOption("search");
        parser.addOption("open");
        const auto cli = parser.parse(static_cast<int>(args.size()), args.data());
        if (!cli)
            throw std::invalid_argument(cli.error);
        if (cli.versionRequested()) {
            std::cout << "Shadow Wiki " SHADOWWIKI_VERSION "\n";
            return 0;
        }
        if (cli.helpRequested()) {
            usage(std::cout);
            return 0;
        }
        return run(cli);
    } catch (const std::invalid_argument &error) {
        std::cerr << "Shadow Wiki: " << error.what() << '\n';
        usage(std::cerr);
        return 2;
    } catch (const std::exception &error) {
        std::cerr << "Shadow Wiki: " << error.what() << '\n';
        return 1;
    }
}
