# Embed the reader in a Nuski application

Add Shadow Wiki as a source dependency. Record the exact revision you test so an application build can use the same revision on another machine. By default a subdirectory build creates the widget library and leaves the standalone application and tests off.

## CMake

```cmake
set(SHADOWWIKI_MARKDOWN ON)
add_subdirectory(external/shadow-wiki EXCLUDE_FROM_ALL)
target_link_libraries(my_app PRIVATE ShadowWiki::Markdown Nuski::app)
```

`ShadowWiki::Markdown` includes the reader, MD4C and the folder source. For an application that supplies its own catalogue, link `ShadowWiki::Reader` and leave `SHADOWWIKI_MARKDOWN` off. A parent project can provide `Nuski::app` and `nlohmann_json::nlohmann_json` targets first.

To configure from local dependencies, set `SHADOWWIKI_NUSKI_ROOT` to a Nuski checkout, set `FETCHCONTENT_SOURCE_DIR_SHADOWWIKI_PARSER` to the unpacked MD4C source directory and install nlohmann_json 3.11 or newer, or set `FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON` to its source directory. See [dependency versions](../cmake/Dependencies.cmake) and [the MD4C build](../cmake/Markdown.cmake).

## Put the reader in a window

```cpp
#include <shadowwiki/markdown.hpp>
#include <shadowwiki/reader.hpp>
#include <nuski/app/application.h>
#include <nuski/ui/layout.h>

int main() {
    nuski::app::Application app;
    auto root = std::make_unique<nuski::ui::OverlayStack>();
    auto& reader = root->emplace<shadowwiki::Reader>(
        shadowwiki::markdownProfile(), std::filesystem::current_path());
    auto handle = app.createWindow(std::move(root), nuski::app::defaultWindowConfig());
    auto* window = app.session(handle);
    if (!window) return 1;
    reader.attach(window->context());
    auto timer = app.loop().addTimer(50, true, [&app, handle, &reader] {
        if (app.session(handle)) reader.tick();
    });
    window->onClosing = [&app, timer] { app.loop().cancelTimer(timer); };
    window->show();
    app.run();
}
```

Attach the reader after creating its window. Call `tick()` on the UI thread to pick up fresh snapshots, then cancel scheduled callbacks before destroying the widget. The reader registers keyboard shortcuts and sets the context theme. Use a dedicated context when the surrounding application owns those settings. Call `reader.open("book/README.md#build")` for a deep link or `reader.search("installation")` to prefill a search.

## Supply a catalogue

Use `shadow-wiki . --catalog` for a complete version 1 example. The root has `version`, a `primary` page prefix, a `home` object, a `pages` array and a `diagnostics` array. Each page has a stable ID, relative source path, kind, title, rich blocks, sections and links in both directions. Keep addresses stable across revisions. For a Markdown import, `shadowwiki::parseMarkdown(path, text)` produces a page with unresolved references and `shadowwiki::catalog(directory)` produces the resolved catalogue.

To use another producer, implement `shadowwiki::Source` and set `shadowwiki::Profile::connect` to a factory that accepts the selected directory and returns a unique source. The application supplies the factory in C++.

1. Build a complete immutable `std::shared_ptr<const nlohmann::json>` snapshot away from the UI thread. Validate your input before publishing.
2. On the UI thread, make `poll()` return true when a snapshot or status changes. Return the latest snapshot from `catalog()` and a short message from `status()`.
3. Keep the previous snapshot available on a failed refresh. Stop and join any worker when the source is destroyed.
4. Set `Profile::primary` to match your page IDs. Leave `primaryRoot` empty to resolve source paths inside the selected folder. A fixed root and `secondary` prefix let a host combine a common manual with a separate project directory.
5. Set `Profile::storage` to a writable per-library preferences directory or leave it empty for a temporary session.

Keep custom data providers and application actions in the host. A Markdown folder supplies documents and presentation settings. It cannot register callbacks or install extensions.
