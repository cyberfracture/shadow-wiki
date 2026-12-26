#pragma once
#include "shadowwiki/article.hpp"
#include "shadowwiki/reader.hpp"
#include "shadowwiki/session.hpp"
#include <chrono>
#include <nuski/ui/controls.h>
#include <nuski/ui/scroll_area.h>
#include <nuski/ui/text_controls.h>
#include <utility>

namespace shadowwiki {
namespace ui = nuski::ui;
namespace fs = std::filesystem;
using Box = ui::FlexBox;
using Rect = nuski::gfx::RectF;
using Action = std::function<void()>;
using Hits = std::vector<Hit>;

struct Reader::State {
    Reader &root;
    Profile profile;
    Highlight highlight;
    bool persist;
    fs::path project;
    std::unique_ptr<Source> library;
    Session session;
    Model model;
    ui::UiContext *context{};
    std::shared_ptr<const nlohmann::json> book;
    Article *article{};
    ui::ScrollArea *left{}, *body{}, *right{};
    Box *bar{}, *tools{}, *tabs{};
    ui::LineEdit *query{}, *input{};
    ui::Label *status{};
    ui::Button *back{}, *forward{}, *theme{}, *projectButton{};
    std::string pendingHelp, queryText, notice, lastArticle, refFilter{"All"};
    size_t selected{}, first{}, available{};
    bool selectRow{}, historyIssues{}, docked{};
    static constexpr size_t batch = 48;
    bool menu{}, contextVisible{true}, focusMode{}, showHistory{}, filterPage{}, selectingProject{};
    bool refresh{true}, resetScroll{true}, narrow{}, slim{}, stacked{}, showSide{}, hasArticle{};
    float inset{}, sideWidth{}, rightWidth{}, top{}, header{};
    std::chrono::steady_clock::time_point noticeUntil{};
    State(Reader &, Profile, fs::path, Highlight, bool);
    ~State();
    void connect(ui::UiContext &ctx);
    void start(fs::path folder);
    void remember();
    void visit(std::string url);
    void history(const Action &fn);
    void restore();
    void reload();
    void tick();
    void request(bool scroll = false);
    void move(int step);
    void confirm();
    void showHelp();
    void setQuery(std::string text);
    void escape();
    void showInput(bool projectPath);
    void acceptInput();
    void selectProject(std::string path);
    void setTheme();
    void zoom(float delta);
    void message(std::string text);
    void source(std::string url, int line = 1);
    void follow(std::string url);
    std::string title(const std::string &url) const;
    Hits results() const;
    Hits recent(const std::vector<std::string> &urls) const;
    std::string destination() const;
    bool handle(const nuski::window::KeyEvent &key);
    void toolbar();
    void resizePanels(Rect area);
    void layout(Rect area);
    void revealChoice();
    void pageControls(Box &box, size_t count);
    void referenceControls(Box &box);
    void articleHeader(Box &box);
    void paint(ui::Painter &, ui::UiContext &);
    void update();
    void navigation(Box &);
    void categories(Box &);
    const nlohmann::json &landing() const;
    void contents(Box &);
    void listings(Box &);
    void home(Box &);
    void rail(Box &);
    void projectContext(Box &);
    void actions();
    void tabStrip();
    void settings();
    void shortcuts();
    void links(Box &, const Hits &, bool small = false, bool diagnostic = false);
};
} // namespace shadowwiki
