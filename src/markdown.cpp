#include "shadowwiki/markdown.hpp"
#include "path.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <exception>
#include <map>
#include <md4c.h>
#include <nuski/core/unicode_norm.h>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace shadowwiki {
namespace {
using Json = nlohmann::json;
using Text = std::string_view;
namespace fs = std::filesystem;

std::string attr(MD_ATTRIBUTE a) { return a.text ? std::string(a.text, a.size) : ""; }

std::string slug(Text title) {
    std::string out;
    for (unsigned char ch : nuski::core::caseFold(title)) {
        if (ch >= 128 || std::isalnum(ch) || ch == '-' || ch == '_')
            out += char(ch);
        else if (std::isspace(ch))
            out += '-';
    }
    return out.empty() ? "section" : out;
}

std::string decode(Text value) {
    const Text digits = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            const auto a = digits.find(char(std::tolower((unsigned char)value[i + 1])));
            const auto b = digits.find(char(std::tolower((unsigned char)value[i + 2])));
            if (a != Text::npos && b != Text::npos) {
                out += char(a * 16 + b);
                i += 2;
                continue;
            }
        }
        out += value[i];
    }
    return out;
}

bool unsafePath(Text relative) {
    return relative.find_first_of(":\\#") != Text::npos || relative.find('\0') != Text::npos ||
           relative.starts_with('/');
}

std::string link(Text source, Text href, bool wiki) {
    if (href.starts_with("https://") || href.starts_with("http://") || href.starts_with("mailto:"))
        return std::string(href);
    const auto hash = href.find('#');
    auto relative = decode(href.substr(0, hash));
    if (unsafePath(relative))
        return {};
    const auto parent = source.substr(0, source.rfind('/') + 1);
    std::string combined = relative.empty() ? std::string(source) : std::string(parent) + relative;
    auto path = shadowwiki::fromUtf8(combined).lexically_normal();
    if (path.empty() || *path.begin() == "..")
        return {};
    if (wiki && !relative.empty() && !path.has_extension())
        path += ".md";
    auto bytes = path.generic_u8string();
    std::string id = "book/" + std::string(bytes.begin(), bytes.end());
    if (hash != Text::npos && hash + 1 < href.size()) {
        auto name = decode(href.substr(hash + 1));
        id += '#' + (wiki ? slug(name) : name);
    }
    return id;
}

Json node(Text tag) { return {{"tag", tag}, {"children", Json::array()}}; }
struct Element {
    Json value;
    int level = 0;
    int line = 0;
    std::string text;
};
std::string blockName(MD_BLOCKTYPE type) {
    static const std::map<MD_BLOCKTYPE, std::string> tags{{MD_BLOCK_QUOTE, "blockquote"},
                                                          {MD_BLOCK_UL, "ul"},
                                                          {MD_BLOCK_OL, "ol"},
                                                          {MD_BLOCK_LI, "li"},
                                                          {MD_BLOCK_HR, "hr"},
                                                          {MD_BLOCK_CODE, "pre"},
                                                          {MD_BLOCK_TABLE, "table"},
                                                          {MD_BLOCK_THEAD, "thead"},
                                                          {MD_BLOCK_TBODY, "tbody"},
                                                          {MD_BLOCK_TR, "tr"},
                                                          {MD_BLOCK_TH, "th"},
                                                          {MD_BLOCK_TD, "td"},
                                                          {MD_BLOCK_HTML, "html"}};
    auto hit = tags.find(type);
    return hit == tags.end() ? "p" : hit->second;
}
std::string spanName(MD_SPANTYPE type) {
    switch (type) {
    case MD_SPAN_A:
    case MD_SPAN_WIKILINK:
        return "a";
    case MD_SPAN_EM:
        return "em";
    case MD_SPAN_STRONG:
        return "strong";
    case MD_SPAN_CODE:
        return "code";
    default:
        return "span";
    }
}

struct Parser {
    Text path, input;
    std::vector<size_t> lines{0};
    std::vector<Element> stack;
    std::set<std::string> anchors;
    std::exception_ptr failure;
    std::string title;
    Json sections = Json::array(), blocks = Json::array(), references = Json::array();
    Parser(Text name, Text data) : path(name), input(data) {
        for (size_t i = 0; i < data.size(); ++i)
            if (data[i] == '\n')
                lines.push_back(i + 1);
    }
    int line(const char *ptr) const {
        auto offset = reinterpret_cast<uintptr_t>(ptr) - reinterpret_cast<uintptr_t>(input.data());
        if (offset > input.size())
            return 0;
        return int(std::upper_bound(lines.begin(), lines.end(), offset) - lines.begin());
    }
    Element &push(Text tag) {
        if (stack.size() >= 128)
            throw std::runtime_error("Markdown nesting limit reached");
        return stack.emplace_back(Element{node(tag), 0, 0, {}});
    }
    void beginBlock(MD_BLOCKTYPE type, void *details) {
        if (type == MD_BLOCK_DOC)
            return;
        if (type == MD_BLOCK_H) {
            const int level = int(static_cast<MD_BLOCK_H_DETAIL *>(details)->level);
            push("h" + std::to_string(level)).level = level;
            return;
        }
        push(blockName(type));
        if (type == MD_BLOCK_CODE)
            push("code").value["lang"] = attr(static_cast<MD_BLOCK_CODE_DETAIL *>(details)->lang);
        if (type == MD_BLOCK_LI) {
            auto &li = *static_cast<MD_BLOCK_LI_DETAIL *>(details);
            if (li.is_task)
                append(li.task_mark == ' ' ? "[ ] " : "[x] ");
        }
    }
    void beginSpan(MD_SPANTYPE type, void *details) {
        auto &part = push(spanName(type));
        if (type != MD_SPAN_A && type != MD_SPAN_WIKILINK)
            return;
        const auto raw = type == MD_SPAN_A ? static_cast<MD_SPAN_A_DETAIL *>(details)->href
                                           : static_cast<MD_SPAN_WIKILINK_DETAIL *>(details)->target;
        auto target = link(path, attr(raw), type == MD_SPAN_WIKILINK);
        if (!target.empty())
            part.value["href"] = target;
        else
            part.value["tag"] = "span";
        if (target.empty() || target.starts_with("book/"))
            references.push_back(
                {{"href", target}, {"raw", attr(raw)}, {"line", std::max(1, line(raw.text))}});
    }
    void append(Text text) {
        auto &current = stack.back();
        current.text += text;
        current.value["children"].push_back(text);
    }
    void text(MD_TEXTTYPE type, Text data) {
        if (stack.empty() || type == MD_TEXT_HTML)
            return;
        auto &part = stack.back();
        if (!part.line)
            part.line = line(data.data());
        if (type == MD_TEXT_BR || type == MD_TEXT_SOFTBR)
            return append(type == MD_TEXT_BR ? "\n" : " ");
        if (type == MD_TEXT_NULLCHAR)
            return append("�");
        static const std::map<Text, Text> named{{"&gt;", ">"},    {"&lt;", "<"},   {"&amp;", "&"},
                                                {"&quot;", "\""}, {"&nbsp;", " "}, {"&apos;", "'"}};
        auto it = type == MD_TEXT_ENTITY ? named.find(data) : named.end();
        append(it == named.end() ? data : it->second);
    }
    void section(Element &e) {
        if (e.level == 1 && title.empty())
            title = e.text;
        const auto base = slug(e.text);
        std::string id = base;
        for (int n = 1; !anchors.emplace(id).second; ++n)
            id = base + '-' + std::to_string(n);
        if (e.level)
            e.value["id"] = id;
        sections.push_back({{"id", e.level ? id : ""},
                            {"level", e.level},
                            {"line", std::max(1, e.line)},
                            {"title", e.level ? e.text : ""},
                            {"text", ""}});
    }
    void pop() {
        Element e = std::move(stack.back());
        stack.pop_back();
        if (e.value["tag"] == "html")
            return;
        if (!stack.empty()) {
            auto &parent = stack.back();
            if (!parent.line)
                parent.line = e.line;
            parent.text += e.text;
            if (e.value["tag"] == "li" || e.value["tag"] == "td")
                parent.text += " ";
            parent.value["children"].push_back(std::move(e.value));
            return;
        }
        if (e.level || sections.empty())
            section(e);
        if (!e.level)
            sections.back()["text"].get_ref<std::string &>() += e.text + '\n';
        blocks.push_back(std::move(e.value));
    }
    void endBlock(MD_BLOCKTYPE type) {
        if (type == MD_BLOCK_DOC)
            return;
        if (type == MD_BLOCK_CODE)
            pop();
        pop();
    }
    template <class Fn> static int invoke(void *data, Fn fn) noexcept {
        auto &parser = *static_cast<Parser *>(data);
        try {
            fn(parser);
            return 0;
        } catch (...) {
            parser.failure = std::current_exception();
            return 1;
        }
    }
    void run() {
        MD_PARSER parser{};
        parser.flags =
            MD_FLAG_TABLES | MD_FLAG_WIKILINKS | MD_FLAG_TASKLISTS | MD_FLAG_PERMISSIVEURLAUTOLINKS;
        parser.enter_block = [](MD_BLOCKTYPE t, void *d, void *p) {
            return invoke(p, [&](Parser &r) { r.beginBlock(t, d); });
        };
        parser.leave_block = [](MD_BLOCKTYPE t, void *, void *p) {
            return invoke(p, [&](Parser &r) { r.endBlock(t); });
        };
        parser.enter_span = [](MD_SPANTYPE t, void *d, void *p) {
            return invoke(p, [&](Parser &r) { r.beginSpan(t, d); });
        };
        parser.leave_span = [](MD_SPANTYPE, void *, void *p) {
            return invoke(p, [](Parser &r) { r.pop(); });
        };
        parser.text = [](MD_TEXTTYPE t, const char *s, MD_SIZE n, void *p) {
            return invoke(p, [&](Parser &r) { r.text(t, {s, n}); });
        };
        const int rc = md_parse(input.data(), MD_SIZE(input.size()), &parser, this);
        if (failure)
            std::rethrow_exception(failure);
        if (rc || !stack.empty())
            throw std::runtime_error("Markdown parsing failed");
    }
};
} // namespace
nlohmann::json parseMarkdown(std::string_view path, std::string_view text) {
    if (text.size() > 16 * 1024 * 1024)
        throw std::length_error("Page exceeds 16 MiB");
    Parser p(path, text);
    p.run();
    if (p.title.empty()) {
        auto name = shadowwiki::fromUtf8(path).stem().u8string();
        p.title.assign(name.begin(), name.end());
    }
    for (auto &s : p.sections)
        if (s["title"] == "")
            s["title"] = p.title;
    return {{"id", "book/" + std::string(path)},
            {"path", path},
            {"kind", "guide"},
            {"title", p.title},
            {"blocks", std::move(p.blocks)},
            {"sections", std::move(p.sections)},
            {"references", std::move(p.references)},
            {"links", Json::array()},
            {"backlinks", Json::array()}};
}
} // namespace shadowwiki
