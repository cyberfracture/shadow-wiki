#include "fixture.hpp"
#include <iostream>
#include <nuski/app/application.h>
#include <nuski/ui/layout.h>
#include <shadowwiki/article.hpp>
#include <shadowwiki/markdown.hpp>
#include <shadowwiki/reader.hpp>
using namespace test;
bool near(float value, float target, float tol = 2.f) { return std::abs(value - target) <= tol; }

struct HidpiChecks {
    bool sidebar{}, header{}, rail{};

    void inspect(const nuski::gfx::DrawPrim &prim, float dpi) {
        const float w = prim.x1 - prim.x0;
        const float h = prim.y1 - prim.y0;
        const float physSide = 225.f * dpi;
        const float physRightX = (1260.f - 248.f) * dpi;
        sidebar = sidebar || (prim.x0 <= 1.f && near(w, physSide) && h >= 640.f * dpi - 2.f);
        header = header || (prim.x0 <= 1.f && w >= 1260.f * dpi - 2.f && h <= 2.f * dpi + 1.f &&
                            near(prim.y0, 59.f * dpi));
        rail = rail || (near(prim.x0, physRightX) && w >= 240.f * dpi && h >= 400.f * dpi);
        require(!(prim.x0 > physSide + 40.f && prim.x0 < physRightX - 40.f && w >= 200.f && w <= 260.f &&
                  h >= 400.f),
                "right rail painted inside article column");
    }
};

void verifyHidpiChrome(nuski::ui::UiContext &context, nuski::ui::Widget &root,
                       nuski::gfx::DrawList &draw, float dpi) {
    context.RenderFrame(root, draw, 1260.f, 640.f, dpi);
    HidpiChecks seen;
    for (const auto &prim : draw.prims())
        seen.inspect(prim, dpi);
    require(seen.sidebar, "sidebar background must fill physical HiDPI bounds");
    require(seen.header, "header divider must span physical HiDPI width");
    require(seen.rail, "right rail must align at physical HiDPI origin");
}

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
    for (float dpi : {1.5f, 2.0f})
        verifyHidpiChrome(context, state->root(), draw, dpi);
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
