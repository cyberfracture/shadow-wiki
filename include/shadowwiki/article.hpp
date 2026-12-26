#pragma once

#include <nlohmann/json_fwd.hpp>
#include <nuski/richtext/document_view.h>

#include <map>
#include <optional>
#include <string>

namespace shadowwiki {

// Content only. Navigation policy and the lifetime of the catalogue belong to the host.
class Article final : public nuski::richtext::DocumentView {
  public:
    Article();
    void show(const nlohmann::json &page, const std::string &anchor, bool dark);
    void goTo(const std::string &anchor);
    std::string currentAnchor(const std::string &requested = {}) const;

    void paint(nuski::gfx::Painter &, nuski::ui::UiContext &) override;
    bool onKey(const nuski::window::KeyEvent &, nuski::ui::UiContext &) override;
    bool onPointer(const nuski::window::PointerButtonEvent &, nuski::ui::UiContext &) override;
    bool onMove(const nuski::window::PointerMoveEvent &, nuski::ui::UiContext &) override;
    void onCancel() override;
    void onFocus(bool) override;
    nuski::window::CursorShape cursorShape() const override;

  private:
    using Rect = nuski::gfx::RectF;
    std::map<std::string, std::size_t> targets_;
    std::map<std::size_t, std::string> sections_, code_;
    std::optional<std::size_t> keyboard_, pressedCode_, copied_;
    std::optional<float> drag_;
    bool toolHover_{};
    Rect screen(Rect rect) const;
    Rect thumb() const;
    Rect copyButton(std::size_t block) const;
    std::optional<std::size_t> codeAt(float x, float y) const;
    void copy(std::size_t block, nuski::ui::UiContext &ctx);
    bool copyVisible(nuski::ui::UiContext &ctx);
    bool activeLink() const;
    bool cycleLinks(bool reverse);
    void drawCodeBars(nuski::gfx::Painter &painter, nuski::ui::UiContext &ctx) const;
    void scrollBarTo(float y);
};
} // namespace shadowwiki
