#include "shadowwiki/rich_blocks.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace shadowwiki {
namespace {
using namespace nuski;
using namespace nuski::richtext;
using Json = nlohmann::json;
using Text = std::string_view;

Text tag(const Json &node) {
    if (node.contains("tag") && node["tag"].is_string())
        return node["tag"].get_ref<const std::string &>();
    return {};
}

const Json &children(const Json &node) {
    static const Json empty = Json::array();
    if (node.contains("children") && node["children"].is_array())
        return node["children"];
    return empty;
}

bool list(Text name) { return name == "ul" || name == "ol"; }
bool heading(Text name) { return name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6'; }

void append(Block &block, Text text, const InlineStyle &ink) {
    if (text.empty())
        return;
    auto &span = block.spans.emplace_back();
    span.start = block.text.size();
    span.length = text.size();
    span.style = ink;
    block.text += text;
}

struct Paper {
    bool dark;
    Color accent, tile, code, line;

    InlineStyle decorate(const Json &node, InlineStyle ink) const {
        auto name = tag(node);
        if (name == "em" || name == "i")
            ink.italic = true;
        if (name == "strong" || name == "b") {
            ink.bold = true;
            ink.foreground = dark ? Color{255, 255, 255} : Color{14, 24, 38};
        }
        if (name == "code") {
            ink.monospace = true;
            ink.fontSizePx = 14;
            ink.foreground = dark ? Color{196, 208, 255} : Color{75, 61, 145};
            ink.background = tile;
        }
        if (name == "a")
            ink.href = node.value("href", "");
        if (!ink.href.empty())
            ink.foreground = accent;
        return ink;
    }

    void prose(Block &block, const Json &node, const InlineStyle &ink) const {
        if (node.is_string()) {
            auto text = node.get<std::string>();
            std::replace(text.begin(), text.end(), '\n', ' ');
            append(block, text, ink);
            return;
        }
        auto name = tag(node);
        if (list(name))
            return;
        if (name == "br" || (name == "p" && !block.text.empty()))
            append(block, "\n", ink);
        auto style = decorate(node, ink);
        for (const auto &child : children(node))
            prose(block, child, style);
    }

    Block paragraph(const Json &node) const {
        Block block;
        auto name = tag(node);
        InlineStyle ink;
        ink.fontSizePx = 16;
        if (heading(name)) {
            int level = name[1] - '0';
            block.kind = BlockKind::Heading;
            block.style.headingLevel = level;
            block.style.margins.top = level == 1 ? 14 : 23;
            block.style.padding.top = 5;
            block.style.padding.bottom = 3;
            ink.fontSizePx = level == 1 ? 30 : level == 2 ? 22 : 18;
            ink.foreground = level == 1 ? accent : (dark ? Color{248, 250, 255} : Color{14, 24, 38});
        } else if (name == "blockquote") {
            block.kind = BlockKind::Blockquote;
            block.style.borders.left = {3, accent, BorderStyle::Solid};
            block.style.padding = {0, 10, 12, 10};
            block.style.background = tile;
        } else if (name == "hr")
            block.kind = BlockKind::Hr;
        if (node.value("plain", false) && !children(node).empty())
            append(block, children(node).front().get<std::string>(), ink);
        else
            prose(block, node, ink);
        return block;
    }

    TableCell cell(const Json &node, bool header, bool stripe) const {
        TableCell result;
        result.style.padding = {10, 8, 10, 8};
        result.style.borders.bottom = {1, line, BorderStyle::Solid};
        if (header || stripe)
            result.style.background = header ? tile : code;
        InlineStyle ink;
        ink.fontSizePx = header ? 14 : 15;
        ink.bold = header;
        if (header)
            ink.foreground = accent;
        prose(result.blocks.emplace_back(), node, ink);
        return result;
    }

    void table(TableData &data, const Json &node) const {
        for (const auto &part : children(node)) {
            if (tag(part) != "tr") {
                table(data, part);
                continue;
            }
            TableRow row;
            for (const auto &column : children(part)) {
                if (tag(column) == "th")
                    row.isHeader = true;
                if (tag(column) == "th" || tag(column) == "td")
                    row.cells.push_back(cell(column, row.isHeader, data.rows.size() % 2 == 0));
            }
            if (!row.cells.empty())
                data.rows.push_back(std::move(row));
        }
    }
};

struct Formatter {
    Paper paper;
    RichArticle article{};
    std::size_t cellsRemaining{RichDocument::maxTableCells};

    void anchor(const Json &node) {
        auto id = node.value("id", "");
        auto pos = article.body.blocks.size();
        if (!id.empty()) {
            article.targets.emplace(id, pos);
            article.sections.emplace(pos, id);
        }
        if (node.contains("aliases"))
            for (const auto &alias : node["aliases"])
                article.targets.emplace(alias.get<std::string>(), pos);
    }

    void push(Block block) {
        block.style.margins.left = 16;
        block.style.margins.right = 20;
        block.style.margins.bottom = block.kind == BlockKind::ListItem ? 8 : 14;
        article.body.blocks.push_back(std::move(block));
    }

    void items(const Json &node, int depth) {
        int ordinal = 0;
        for (const auto &item : children(node)) {
            if (tag(item) != "li")
                continue;
            anchor(item);
            auto block = paper.paragraph(item);
            block.kind = BlockKind::ListItem;
            block.style.listDepth = depth;
            block.style.listMarker = tag(node) == "ol" ? ListMarker::Decimal : ListMarker::Disc;
            block.style.listIndex = ++ordinal;
            push(std::move(block));
            for (const auto &part : children(item))
                if (list(tag(part)))
                    items(part, depth + 1);
        }
    }

    // A monospace paragraph retains explicit newlines but soft wraps long
    // commands in a narrow inspector. The clipboard still gets the exact text.
    void example(const Json &node) {
        Block block;
        std::string language;
        block.style.background = paper.code;
        block.style.borders.left = {2, paper.line, BorderStyle::Solid};
        block.style.padding = {14, 36, 14, 12};
        for (const auto &part : children(node)) {
            if (part.is_string())
                block.text += part.get_ref<const std::string &>();
            if (tag(part) != "code")
                continue;
            language = part.value("lang", "");
            for (const auto &text : children(part))
                if (text.is_string())
                    block.text += text.get_ref<const std::string &>();
        }
        highlightCode(block, language, paper.dark);
        article.code.emplace(article.body.blocks.size(), language);
        push(std::move(block));
    }

    // File paths and qualified identifiers have no natural breakpoints.
    // Allocate the available column width by typical cell length and let
    // the shaper wrap long words, even in a narrow side panel.
    static void sizeColumns(TableData &table) {
        table.fixedLayout = true;
        auto &first = table.rows.front().cells;
        std::vector<float> lengths(first.size());
        for (const auto &row : table.rows)
            for (std::size_t i = 0; i < std::min(first.size(), row.cells.size()); ++i)
                lengths[i] += std::min(100.f, float(row.cells[i].blocks.front().text.size()));
        for (auto &length : lengths)
            length = std::sqrt(12.f + length / float(table.rows.size()));
        float sum = std::accumulate(lengths.begin(), lengths.end(), 0.f);
        for (std::size_t i = 0; i < first.size(); ++i)
            first[i].style.widthPercent = 100 * lengths[i] / sum;
    }

    // Very large generated inventories can exceed the native table layout
    // limit. Read subsequent rows as labelled text instead of dropping data.
    void grid(const Json &node) {
        Block block;
        block.kind = BlockKind::Table;
        block.table.borderCollapse = true;
        paper.table(block.table, node);
        auto &rows = block.table.rows;
        if (rows.empty())
            return;
        std::size_t count = 0;
        for (const auto &row : rows)
            count += row.cells.size();
        if (count <= cellsRemaining) {
            sizeColumns(block.table);
            cellsRemaining -= count;
            push(std::move(block));
            return;
        }
        for (const auto &row : rows) {
            Block line;
            for (const auto &cell : row.cells) {
                const auto &text = cell.blocks.front();
                if (!line.text.empty())
                    append(line, "   ·   ", {});
                for (const auto &span : text.spans)
                    append(line, Text(text.text).substr(span.start, span.length), span.style);
            }
            push(std::move(line));
        }
    }

    void plain(const Json &page) {
        push(paper.paragraph({{"tag", "blockquote"},
                              {"children", {"This page could not be formatted. Showing plain text."}}}));
        if (!page.contains("sections"))
            return;
        for (const auto &section : page["sections"]) {
            anchor(section);
            if (section.value("level", 0))
                push(paper.paragraph({{"tag", "h2"}, {"children", {section.value("title", "")}}}));
            push(paper.paragraph({{"tag", "p"}, {"plain", true}, {"children", {section.value("text", "")}}}));
        }
    }

    void add(const Json &node) {
        if (!node.is_object())
            return;
        anchor(node);
        auto name = tag(node);
        if (list(name))
            items(node, 0);
        else if (name == "pre")
            example(node);
        else if (name == "table")
            grid(node);
        else
            push(paper.paragraph(node));
    }
};
} // namespace

RichArticle formatArticle(const Json &page, bool dark) {
    Formatter formatter{dark ? Paper{true, {88, 221, 193}, {37, 47, 62}, {16, 22, 32}, {53, 68, 88}}
                             : Paper{false, {0, 101, 88}, {228, 236, 245}, {240, 245, 250}, {194, 208, 220}}};
    // Incremental catalogues store the native tree as a JSON string to avoid
    // allocating every span of every page on each background refresh.
    Json unpacked;
    const auto &source = page.at("blocks");
    if (source.is_string())
        unpacked = Json::parse(source.get_ref<const std::string &>(), nullptr, false);
    const auto &nodes = source.is_string() ? unpacked : source;
    try {
        if (nodes.is_array()) {
            for (const auto &node : nodes)
                formatter.add(node);
        } else
            formatter.plain(page);
    } catch (const Json::exception &) {
        formatter.article = {};
        formatter.plain(page);
    }
    if (!formatter.article.body.blocks.empty())
        formatter.article.body.blocks.back().style.margins.bottom = 48;
    return std::move(formatter.article);
}
} // namespace shadowwiki
