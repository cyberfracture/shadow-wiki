#include "reader_state.hpp"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <nuski/desktop/open_external.h>

namespace shadowwiki {
using namespace nuski;
using window::Key;
namespace {
std::string withoutAnchor(const std::string &url) { return url.substr(0, url.find('#')); }
std::string anchorOf(const std::string &url) {
    const auto split = url.find('#');
    return split == url.npos ? std::string{} : url.substr(split + 1);
}
std::string utf8(const fs::path &path) {
    auto bytes = path.u8string();
    return {bytes.begin(), bytes.end()};
}

fs::path sourcePath(const Profile &profile, const fs::path &root, const std::string &url) {
    const bool primary = url.starts_with(profile.primary);
    if (!primary && (profile.secondary.empty() || !url.starts_with(profile.secondary)))
        return {};
    const auto &base = primary && !profile.primaryRoot.empty() ? profile.primaryRoot : root;
    const auto relative = withoutAnchor(url).substr(url.find('/') + 1);
    if (relative.find('\0') != std::string::npos)
        return {};
    const auto path = base / fs::path(std::u8string(relative.begin(), relative.end()));
    const auto view = path.lexically_relative(base);
    std::error_code ec;
    if (view.empty() || *view.begin() == ".." || path != fs::canonical(path, ec) || ec)
        return {};
    return path;
}

bool isGroup(const std::string &route) { return route.starts_with("group/"); }
} // namespace

Reader::State::State(Reader &owner, Profile settings, fs::path folder, Highlight signal, bool save)
    : root(owner), profile(std::move(settings)), highlight(std::move(signal)), persist(save && !highlight),
      session({}) {
    if (!profile.connect)
        throw std::invalid_argument("A reader needs a source factory");
    if (!profile.primaryRoot.empty())
        profile.primaryRoot = fs::canonical(profile.primaryRoot);
    else if (folder.empty())
        folder = fs::current_path();
    toolbar();
    left = &root.emplace<ui::ScrollArea>();
    right = &root.emplace<ui::ScrollArea>();
    body = &root.emplace<ui::ScrollArea>();
    article = &root.emplace<Article>();
    article->keep(article->linkActivated.connect([this](std::string href) { follow(std::move(href)); }));
    status = &root.emplace<ui::Label>("", 12, true);
    status->semanticId = "wiki.status";
    status->allowElide = true;
    start(std::move(folder));
}

Reader::State::~State() {
    remember();
    session.save();
}

void Reader::State::start(fs::path folder) {
    auto next = fs::canonical(folder.empty() ? profile.primaryRoot : folder);
    auto source = profile.connect(next);
    if (!source)
        throw std::invalid_argument("A reader needs a documentation source");
    project = std::move(next);
    library = std::move(source);
    session = Session(persist && profile.storage ? profile.storage(project) : fs::path{});
    book.reset();
    model.reset({});
    article->setDocument({});
    article->setZoom(session.zoom);
    lastArticle.clear();
    pendingHelp.clear();
    hasArticle = false;
    notice.clear();
    refresh = true;
    if (context)
        setTheme();
}

void Reader::State::connect(ui::UiContext &ctx) {
    context = &ctx;
    if (!highlight) {
        setTheme();
        shortcuts();
    }
    tick();
}

void Reader::State::shortcuts() {
#ifdef __APPLE__
    constexpr auto control = window::ModSuper;
#else
    constexpr auto control = window::ModCtrl;
#endif
    context->shortcut(Key::K, control, [this] { root.search(); });
    context->shortcut(Key::F, control, [this] { showInput(false); });
    context->shortcut(Key::D, control, [this] {
        if (hasArticle) {
            session.bookmark(destination());
            request();
        }
    });
    context->shortcut(Key::T, control, [this] { history([this] { session.newTab("home"); }); });
    context->shortcut(Key::W, control, [this] { history([this] { session.closeTab(); }); });
    context->shortcut(Key::Left, window::ModAlt, [this] { history([this] { session.back(); }); });
    context->shortcut(Key::Right, window::ModAlt, [this] { history([this] { session.forward(); }); });
    context->shortcut(Key::Escape, window::ModNone, [this] { escape(); });
}

void Reader::State::setTheme() {
    if (highlight)
        return;
    auto theme = themeTokens(session.dark ? Theme::Midnight : Theme::Daylight);
    theme.window = session.dark ? Color{15, 20, 28} : Color{251, 252, 253};
    theme.surface = session.dark ? Color{22, 29, 39} : Color{241, 244, 248};
    theme.surfaceRaised = session.dark ? Color{27, 36, 48} : Color{255, 255, 255};
    theme.surfaceSunken = session.dark ? Color{13, 18, 25} : Color{232, 237, 243};
    theme.text = session.dark ? Color{234, 241, 247} : Color{23, 36, 52};
    theme.textSecondary = session.dark ? Color{163, 180, 200} : Color{75, 94, 117};
    theme.accent = session.dark ? Color{91, 224, 191} : Color{0, 112, 97};
    theme.onAccent = session.dark ? Color{12, 32, 29} : Color{255, 255, 255};
    theme.focusRing = theme.accent;
    context->followSystemTheme = false;
    context->setTheme(theme);
    request();
}

void Reader::State::request(bool scroll) {
    refresh = true;
    resetScroll |= scroll;
    root.requestFrame();
}

void Reader::State::message(std::string text) {
    notice = std::move(text);
    noticeUntil = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    root.requestFrame();
}

void Reader::State::remember() {
    if (hasArticle && !lastArticle.empty() && lastArticle == session.url())
        session.remember(session.url(), article->scrollOffset().y);
}

std::string Reader::State::destination() const {
    auto url = session.url();
    auto anchor = article->currentAnchor(anchorOf(url));
    if (!anchor.empty() && !anchorOf(url).starts_with("help-"))
        url = withoutAnchor(url) + "#" + anchor;
    return url;
}

void Reader::State::restore() {
    menu = filterPage = selectingProject = focusMode = false;
    first = selected = 0;
    selectRow = false;
    query->setText({});
    input->setText({});
    queryText.clear();
    article->setFindQuery({});
    lastArticle.clear();
    hasArticle = false;
    request(true);
}

void Reader::State::history(const Action &fn) {
    remember();
    fn();
    restore();
}

void Reader::State::visit(std::string url) {
    if (url.empty())
        return;
    pendingHelp.clear();
    history([&] {
        if (session.url() == url)
            session.remember(url, 0);
        else
            session.visit(std::move(url));
    });
}

void Reader::State::showHelp() {
    const auto url = model.help(pendingHelp);
    visit(url.empty() ? profile.fallback : url);
    if (url.empty())
        message("No detailed help for this control.");
}

void Reader::State::reload() {
    auto snapshot = library->catalog();
    if (snapshot != book) {
        remember();
        const auto previous = book; // Keep the old page alive through the content comparison.
        const auto *oldPage = model.page(lastArticle);
        book = std::move(snapshot);
        model.reset(book);
        if (!pendingHelp.empty() && book)
            showHelp();
        auto url = model.resolve(session.url());
        if (!url.empty() && url != session.url())
            session.remember(url, 0);
        const auto *current = model.page(lastArticle);
        if (!oldPage || !current || oldPage->at("blocks") != current->at("blocks"))
            lastArticle.clear();
        request();
    }
    root.requestFrame();
}

void Reader::State::tick() {
    if (library->poll())
        reload();
    if (!notice.empty() && std::chrono::steady_clock::now() > noticeUntil) {
        notice.clear();
        root.requestFrame();
    }
    std::string text = notice.empty() ? library->status() : notice;
    if (text.empty() && !book)
        text = "Building the local search index…";
    if (text != status->accessibleName) {
        status->accessibleName = text;
        status->tooltip = text;
        root.requestFrame();
    }
    if (context && refresh)
        update();
}

std::string Reader::State::title(const std::string &url) const {
    const auto *entry = model.page(url);
    if (entry)
        return entry->at("title").get<std::string>();
    if (url == "home")
        return "Home";
    if (url == "group/Current")
        return landing().value("guides", "All pages");
    if (isGroup(url))
        return url.substr(6);
    return withoutAnchor(url);
}

Hits Reader::State::recent(const std::vector<std::string> &urls) const {
    Hits entries;
    for (const auto &url : urls) {
        auto actual = model.resolve(url);
        if (!actual.empty())
            entries.push_back({actual, title(url), withoutAnchor(actual)});
    }
    return entries;
}

Hits Reader::State::results() const {
    if (session.url() == "group/Reference")
        return model.reference(refFilter, queryText);
    if (!queryText.empty())
        return model.search(queryText, showHistory, 500);
    const auto &route = session.url();
    if (route == "group/Bookmarks")
        return recent(session.bookmarks);
    if (route == "group/Recent")
        return recent(session.recent);
    if (route == "group/Health") {
        auto issues = model.health();
        if (!historyIssues)
            std::erase_if(issues, [this](const Hit &h) {
                auto *p = model.page(h.url);
                auto kind = p ? p->value("kind", "") : "";
                return !h.subtitle.starts_with("error") &&
                       (kind == "archive" || kind == "plan" || kind == "review");
            });
        return issues;
    }
    return model.browse(isGroup(route) ? route.substr(6) : title(route));
}

void Reader::State::source(std::string url, int line) {
    const auto file = sourcePath(profile, project, url);
    if (!openSource(file, std::max(1, line))) {
        context->copy(file.empty() ? url : utf8(file));
        message("Source path copied. Set SHADOW_WIKI_EDITOR to open it in an editor.");
    }
}

void Reader::State::follow(std::string url) {
    if (url.starts_with("https://") || url.starts_with("http://") || url.starts_with("mailto:")) {
        if (!desktop::openExternal(url))
            message("Could not open the external link.");
    } else if (model.page(url))
        visit(std::move(url));
    else
        source(std::move(url));
}

void Reader::State::zoom(float delta) {
    session.zoom = std::clamp(session.zoom + delta, 0.75f, 2.5f);
    article->setZoom(session.zoom);
    request();
}

void Reader::State::showInput(bool projectPath) {
    if (!projectPath && !hasArticle) {
        root.search(queryText);
        return;
    }
    selectingProject = projectPath;
    filterPage = !projectPath;
    input->placeholder = projectPath ? "Project folder" : "Find on page";
    input->accessibleName = projectPath ? "Choose project folder" : "Find on page";
    input->setText(projectPath ? utf8(project) : "");
    input->select(0, input->text().size());
    input->visible = true;
    context->focus(input);
    request();
}

void Reader::State::selectProject(std::string path) {
    std::error_code ec;
    auto dir = path.empty() ? profile.primaryRoot : fs::path(std::u8string(path.begin(), path.end()));
    if (dir.empty())
        dir = fs::current_path(ec);
    if (!fs::is_directory(dir, ec)) {
        message("Enter a local project folder.");
        return;
    }
    remember();
    const auto url = session.url();
    float scroll = session.scroll();
    session.save();
    try {
        start(std::move(dir));
    } catch (const fs::filesystem_error &) {
        message("That folder cannot be opened.");
        return;
    }
    restore();
    if (!profile.secondary.empty() && url.starts_with(profile.primary))
        session.remember(url, scroll);
}

void Reader::State::setQuery(std::string text) {
    if (queryText == text)
        return;
    if (queryText.empty())
        remember();
    queryText = std::move(text);
    first = selected = 0;
    selectRow = false;
    request(true);
}

void Reader::State::move(int step) {
    if (!available || queryText.empty())
        return;
    if (step > 0 && selected + 1 < available)
        ++selected;
    if (step < 0 && selected)
        --selected;
    first = selected / batch * batch;
    selectRow = true;
    request();
}

void Reader::State::acceptInput() {
    if (selectingProject)
        selectProject(input->text());
    else if (filterPage)
        article->nextFindMatch();
}

void Reader::State::confirm() {
    if (queryText.empty())
        return;
    auto hits = results();
    if (!hits.empty())
        visit(hits[std::min(selected, hits.size() - 1)].url);
}

void Reader::State::escape() {
    if (selectingProject || filterPage) {
        selectingProject = filterPage = false;
        article->setFindQuery({});
        context->focus(article->visible ? static_cast<Widget *>(article) : nullptr);
    } else if (!queryText.empty())
        query->setText({});
    else if (root.returnToEditor)
        root.returnToEditor();
    else {
        menu = focusMode = false;
        context->focus(nullptr);
    }
    request();
}

bool Reader::State::handle(const window::KeyEvent &key) {
    if (!key.pressed)
        return false;
    if (key.key == Key::Escape)
        escape();
    else if (key.key == Key::F && key.mods == window::ModCtrl)
        showInput(false);
    else if (key.key == Key::K && key.mods == window::ModCtrl)
        root.search();
    else if (key.key == Key::F3) {
        if (key.mods & window::ModShift)
            article->prevFindMatch();
        else
            article->nextFindMatch();
    } else
        return false;
    return true;
}

Reader::Reader(Profile profile, fs::path folder, Highlight highlight, bool persist)
    : state_(std::make_unique<State>(*this, std::move(profile), std::move(folder), std::move(highlight),
                                     persist)) {
    semanticId = "wiki.reader";
    accessibleName = "Shadow Wiki";
    flexGrow = 1;
}
Reader::~Reader() = default;
void Reader::attach(ui::UiContext &ctx) { state_->connect(ctx); }
void Reader::tick() { state_->tick(); }
void Reader::open(std::string url) { state_->visit(std::move(url)); }
void Reader::help(std::string key) {
    state_->pendingHelp = std::move(key);
    if (state_->book)
        state_->showHelp();
}
void Reader::search(std::string text) {
    state_->pendingHelp.clear();
    state_->selectingProject = state_->filterPage = state_->focusMode = false;
    if (state_->session.url() == "group/Reference" && text.empty())
        state_->visit("home");
    state_->query->setText(text);
    state_->setQuery(text);
    if (state_->context)
        state_->context->focus(state_->query);
    state_->request();
}
bool Reader::ready() const { return state_->book && state_->pendingHelp.empty() && !state_->refresh; }
std::string Reader::currentUrl() const { return state_->session.url(); }
gfx::SizeF Reader::measure(float width, float height) {
    return sized({std::min(900.f, width), std::min(600.f, height)});
}
void Reader::arrange(Rect area) {
    setBounds(area);
    state_->layout(area);
}
void Reader::paint(ui::Painter &p, ui::UiContext &ctx) { state_->paint(p, ctx); }
bool Reader::onKey(const window::KeyEvent &key, ui::UiContext &) { return state_->handle(key); }
} // namespace shadowwiki
