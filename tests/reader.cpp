#include "fixture.hpp"
#include <iostream>
#include <nuski/app/application.h>
#include <nuski/ui/layout.h>
#include <shadowwiki/article.hpp>
#include <shadowwiki/markdown.hpp>
#include <shadowwiki/reader.hpp>
using namespace test;
void smoke() {
    Folder f;
    f.write("Guide.md", "# Local guide\n\n## First step\n\nBegin here.\n");
    nuski::HeadlessEventLoop loop;
    nuski::app::Application app(loop);
    auto root = std::make_unique<nuski::ui::OverlayStack>();
    auto &reader = root->emplace<shadowwiki::Reader>(shadowwiki::markdownProfile(), f.dir,
                                                     shadowwiki::Reader::Highlight{}, false);
    auto config = nuski::app::defaultWindowConfig();
    config.visible = false;
    config.width = 1260;
    config.height = 640;
    auto window = app.createHeadless(std::move(root), config);
    auto *state = app.session(window);
    require(state != nullptr, "create headless reader");
    auto &context = state->context();
    reader.attach(context);
    nuski::gfx::DrawList draw;
    auto frame = [&](float width) {
        loop.advance(std::chrono::milliseconds(16));
        loop.pumpNonBlocking();
        reader.tick();
        context.RenderFrame(state->root(), draw, width, 640);
    };
    until(
        [&] {
            reader.tick();
            return reader.ready();
        },
        "initial document");
    frame(1260);
    frame(1260);
    frame(1260);
    frame(1260);
    require(!draw.prims().empty() && reader.find("wiki.path.01"), "empty home");
    reader.search("First step");
    frame(1260);
    require(reader.find("wiki.selected") != nullptr, "no search results");
    reader.open("book/Guide.md#first-step");
    frame(560);
    auto *article = reader.find("wiki.article");
    require(article && article->accessibleName == "Local guide" && article->bounds.width > 300,
            "narrow article");
    auto &view = static_cast<shadowwiki::Article &>(*article);
    require(view.currentAnchor("first-step") == "first-step", "last heading lost at bottom of short page");
}
int main() {
    try {
        smoke();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
