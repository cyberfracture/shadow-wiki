#include "path.hpp"
#include <shadowwiki/markdown.hpp>
#include <shadowwiki/reader.hpp>

#include <nuski/app/application.h>
#include <nuski/core/cli.h>
#include <nuski/ui/layout.h>

#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
namespace fs = std::filesystem;
using shadowwiki::Reader;

void usage(std::ostream &out) {
    out << "Shadow Wiki 0.1.0\n"
           "Usage: shadow-wiki [DIRECTORY | --project DIRECTORY] [--open FILE[#HEADING]]\n"
           "       shadow-wiki [DIRECTORY] [--check | --catalog | --search QUERY]\n";
}
fs::path projectRoot(const nuski::CliResult &options) {
    auto project = options.value("project");
    if (options.positionals.size() > 1 || (project && !options.positionals.empty()))
        throw std::invalid_argument("Choose one directory");
    std::string_view folder = ".";
    if (project)
        folder = *project;
    else if (!options.positionals.empty())
        folder = options.positionals.front();
    const auto root = shadowwiki::fromUtf8(folder);
    if (!fs::is_directory(root))
        throw std::invalid_argument("Expected a local documentation directory");
    return fs::canonical(root);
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
    auto project = projectRoot(options);
    const int actions = int(options.has("check")) + int(options.has("catalog")) + int(options.has("search"));
    if (actions > 1 || (actions && options.has("open")))
        throw std::invalid_argument("Choose one action");
    if (actions)
        return inspect(options, project);
    nuski::app::Application app;
    auto window = nuski::app::defaultWindowConfig();
    window.title = "Shadow Wiki";
    window.appId = "shadow-wiki";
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
} // namespace

int main(int argc, char **argv) {
    try {
        nuski::CliParser parser;
        parser.addOption("project");
        parser.addFlag("check");
        parser.addFlag("catalog");
        parser.addOption("search");
        parser.addOption("open");
        const auto cli = parser.parse(argc, argv);
        if (!cli)
            throw std::invalid_argument(cli.error);
        if (cli.helpRequested() || cli.versionRequested()) {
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
