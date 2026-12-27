#include "reader_state.hpp"
#include "widgets.hpp"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace shadowwiki {
using namespace nuski;
namespace {
using namespace nuski::ui;
using Variant = ButtonVariant;
using Ink = gfx::Rgba8;
Ink ink(Color c) { return {c.r, c.g, c.b, c.a}; }
void fill(Painter &p, const UiContext &c, Rect area, Color color, float radius = 0) {
    c.fill(p, area, color, radius);
}
void surface(Painter &p, const UiContext &c, Rect area, Color bg, float radius, Color border,
             float width = 1.f) {
    c.surface(p, area, bg, radius, border, width);
}
Color faded(Color c, unsigned char alpha) {
    c.a = alpha;
    return c;
}
void line(Painter &p, const UiContext &c, float x, float y, float toX, float toY, Color color,
          float width = 1) {
    const float s = c.scale;
    p.drawCapsule({x * s, y * s}, {toX * s, toY * s}, width * .5f * s, ink(color));
}

// A small layered mark, drawn at physical resolution across all DPI scales.
void mark(Painter &p, const UiContext &c, float x, float y, float scale, Color accent) {
    for (int i = 0; i < 3; ++i) {
        auto col = faded(accent, static_cast<unsigned char>(255 - i * 54));
        float top = y + i * 6 * scale;
        line(p, c, x, top + 6 * scale, x + 12 * scale, top, col, 2.8f * scale);
        line(p, c, x + 12 * scale, top, x + 24 * scale, top + 6 * scale, col, 2.8f * scale);
    }
}

void arrowRight(Painter &p, const UiContext &c, float cx, float cy, Color color) {
    line(p, c, cx - 6.f, cy, cx + 6.f, cy, color, 1.8f);
    line(p, c, cx + 1.5f, cy - 4.5f, cx + 6.f, cy, color, 1.8f);
    line(p, c, cx + 1.5f, cy + 4.5f, cx + 6.f, cy, color, 1.8f);
}

class Heading final : public Widget {
  public:
    Heading(std::string label, float size, float height, bool muted = true)
        : Widget(SemanticRole::Label, std::move(label)), font_(size), secondary_(muted) {
        preferred.height = height;
        flexShrink = 0;
        allowElide = true;
    }
    SizeF measure(float, float) override { return sized({12, preferred.height}); }
    void paint(Painter &p, UiContext &ctx) override {
        ctx.text(p, inset(bounds, 4, 0), accessibleName,
                 secondary_ ? ctx.theme.textSecondary : ctx.theme.text, font_, false, true,
                 secondary_ ? 500 : 650);
    }

  private:
    float font_;
    bool secondary_;
};

class Welcome final : public Widget {
  public:
    explicit Welcome(const nlohmann::json &home)
        : Widget(SemanticRole::Label, home.value("title", "Shadow Wiki")),
          headline(home.value("headline", "Your documentation")),
          caption(home.value("description", "Search the library or open a page to start reading.")) {
        preferred.height = 136;
        flexShrink = 0;
    }
    SizeF measure(float, float) override { return sized({90, preferred.height}); }
    void paint(Painter &p, UiContext &ctx) override {
        const auto &t = ctx.theme;
        auto b = bounds;
        const float font = b.width > 580 ? 34 : (b.width > 360 ? 26 : 20);
        const float textSpan = std::max(ctx.width(headline, font, 700), ctx.width(caption, 15)) + 44.f;
        if (b.width - textSpan >= 200.f)
            terrain(p, ctx, t.accent, b, std::min(340.f, b.width - textSpan));
        ctx.text(p, {b.x + 3, b.y + 12, b.width - 6, 19}, accessibleName + "    /    HANDBOOK", t.accent, 11,
                 false, true, 650);
        ctx.text(p, {b.x + 2, b.y + 37, b.width - 4, 50}, headline, t.text, font, false, true, 700);
        ctx.text(p, {b.x + 4, b.y + 91, b.width - 8, 24}, caption, t.textSecondary, 15);
    }

  private:
    std::string headline, caption;
    static void terrain(Painter &p, const UiContext &ctx, Color tint, Rect b, float width) {
        p.pushClip(ctx.physical(b));
        for (int row = 0; row < 12; ++row) {
            const float v = row / 11.f;
            auto at = [&](float u) {
                const float a = u * 9.f - 4.5f + 1.5f * v, c = u * 12.f - 9.2f - .8f * v;
                return b.y + 82 + v * 40 -
                       (1 - v * .73f) * (54 * std::exp(-a * a) + 28 * std::exp(-.8f * c * c)) +
                       std::sin(u * 15 + v * 3) * 4.5f;
            };
            for (int i = 1; i <= 56; ++i) {
                const float u = i / 56.f, x = b.right() - width * (1 - u);
                float k = std::min({1.f, u * 4, (1 - u) * 5});
                line(p, ctx, x - width / 56, at(u - 1.f / 56), x, at(u),
                     faded(tint, static_cast<unsigned char>(k * (96 - 52 * v))), 1.15f);
            }
        }
        p.popClip();
    }
};

enum class Style { Nav, Item, Rail, Path };
class Row final : public Button {
  public:
    Row(Hit hit, Style design, bool active = false)
        : Button(hit.title, Variant::Ghost), data(std::move(hit)), style(design), selected(active) {
        preferred.height = style == Style::Path   ? 114
                           : style == Style::Item ? 56
                           : style == Style::Rail ? 30
                                                  : 35;
        flexShrink = 0;
        allowElide = true;
        tooltip = data.title;
        if (style != Style::Nav && !data.subtitle.empty())
            tooltip += "\n" + data.subtitle;
        if (!data.preview.empty()) {
            tooltip += "\n" + data.preview;
            if (style == Style::Item)
                preferred.height = 79;
        }
    }
    SizeF measure(float, float) override { return sized({60, preferred.height}); }
    void paint(Painter &p, UiContext &c) override {
        const auto &t = c.theme;
        auto b = bounds;
        if (style == Style::Path) {
            launch(p, c);
            return;
        }
        bool large = style == Style::Item;
        auto color = selected ? t.accent : t.text;
        if (selected || hovered || states.pressed)
            fill(p, c, b, selected ? faded(t.accent, 32) : t.surfaceHover, 7);
        if (style == Style::Nav)
            nav(p, c, color);
        else if (large)
            item(p, c);
        else
            c.text(p, inset(b, 9, 0), data.title, hovered ? t.accent : t.textSecondary, 13);
    }

  private:
    Hit data;
    Style style;
    bool selected;
    void nav(Painter &p, UiContext &c, Color color) {
        const auto &b = bounds;
        const auto &t = c.theme;
        if (selected)
            fill(p, c, {b.x, b.y + 9, 3, 17}, t.accent, 1.5f);
        if (auto *picture = mask())
            picture->draw(p, c, {b.x + 12, b.y + (b.height - 17) / 2, 17, 17},
                          selected ? t.accent : t.textSecondary);
        c.text(p, {b.x + 39, b.y, b.width - 45, b.height}, data.title,
               selected || hovered ? color : t.textSecondary, 14, false, true, selected ? 650 : 500);
    }
    void item(Painter &p, UiContext &c) {
        auto b = bounds;
        auto &t = c.theme;
        c.text(p, {b.x + 10, b.y + 4, b.width - 48, 25}, data.title, hovered ? t.accent : t.text, 15, false,
               true, 600);
        c.text(p, {b.x + 10, b.y + 28, b.width - 42, 21}, data.subtitle, t.textSecondary, 12);
        if (!data.preview.empty())
            c.text(p, {b.x + 10, b.y + 50, b.width - 42, 21}, data.preview, t.textSecondary, 13);
        c.drawChevron(p, {b.right() - 26, b.y + (b.height - 14) * .5f, 14, 14},
                      hovered ? t.accent : t.textSecondary, UiContext::Chevron::Right);
        fill(p, c, {b.x + 10, b.bottom() - 1, b.width - 20, 1}, faded(t.text, 22));
    }
    void launch(Painter &p, UiContext &c) {
        const auto &t = c.theme;
        const auto &b = bounds;
        bool dark = relativeLuminance(t.window) < .4;
        Color tone = t.accent;
        if (data.url == "02")
            tone = dark ? Color{249, 184, 118} : Color{153, 76, 15};
        if (data.url == "03")
            tone = dark ? Color{167, 168, 255} : Color{95, 71, 181};
        surface(p, c, b, hovered ? t.surfaceHover : t.surface, 11, hovered ? tone : faded(t.text, 35), 1.f);
        fill(p, c, {b.x + 17, b.y + 15, 33, 23}, faded(tone, 25), 5);
        c.text(p, {b.x + 17, b.y + 15, 33, 23}, data.url, tone, 12, true, true, 650);
        arrowRight(p, c, b.right() - 28, b.y + 26.5f, tone);
        c.text(p, {b.x + 17, b.y + 48, b.width - 34, 27}, data.title, t.text, 18, false, true, 650);
        c.text(p, {b.x + 17, b.y + 76, b.width - 34, 24}, data.subtitle, t.textSecondary, 13);
    }
};

Row &row(Box &parent, std::string id, Hit data, Style type, Action fn, bool selected = false) {
    auto &w = parent.emplace<Row>(std::move(data), type, selected);
    w.semanticId = "wiki." + id;
    w.keep(w.clicked.connect(std::move(fn)));
    return w;
}

Button &command(Box &parent, std::string id, std::string caption, std::string hint, Action fn,
                Variant variant = Variant::Ghost) {
    auto &w = parent.emplace<Button>(std::move(caption), variant);
    w.tooltip = std::move(hint);
    w.semanticId = "wiki." + id;
    w.buttonSize = ButtonSize::Compact;
    w.allowElide = true;
    w.keep(w.clicked.connect(std::move(fn)));
    return w;
}

ToolButton &icon(Box &parent, std::string id, std::string path, std::string hint, Action action) {
    auto &button = parent.emplace<ToolButton>("", std::move(hint));
    button.semanticId = "wiki." + id;
    button.setMaskProvider("wiki.icons." + id, symbol(std::move(path)));
    button.keep(button.clicked.connect(std::move(action)));
    return button;
}
void spacer(Box &box, float pixels = 0) {
    auto &w = box.emplace<Widget>();
    if (pixels > 0) {
        w.preferred.height = pixels;
        w.flexShrink = 0;
    } else
        w.flexGrow = 1;
}
void label(Box &box, const std::string &text) { box.emplace<Heading>(text, 11, 29); }
void clear(Widget &node) {
    while (!node.children().empty())
        node.take(*node.children().back());
}
Box &stack(ScrollArea &w, float padding, float rightExtra = 0) {
    clear(w);
    auto &box = w.emplace<Box>(Direction::Column, 2, 0.f);
    box.insets = {padding, padding, padding + rightExtra, padding};
    box.flexShrink = 0;
    return box;
}

std::string displayPath(const fs::path &path) {
    const auto name = path.filename().u8string();
    return {name.begin(), name.end()};
}
std::string anchorOf(const std::string &url) {
    auto pos = url.find('#');
    return pos == url.npos ? std::string{} : url.substr(pos + 1);
}
} // namespace

void Reader::State::toolbar() {
    bar = &root.emplace<Box>(ui::Direction::Row, 5);
    bar->align = ui::Align::Center;
    icon(*bar, "toggle", "M4 6H20 M4 12H20 M4 18H20", "Toggle navigation", [this] {
        menu = !menu;
        request();
    });
    back = &icon(*bar, "back", "M20 12H4 M11 5L4 12L11 19", "Back   Alt+Left",
                 [this] { history([this] { session.back(); }); });
    forward = &icon(*bar, "forward", "M4 12H20 M13 5L20 12L13 19", "Forward   Alt+Right",
                    [this] { history([this] { session.forward(); }); });
    auto &lookup = bar->emplace<Lookup>();
    lookup.move = [this](int delta) { move(delta); };
    lookup.setLeadingMask("wiki.search.icon",
                          [](unsigned px) { return ui::icons::render(ui::icons::search, px); });
    query = &lookup;
    query->semanticId = "wiki.search";
    query->accessibleName = "Search documentation";
    query->flexGrow = 1;
    query->clearable = true;
    query->keep(query->changed.connect([this](std::string text) { setQuery(std::move(text)); }));
    query->keep(query->enterPressed.connect([this] { confirm(); }));
    query->keep(query->escapePressed.connect([this] { escape(); }));
    projectButton = &command(
        *bar, "project", "Folder", "Change project folder", [this] { showInput(true); }, Variant::Tonal);
    theme = &command(*bar, "theme", "Light", "Switch reading theme", [this] {
        remember();
        session.dark = !session.dark;
        setTheme();
        lastArticle.clear();
    });
    command(*bar, "tab.new", "+", "New tab   Ctrl+T",
            [this] { history([this] { session.newTab("home"); }); });
    tabs = &root.emplace<Box>(ui::Direction::Row, 3);
    tools = &root.emplace<Box>(ui::Direction::Row, 3);
    input = &root.emplace<ui::LineEdit>();
    input->semanticId = "wiki.input";
    input->clearable = true;
    input->keep(input->changed.connect([this](std::string text) {
        if (filterPage)
            article->setFindQuery(std::move(text));
    }));
    input->keep(input->enterPressed.connect([this] { acceptInput(); }));
    input->keep(input->escapePressed.connect([this] { escape(); }));
    input->visible = false;
}

void Reader::State::navigation(Box &nav) {
    auto go = [&](std::string id, std::string icon, std::string name, std::string key) {
        auto &entry = row(
            nav, id, {"", name, {}}, Style::Nav, [this, key] { visit(key); },
            session.url() == key && queryText.empty());
        entry.setMaskProvider("wiki.nav." + id, symbol(std::move(icon)));
    };
    go("home", "M3 11L12 3L21 11V21H15V14H9V21H3Z", "Home", "home");
    go("recent", "M12 3A9 9 0 1 0 21 12A9 9 0 0 0 12 3 M12 7V12L16 15", "Recently read", "group/Recent");
    go("bookmarks", "M6 3H18V21L12 17L6 21Z", "Bookmarks", "group/Bookmarks");
    spacer(nav, 13);
    label(nav, "LIBRARY");
    go("guide", "M3 5H21V20H3Z M12 6V20 M6 9H9 M15 9H18", landing().value("guides", "All pages"),
       landing().value("guideRoute", "group/Current"));
    categories(nav);
    if (book && book->contains("reference"))
        go("reference", "M8 6L2 12L8 18 M16 6L22 12L16 18 M14 3L10 21", "API reference", "group/Reference");
    go("archive", "M3 4H21V9H3Z M5 9V20H19V9 M10 13H14", "Archive", "group/Archive");
    spacer(nav, 13);
    label(nav, "MAINTENANCE");
    go("health", "M2 12H7L10 4L14 20L17 12H22", "Wiki health", "group/Health");
    if (landing().contains("start"))
        go("handbook", "M12 2A10 10 0 1 0 22 12A10 10 0 0 0 12 2 M12 11V17 M12 7V7.5",
           landing().value("startLabel", "Start here"), landing().at("start").get<std::string>());
    if (hasArticle) {
        spacer(nav, 15);
        label(nav, "ON THIS PAGE");
        links(nav, model.outline(session.url()), true);
    }
}

void Reader::State::links(Box &parent, const Hits &hits, bool small, bool diagnostic) {
    size_t index = 0;
    for (const auto &hit : hits) {
        const auto offset = index++;
        auto id = std::string(parent.parent()->semanticId) + "." + std::to_string(parent.children().size());
        bool choose = !small && !queryText.empty() && first + offset == selected;
        auto &item = row(
            parent, id, hit, small ? Style::Rail : Style::Item,
            [this, hit, diagnostic] {
                if (diagnostic && hit.line > 0)
                    source(hit.url, hit.line);
                else
                    visit(hit.url);
            },
            choose || (small && hit.url == session.url()));
        if (choose)
            item.semanticId = "wiki.selected";
        if (diagnostic)
            item.tooltip += "\nOpen source at line " + std::to_string(hit.line);
    }
}

const nlohmann::json &Reader::State::landing() const {
    static const auto empty = nlohmann::json::object();
    return book && book->contains("home") ? book->at("home") : empty;
}

void Reader::State::categories(Box &nav) {
    size_t i = 0;
    if (!landing().contains("categories"))
        return;
    for (const auto &item : landing().at("categories")) {
        const auto title = item.get<std::string>();
        const auto url = "group/" + title;
        const auto id = "category." + std::to_string(++i);
        auto &button = row(
            nav, id, {"", title, {}}, Style::Nav, [this, url] { visit(url); },
            session.url() == url && queryText.empty());
        button.setMaskProvider("wiki.category", symbol("M3 5H10L13 8H21V20H3Z M7 12H17 M7 16H14"));
    }
}

void Reader::State::home(Box &main) {
    const auto &home = landing();
    main.emplace<Welcome>(home);
    if (!book)
        return;
    auto &paths = main.emplace<Box>(stacked ? ui::Direction::Column : ui::Direction::Row, 12);
    paths.flexShrink = 0;
    int i = 0;
    for (const auto &card : home.value("cards", nlohmann::json::array())) {
        const auto id = "0" + std::to_string(++i);
        const auto route = card.at("page").get<std::string>();
        auto &item = row(paths, "path." + id, {id, card.at("title"), card.value("description", "")},
                         Style::Path, [this, route] { visit(route); });
        if (!stacked)
            item.flexGrow = 1;
    }
    spacer(main, 20);
    auto entries = recent(session.recent);
    if (entries.empty()) {
        main.emplace<Heading>(home.value("explore", "Explore this library"), 20, 39, false);
        for (const auto &entry : home.value("featured", nlohmann::json::array()))
            entries.push_back({entry.at("page"), entry.at("title"), entry.value("description", "")});
        if (entries.empty())
            entries = model.browse("Current");
        if (entries.empty())
            main.emplace<Heading>("No current pages. Open another folder or add a Markdown file.", 15, 45);
        entries.resize(std::min<size_t>(entries.size(), 8));
    } else {
        main.emplace<Heading>("Continue reading", 20, 39, false);
        entries.resize(std::min<size_t>(entries.size(), 4));
    }
    links(main, entries);
    spacer(main, 14);
    auto &end = main.emplace<Box>(ui::Direction::Row, 5);
    command(
        end, "all", home.value("guides", "All pages"), "Browse the library",
        [this] { visit(landing().value("guideRoute", "group/Current")); }, Variant::AccentText);
    if (home.contains("index"))
        command(end, "index", "Index", "Open the index",
                [this] { visit(landing().at("index").get<std::string>()); });
}

void Reader::State::referenceControls(Box &main) {
    auto &options = main.emplace<Box>(ui::Direction::Row, 4);
    options.wrap = true;
    options.flexShrink = 0;
    for (const std::string name : {"All", "Targets", "Options", "Types", "Workflows", "Tools"}) {
        command(
            options, "ref." + name, name, "Filter by " + name,
            [this, name] {
                refFilter = name;
                first = selected = 0;
                request(true);
            },
            name == refFilter ? Variant::Tonal : Variant::Ghost);
    }
    command(
        options, "ref.full", "Full index", "Open the generated Markdown reference",
        [this] { visit(book->at("reference").get<std::string>()); }, Variant::AccentText);
}

void Reader::State::pageControls(Box &box, size_t count) {
    const auto range = count <= batch ? std::to_string(count) + (count == 1 ? " entry" : " entries")
                                      : std::to_string(first + 1) + "–" +
                                            std::to_string(std::min(first + batch, count)) + " of " +
                                            std::to_string(count);
    auto &text = box.emplace<ui::Label>(range, 13, true);
    text.flexGrow = 1;
    text.allowElide = true;
    if (count <= batch)
        return;
    command(box, "prev", "Previous", "Previous results", [this] {
        first = first >= batch ? first - batch : 0;
        selected = first;
        request(true);
    }).states.enabled = first > 0;
    command(box, "next", "Next", "More results", [this] {
        first += batch;
        selected = first;
        request(true);
    }).states.enabled = first + batch < count;
}

void Reader::State::listings(Box &main) {
    bool health = session.url() == "group/Health" && queryText.empty();
    bool reference = session.url() == "group/Reference";
    bool search = !queryText.empty() && !reference;
    auto hits = results();
    available = hits.size();
    if (first >= available)
        first = 0;
    if (selected >= available)
        selected = first;
    auto heading = reference ? "API reference" : search ? "Search results" : title(session.url());
    main.emplace<Heading>(heading, 26, 49, false);
    if (reference)
        referenceControls(main);
    auto &options = main.emplace<Box>(ui::Direction::Row, 7);
    options.flexShrink = 0;
    if (search || health) {
        bool include = health ? historyIssues : showHistory;
        command(
            options, "history", include ? "Hide archives" : "Include archives",
            "Show or hide historical material",
            [this, health] {
                auto &flag = health ? historyIssues : showHistory;
                flag = !flag;
                first = selected = 0;
                request(true);
            },
            Variant::Tonal);
    }
    pageControls(options, available);
    spacer(main, 9);
    if (hits.empty())
        main.emplace<Heading>(health ? "No current issues" : "No matching entries.", 15, 40);
    auto end = std::min(available, first + batch);
    links(main, {hits.begin() + first, hits.begin() + end}, false, health);
}

void Reader::State::revealChoice() {
    if (!selectRow)
        return;
    selectRow = false;
    auto *pick = body->find("wiki.selected");
    if (!pick)
        return;
    const auto y = pick->bounds.y, bottom = pick->bounds.bottom();
    if (y < body->bounds.y)
        body->scrollTo(body->offset() + y - body->bounds.y);
    else if (bottom > body->bounds.bottom())
        body->scrollTo(body->offset() + bottom - body->bounds.bottom());
}
void Reader::State::contents(Box &main) {
    if (!queryText.empty() || session.url().starts_with("group/")) {
        listings(main);
    } else if (session.url() == "home") {
        home(main);
    } else if (!book) {
        main.emplace<Heading>("Opening your handbook…", 20, 60, false);
    } else {
        main.emplace<Heading>("This page has moved or was removed.", 19, 50, false);
        main.emplace<Heading>(session.url(), 14, 32);
        command(main, "missing", "Search the handbook", "Find a replacement page", [this] { root.search(); });
    }
}

void Reader::State::projectContext(Box &box) {
    label(box, profile.contextLabel);
    auto matches = model.local(session.url());
    if (matches.empty()) {
        box.emplace<Heading>("No local guidance for this topic", 13, 32);
        return;
    }
    const auto direction = std::find_if(matches.begin(), matches.end(), [](const Hit &item) {
        return item.url.find("#module-") != item.url.npos && !item.preview.empty();
    });
    if (direction != matches.end()) {
        auto &tip = box.emplace<Label>(direction->preview, 13, false);
        tip.wordWrap = true;
        tip.flexShrink = 0;
        tip.semanticId = "wiki.localHelp";
        spacer(box, 9);
    }
    Hits guides, tasks;
    for (auto &entry : matches) {
        if (entry.url.find("#task-") != entry.url.npos) {
            auto suffix = entry.title.rfind(" (");
            if (suffix != std::string::npos)
                entry.title.resize(suffix);
            tasks.push_back(std::move(entry));
        } else if (entry.url.find("#module-") == entry.url.npos)
            guides.push_back(std::move(entry));
    }
    links(box, guides, true);
    if (!tasks.empty()) {
        spacer(box, 7);
        label(box, "PROJECT TASKS");
        links(box, tasks, true);
    }
    spacer(box, 12);
}

void Reader::State::rail(Box &box) {
    if (!profile.secondary.empty() && project != profile.primaryRoot)
        projectContext(box);
    if (!showSide) {
        label(box, "ON THIS PAGE");
        links(box, model.outline(session.url()), true);
        spacer(box, 12);
    }
    auto related = model.related(session.url());
    if (!related.empty()) {
        label(box, "RELATED READING");
        links(box, related, true);
    }
    const auto issues = model.health(session.url());
    if (!issues.empty()) {
        label(box, "REVIEW");
        const auto end = issues.begin() + std::min<size_t>(8, issues.size());
        links(box, {issues.begin(), end}, true, true);
        if (end != issues.end())
            command(box, "review.all", "View health", "See all diagnostics",
                    [this] { visit("group/Health"); });
    }
}

void Reader::State::articleHeader(Box &box) {
    const auto &url = session.url();
    const auto *page = model.page(url);
    auto kind = page ? page->value("kind", "") : "";
    const bool archived = kind == "review" || kind == "archive" || kind == "plan";
    const auto category = archived ? std::string("Archive") : page->value("group", "Guide");
    if (!slim) {
        command(box, "origin", category + "  /", "Browse " + category,
                [this, category] { visit("group/" + category); });
    }
    auto &heading = box.emplace<Label>(title(url), 13, true);
    heading.flexGrow = 1;
    heading.allowElide = true;
    heading.tooltip = url;
}

void Reader::State::actions() {
    clear(*tools);
    if (!hasArticle)
        return;
    articleHeader(*tools);
    auto id = anchorOf(session.url());
    if (highlight && id.starts_with("help-") && id.find('.') != id.npos)
        command(
            *tools, "show", profile.highlightLabel, "Highlight this control",
            [this, id] { highlight(id.substr(5)); }, Variant::Tonal);
    auto &star = icon(*tools, "star", "M6 3H18V21L12 17L6 21Z", "Bookmark   Ctrl+D", [this] {
        session.bookmark(destination());
        session.save();
        request();
    });
    star.variant = session.saved(destination()) ? Variant::Tonal : Variant::Ghost;
    star.states.checked = session.saved(destination());
    command(*tools, "find", "Find", "Find on page   Ctrl+F", [this] { showInput(false); });
    if (!slim) {
        command(*tools, "smaller", "A−", "Decrease text size", [this] { zoom(-.1f); });
        command(*tools, "larger", "A+", "Increase text size", [this] { zoom(.1f); });
        command(*tools, "source", "Source", "Open the source at this passage",
                [this] { source(session.url(), model.sourceLine(destination())); });
    }
    command(*tools, "context", "Links", "Related pages and project notes", [this] {
        contextVisible = !contextVisible;
        focusMode = false;
        request();
    });
    command(*tools, "focus", focusMode ? "Exit" : "Read", "Toggle distraction-free reading", [this] {
        focusMode = !focusMode;
        request();
    });
}

void Reader::State::tabStrip() {
    clear(*tabs);
    auto names = session.tabs();
    tabs->visible = names.size() > 1;
    if (!tabs->visible)
        return;
    auto count = std::max<size_t>(1, static_cast<size_t>(std::max(0.f, root.bounds.width - 280) / 155.f));
    auto first = session.active() >= count ? session.active() - count + 1 : 0;
    if (first > 0)
        icon(*tabs, "tab.previous", "M15 5L8 12L15 19", "Previous tab",
             [this, first] { history([this, first] { session.switchTab(first - 1); }); });
    for (size_t i = first; i < std::min(first + count, names.size()); ++i) {
        auto &button = command(
            *tabs, "tab." + std::to_string(i), title(names[i]), names[i],
            [this, i] { history([this, i] { session.switchTab(i); }); },
            i == session.active() ? Variant::Tonal : Variant::Ghost);
        button.maxSize.width = 175;
    }
    if (first + count < names.size())
        icon(*tabs, "tab.next", "M9 5L16 12L9 19", "Next tab",
             [this] { history([this] { session.switchTab(session.active() + 1); }); });
    icon(*tabs, "tab.close", "M6 6L18 18 M18 6L6 18", "Close active tab   Ctrl+W",
         [this] { history([this] { session.closeTab(); }); });
}

void Reader::State::settings() {
    theme->accessibleName = session.dark ? "Light" : "Dark";
    theme->visible = !highlight;
    back->states.enabled = session.canBack();
    forward->states.enabled = session.canForward();
    if (session.url() == "group/Reference")
        query->placeholder = "Filter API reference";
    else
        query->placeholder = slim ? "Search" : "Search guides, controls and symbols      Ctrl+K";
    projectButton->accessibleName = landing().value("project", displayPath(project));
    projectButton->maxSize.width = 165;
    projectButton->visible = !highlight;
    projectButton->tooltip = "Change project folder  ·  " + projectButton->accessibleName;
    input->visible = selectingProject || filterPage;
}

void Reader::State::update() {
    refresh = false;
    settings();
    const auto &url = session.url();
    const auto *page = model.page(url);
    hasArticle = queryText.empty() && page;
    if (hasArticle && lastArticle != url) {
        article->show(*page, anchorOf(url), session.dark);
        if (session.scroll() > 0)
            article->setScrollOffset({0, session.scroll()});
        lastArticle = url;
        if (filterPage)
            article->setFindQuery(input->text());
    }
    left->semanticId = "nav";
    body->semanticId = "list";
    right->semanticId = "rail";
    navigation(stack(*left, 12, 6));
    actions();
    tabStrip();
    if (hasArticle)
        rail(stack(*right, 14, 4));
    else
        contents(stack(*body, slim ? 12 : 24));
    if (resetScroll) {
        right->scrollTo(0);
        body->scrollTo(0);
        left->scrollTo(0);
        resetScroll = false;
    }
    root.requestFrame();
}

void Reader::State::resizePanels(Rect area) {
    const float w = area.width;
    docked = highlight && area.height < 230 && hasArticle;
    bool small = w < 1000, compact = w < 635;
    bool side = (small == menu) && !focusMode && !docked;
    bool stackCards = w - (side ? 226.f : 0.f) < 760;
    if (narrow != small || slim != compact || stacked != stackCards || side != showSide) {
        if (slim != compact)
            contextVisible = !compact;
        narrow = small;
        slim = compact;
        stacked = stackCards;
        showSide = side;
        request();
    }
    sideWidth = side ? std::min(225.f, w) : 0;
    header = slim ? 43 : 60;
}

void Reader::State::layout(Rect area) {
    resizePanels(area);
    const float w = area.width;
    const float pad = slim ? 10.f : 16.f;
    const bool rail = hasArticle && contextVisible && !focusMode && !docked;
    rightWidth = rail ? std::min(248.f, std::max(0.f, w - sideWidth - 275)) : 0;
    const float x = area.x + sideWidth;
    const float stripW = std::max(0.f, w - sideWidth - 2 * pad);
    float y = area.y + header;
    left->visible = showSide;
    left->arrange({area.x, y, sideWidth, std::max(0.f, area.bottom() - y)});
    bar->visible = !focusMode && !docked;
    bar->arrange({x + pad, area.y + 4, stripW, header - 8});
    if (!bar->visible)
        y = area.y + 3;
    auto placeBand = [&](Widget *band, bool show, float yOff, float h, float advance) {
        band->visible = show;
        if (!show)
            return;
        band->arrange({x + pad, y + yOff, stripW, h});
        y += advance;
    };
    placeBand(tabs, bar->visible && session.tabs().size() > 1, 0, 32, 36);
    placeBand(tools, hasArticle && !docked, 3, 31, 38);
    placeBand(input, input->visible, 0, 35, 40);
    top = y;
    status->visible = !status->accessibleName.empty();
    status->arrange({x + pad, area.bottom() - 26, stripW, 25});
    const float height = std::max(0.f, area.bottom() - y - (status->visible ? 27 : 0));
    const float space = std::max(0.f, w - sideWidth - rightWidth);
    right->visible = rightWidth > 0;
    right->arrange({area.right() - rightWidth, y, rightWidth, height});
    article->visible = hasArticle;
    body->visible = !hasArticle;
    inset = std::max(slim ? 10.f : 24.f, (space - 850.f) / 2);
    if (hasArticle)
        article->arrange({x + inset, y + 4, std::max(0.f, space - 2 * inset), std::max(0.f, height - 8)});
    else {
        const float extra = std::max(0.f, (space - 1070) / 2);
        body->arrange({x + extra, y, space - 2 * extra, height});
        revealChoice();
    }
}

void Reader::State::paint(Painter &p, UiContext &c) {
    auto b = root.bounds;
    auto &t = c.theme;
    fill(p, c, b, t.window);
    if (showSide) {
        fill(p, c, {b.x, b.y, sideWidth, b.height}, t.surface);
        fill(p, c, {b.x + sideWidth - 1, b.y, 1, b.height}, faded(t.text, 22));
        mark(p, c, b.x + 20, b.y + (header - 18.f) * .5f, 1, t.accent);
        c.text(p, {b.x + 56, b.y, sideWidth - 62, header}, "Shadow Wiki", t.text, 18, false, true, 700);
    }
    if (right->visible) {
        const float railH = std::max(0.f, b.bottom() - top);
        fill(p, c, {right->bounds.x, top, right->bounds.width, railH}, faded(t.surface, 175));
        fill(p, c, {right->bounds.x, top, 1, railH}, faded(t.text, 22));
    }
    if (bar->visible)
        fill(p, c, {b.x, b.y + header - 1, b.width, 1}, faded(t.text, 21));
    if (hasArticle && tools->visible)
        fill(p, c, {b.x + sideWidth, top - 1, b.width - sideWidth, 1}, faded(t.text, 18));
}
} // namespace shadowwiki
