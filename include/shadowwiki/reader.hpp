#pragma once

#include "shadowwiki/model.hpp"
#include "shadowwiki/source.hpp"
#include <filesystem>
#include <functional>
#include <memory>
#include <nuski/ui/widget.h>

// The same widget runs in a Nuski application and inside an existing UI loop.
namespace shadowwiki {
class Reader : public nuski::ui::Widget {
  public:
    using Highlight = std::function<void(std::string)>;
    explicit Reader(Profile profile, std::filesystem::path project = {}, Highlight highlight = {},
                    bool persist = true);
    ~Reader() override;
    void attach(nuski::ui::UiContext &context);
    void tick();
    void open(std::string url);
    void help(std::string key);
    void search(std::string text = {});
    bool ready() const;
    std::string currentUrl() const;
    std::function<void()> returnToEditor;

    nuski::gfx::SizeF measure(float width, float height) override;
    void arrange(nuski::gfx::RectF) override;
    void paint(nuski::gfx::Painter &, nuski::ui::UiContext &) override;
    bool onKey(const nuski::window::KeyEvent &, nuski::ui::UiContext &) override;

  private:
    struct State;
    std::unique_ptr<State> state_;
};
} // namespace shadowwiki
