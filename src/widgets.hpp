#pragma once
#include <nuski/ui/controls.h>
#include <nuski/ui/icons.h>
#include <nuski/ui/text_controls.h>

namespace shadowwiki {

// Draw essential actions independently of glyph coverage in the system UI font.
inline auto symbol(std::string path) {
    std::string svg = "<svg viewBox='0 0 24 24' fill='none' stroke='white' stroke-width='1.85' "
                      "stroke-linecap='round' stroke-linejoin='round'><path d='" +
                      path + "'/></svg>";
    return [svg = std::move(svg)](unsigned px) { return nuski::ui::icons::render(svg, px); };
}

class Lookup final : public nuski::ui::LineEdit {
  public:
    std::function<void(int)> move;
    bool onKey(const nuski::window::KeyEvent &event, nuski::ui::UiContext &ctx) override {
        using nuski::window::Key;
        if (event.pressed && !event.mods && (event.key == Key::Down || event.key == Key::Up)) {
            move(event.key == Key::Down ? 1 : -1);
            return true;
        }
        return LineEdit::onKey(event, ctx);
    }
};
} // namespace shadowwiki
