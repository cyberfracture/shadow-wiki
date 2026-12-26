#include "shadowwiki/article.hpp"
#include "shadowwiki/rich_blocks.hpp"

#include <nlohmann/json.hpp>
#include <nuski/ui/ui_context.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace shadowwiki {
using namespace nuski;
using window::Key;

Article::Article() {
    semanticId = "wiki.article";
    accessibleName = "Documentation";
    preferred = {0, 0};
    flexGrow = 1;
}

void Article::show(const nlohmann::json &page, const std::string &anchor, bool dark) {
    auto article = formatArticle(page, dark);
    setFindQuery({});
    setDocument(std::move(article.body));
    accessibleName = page.value("title", "Documentation");
    targets_ = std::move(article.targets);
    sections_ = std::move(article.sections);
    code_ = std::move(article.code);
    copied_.reset();
    goTo(anchor);
}

void Article::goTo(const std::string &anchor) {
    keyboard_.reset();
    auto position = targets_.find(anchor);
    if (position == targets_.end() || !scrollToBlock(position->second))
        setScrollOffset({});
}

std::string Article::currentAnchor(const std::string &requested) const {
    const auto &boxes = layout().blockBounds();
    // Near the end of a page the final heading cannot reach the top. Retain
    // the requested section while the viewport is at its clamped position.
    auto target = targets_.find(requested);
    if (target != targets_.end() && target->second < boxes.size()) {
        auto bottom = std::max(0.f, layout().height() - bounds.height / zoom());
        auto aligned = std::min(bottom, boxes[target->second].y);
        if (std::abs(aligned - scrollOffset().y) <= 1)
            return requested;
    }
    for (auto it = sections_.rbegin(); it != sections_.rend(); ++it)
        if (it->first < boxes.size() && boxes[it->first].y <= scrollOffset().y + 1)
            return it->second;
    return {};
}

Article::Rect Article::screen(Rect rect) const {
    auto offset = scrollOffset();
    return {bounds.x + (rect.x - offset.x) * zoom(), bounds.y + (rect.y - offset.y) * zoom(),
            rect.width * zoom(), rect.height * zoom()};
}

Article::Rect Article::thumb() const {
    float height = layout().height() * zoom();
    if (height <= bounds.height || bounds.height < 32)
        return {};
    float size = std::max(24.f, bounds.height * bounds.height / height);
    float top = scrollOffset().y * zoom() * (bounds.height - size) / (height - bounds.height);
    return {bounds.right() - 9, bounds.y + top, 6, size};
}

void Article::scrollBarTo(float y) {
    float track = bounds.height - thumb().height;
    if (track > 0) {
        float position = (y - *drag_ - bounds.y) / track;
        setScrollOffset({scrollOffset().x, position * (layout().height() - bounds.height / zoom())});
    }
}

Article::Rect Article::copyButton(std::size_t block) const {
    const auto &boxes = layout().blockBounds();
    if (block >= boxes.size())
        return {};
    const auto rect = screen(boxes[block]);
    float scale = std::min(1.5f, zoom());
    return {rect.right() - 74 * scale, rect.y + 5 * scale, 64 * scale, 23 * scale};
}

std::optional<std::size_t> Article::codeAt(float x, float y) const {
    if (ui::contains(clippedBounds, x, y))
        for (const auto &entry : code_)
            if (ui::contains(copyButton(entry.first), x, y))
                return entry.first;
    return {};
}

void Article::copy(std::size_t block, ui::UiContext &ctx) {
    ctx.copy(document().blocks.at(block).text);
    copied_ = block;
    requestFrame();
}

bool Article::copyVisible(ui::UiContext &ctx) {
    const auto &boxes = layout().blockBounds();
    for (const auto &entry : code_) {
        if (entry.first < boxes.size() && !screen(boxes[entry.first]).intersected(clippedBounds).empty()) {
            copy(entry.first, ctx);
            return true;
        }
    }
    return false;
}

void Article::drawCodeBars(gfx::Painter &painter, ui::UiContext &ctx) const {
    float scale = std::min(1.5f, zoom());
    for (const auto &[index, language] : code_) {
        auto button = copyButton(index);
        if (button.intersected(clippedBounds).empty())
            continue;
        auto bar = screen(layout().blockBounds()[index]);
        const auto &theme = ctx.theme;
        Rect label{bar.x + 16 * scale, button.y, std::max(0.f, button.x - bar.x - 24 * scale), button.height};
        ctx.text(painter, label, language.empty() ? "Code" : language, theme.textSecondary, 12 * scale);
        ctx.surface(painter, button, theme.surfaceRaised, 5 * scale, theme.border);
        ctx.text(painter, button, copied_ == index ? "Copied" : "Copy", theme.text, 12 * scale, true);
    }
}

void Article::paint(gfx::Painter &painter, ui::UiContext &ctx) {
    DocumentView::paint(painter, ctx);
    painter.pushClip(ctx.physical(clippedBounds));
    if (activeLink()) {
        auto rect = screen(layout().runs()[*keyboard_].rect);
        ctx.surface(painter, rect, {0, 0, 0, 0}, 2, ctx.theme.focusRing, 2);
    }
    drawCodeBars(painter, ctx);
    auto bar = thumb();
    if (!bar.empty())
        ctx.fill(painter, bar, drag_ ? ctx.theme.accent : ctx.theme.scrollbar, 3);
    painter.popClip();
}

bool Article::activeLink() const {
    const auto &runs = layout().runs();
    return keyboard_ && *keyboard_ < runs.size() && !runs[*keyboard_].style.href.empty() &&
           !screen(runs[*keyboard_].rect).intersected(clippedBounds).empty();
}

// Limit Tab stops to the visible passage. A reference can have thousands of
// links before the heading opened with F1. Wrapped pieces of one
// hyperlink count as one keyboard stop, including mixed emphasis within it.
bool Article::cycleLinks(bool reverse) {
    const auto &runs = layout().runs();
    if (!activeLink())
        keyboard_.reset();
    auto at = keyboard_.value_or(reverse ? runs.size() : 0);
    auto previous = keyboard_ ? runs[at].style.href : std::string{};
    if (keyboard_ && !reverse)
        ++at;
    while (reverse ? at > 0 : at < runs.size()) {
        auto index = reverse ? --at : at++;
        const auto &run = runs[index];
        if (run.style.href.empty() || screen(run.rect).intersected(clippedBounds).empty()) {
            previous.clear();
            continue;
        }
        if (run.style.href == previous)
            continue;
        keyboard_ = index;
        auto rect = screen(run.rect);
        if (rect.y < bounds.y || rect.bottom() > bounds.bottom())
            setScrollOffset({scrollOffset().x, run.rect.y - 12});
        linkHovered.emit(run.style.href);
        requestFrame();
        return true;
    }
    keyboard_.reset();
    return false;
}

bool Article::onKey(const window::KeyEvent &event, ui::UiContext &ctx) {
    if (!event.pressed)
        return false;
    const bool shift = event.mods & window::ModShift;
    const bool ctrl = event.mods & (window::ModCtrl | window::ModSuper);
    if (event.key == Key::C && ctrl && shift)
        return copyVisible(ctx);
    if (event.key == Key::Tab && !ctrl)
        return cycleLinks(shift);
    if (event.key == Key::Return && activeLink()) {
        linkActivated.emit(layout().runs()[*keyboard_].style.href);
        return true;
    }
    return DocumentView::onKey(event, ctx);
}

bool Article::onPointer(const window::PointerButtonEvent &event, ui::UiContext &ctx) {
    if (event.button != window::MouseButton::Left)
        return false;
    keyboard_.reset();
    auto code = codeAt(event.x, event.y);
    if (event.pressed) {
        copied_.reset();
        auto bar = thumb();
        if (!bar.empty() && event.x >= bar.x - 3) {
            drag_ = ui::contains(bar, event.x, event.y) ? event.y - bar.y : bar.height / 2;
            scrollBarTo(event.y);
            return true;
        }
        pressedCode_ = code;
        if (pressedCode_)
            return true;
    } else if (pressedCode_ || drag_) {
        if (code && pressedCode_ == code)
            copy(*code, ctx);
        onCancel();
        return true;
    }
    return DocumentView::onPointer(event, ctx);
}

bool Article::onMove(const window::PointerMoveEvent &event, ui::UiContext &ctx) {
    if (drag_) {
        scrollBarTo(event.y);
        return true;
    }
    auto bar = thumb();
    toolHover_ = codeAt(event.x, event.y).has_value() || (!bar.empty() && event.x >= bar.x - 3);
    return DocumentView::onMove(event, ctx);
}

void Article::onCancel() {
    pressedCode_.reset();
    drag_.reset();
    toolHover_ = false;
    DocumentView::onCancel();
}

void Article::onFocus(bool focused) {
    if (!focused)
        keyboard_.reset();
    DocumentView::onFocus(focused);
}

window::CursorShape Article::cursorShape() const {
    return toolHover_ ? window::CursorShape::Pointer : DocumentView::cursorShape();
}
} // namespace shadowwiki
