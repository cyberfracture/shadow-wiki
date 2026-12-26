#include "fixture.hpp"
#include <iostream>
#include <shadowwiki/markdown.hpp>
#include <shadowwiki/model.hpp>
#include <shadowwiki/session.hpp>
using namespace test;
using namespace shadowwiki;

void discovery() {
    Folder f;
    f.write("Start.md", "# Home\n\nRead [more](Notes/A%20B.markdown#two).");
    f.write("Notes/A B.markdown", "# More\n\n## Two\n\nStraße.");
    f.write("build/test.md", "private build");
    f.write(".secret/private.md", "ignored");
    f.write("Archive/Draft.md", "# Old\nEarlier proposal");
    f.write("Unlisted.md", "# Unlisted");
    f.write(".shadow-wiki.json", R"({"title":"A team","exclude":["Unlisted.md"],"archives":["Archive"],
        "categories":[{"title":"Notebook","paths":["Notes"]}],"start":"Start.md"})");
    auto book = std::make_shared<nlohmann::json>(catalog(f.dir));
    require(book->at("pages").size() == 3 && book->at("diagnostics").empty(), "discovery or diagnostics");
    Model model;
    model.reset(book);
    require(model.browse("Notebook").size() == 1, "declared categories");
    require(model.search("STRASSE").size() == 1, "Unicode matching");
    require(model.search("proposal").empty() && model.search("proposal", true).size() == 1,
            "archive filtering");
    require(model.related("book/Notes/A B.markdown").at(0).title == "Home", "backlink");
    require(model.sourceLine("book/Notes/A B.markdown#two") == 3, "jump to source");
    f.write("Notes/A B.markdown", "# Moved heading");
    auto issues = catalog(f.dir).at("diagnostics");
    require(issues.size() == 1 && issues.at(0).at("line") == 3, "stale anchor line");
}
void containment() {
    Folder f, other;
    other.write("Away.md", "# Foreign");
    f.write("Local.md", "# Local\n\n[Missing](../Away.md)\n");
    std::error_code error;
    fs::create_directory_symlink(other.dir, f.dir / "External", error);
    auto book = catalog(f.dir);
    require(book.at("pages").size() == 1 && book.at("diagnostics").size() == 1, "outside page or link");
    f.write(".shadow-wiki.json", R"({"include":["../"]})");
    try {
        catalog(f.dir);
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error("invalid include accepted");
}
void invalidInput() {
    Folder f;
    for (auto bad : {"{\"categories\":{}}", "{\"cards\":null}", "{\"version\":2}"}) {
        f.write(".shadow-wiki.json", bad);
        try {
            catalog(f.dir);
        } catch (const std::exception &) {
            continue;
        }
        throw std::runtime_error("malformed configuration accepted");
    }
    fs::remove(f.dir / ".shadow-wiki.json");
    f.write("Page.md", "# Test\xff");
    try {
        catalog(f.dir);
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error("invalid UTF-8 accepted");
}
void watching() {
    Folder f;
    f.write("Page.md", "# Intro");
    auto source = markdownProfile().connect(f.dir);
    auto ready = [&] { return source->poll() && source->catalog() && source->status().empty(); };
    until(ready, "initial read");
    auto before = source->catalog();
    f.write("Page.md", "# Other");
    until([&] { return ready() && source->catalog()->at("pages").at(0).at("title") == "Other"; },
          "same length edit");
    f.write(".shadow-wiki.json", "{");
    until([&] { return source->poll() && !source->status().empty(); }, "invalid project not reported");
    require(source->catalog()->at("pages").size() == 1, "failed refresh lost valid pages");
    fs::remove(f.dir / ".shadow-wiki.json");
    f.write("New.md", "# Bonjour");
    until([&] { return ready() && source->catalog()->at("pages").size() == 2; }, "new page did not appear");
    fs::remove(f.dir / "Page.md");
    until([&] { return ready() && source->catalog()->at("pages").size() == 1; }, "removed page lingered");
    require(before->at("pages").at(0).at("title") == "Intro", "old version mutated");
}
void restored() {
    Folder f;
    Session session(f.dir);
    session.visit("book/page.md#one");
    session.bookmark(session.url());
    session.newTab("home");
    session.save();
    Session loaded(f.dir);
    loaded.closeTab();
    require(loaded.url() == "book/page.md#one" && loaded.saved(loaded.url()), "tab and bookmark restoration");
}
int main() {
    try {
        discovery();
        containment();
        invalidInput();
        watching();
        restored();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
