#include "fixture.hpp"
#include <iostream>
#include <shadowwiki/markdown.hpp>
#include <shadowwiki/model.hpp>
#include <shadowwiki/rich_blocks.hpp>
using test::require;

void markup() {
    const auto page = shadowwiki::parseMarkdown(
        "manual/one.md", "# One\n\n## Hello *again*\n\nA [note](two%20notes.md#title).\n\n## Hello "
                         "again\n\n[[Another|Read me]]\n");
    require(page.at("title") == "One", "plain heading");
    auto article = shadowwiki::formatArticle(page, true);
    require(article.targets.contains("hello-again") && article.targets.contains("hello-again-1"),
            "stable duplicate headings");
    require(page.at("sections").at(1).at("line") == 3, "source line");
    const auto &links = page.at("references");
    require(links.at(0).at("href") == "book/manual/two notes.md#title", "escaped link");
    require(links.at(1).at("href") == "book/manual/Another.md", "wiki link");
    require(shadowwiki::parseMarkdown("empty.md", "").at("title") == "empty", "fallback to filename");
}
void examples() {
    const std::string fences(3, char(96));
    auto page = shadowwiki::parseMarkdown("sample.md", "# Code\n\n" + fences + "cpp\nint x = 3;\n" + fences +
                                                           "\n\n| A | B |\n|---|---|\n| x | y |\n");
    auto doc = shadowwiki::formatArticle(page, false);
    require(doc.code.size() == 1 && doc.code.begin()->second == "cpp", "code language lost");
    require(doc.body.blocks.size() == 3, "table render");
}
void links() {
    auto page = shadowwiki::parseMarkdown("folder/doc.md",
                                          "# Links\n[bad](../../private.md) [script](javascript:noop) ![no "
                                          "network](https://invalid.example/icon.jpg)\n");
    auto text = page.at("blocks").dump();
    require(text.find("javascript:") == text.npos && text.find("private.md") == text.npos &&
                text.find("invalid.example") == text.npos,
            "unsupported link was activated");
}
int main() {
    try {
        markup();
        examples();
        links();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
