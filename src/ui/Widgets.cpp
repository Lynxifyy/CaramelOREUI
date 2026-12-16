#include "ui/Widgets.h"

#include <algorithm>
#include <cmath>

#include "ui/Icons.h"

namespace caramel::ui {
namespace {

Color blend(const Color& base, const Color& target, float t) { return mix(base, target, t); }

float centered(float outer, float inner) { return outer * 0.5F - inner * 0.5F; }

}  // namespace

void UiContext::beginFrame(float deltaSeconds) {
    dt = std::clamp(deltaSeconds, 0.0F, 0.1F);
    focusables_.clear();
    if (pointer.pressed) {
        clickCandidate_.clear();
    }
}

void UiContext::endFrame() {
    // Typed characters and Backspace are per-frame input: the platform layer
    // fills them before App::frame, the focused widget consumes them while
    // drawing, and the frame closes the window on them.
    typed.clear();
    backspace = false;
    for (Action action : actions) {
        if (action == Action::Up || action == Action::Down || action == Action::Left ||
            action == Action::Right) {
            navigate(action);
            break;
        }
    }
    actions.clear();
    if (!pointer.pressed && !pointer.released) {
        pointer.scroll = 0.0F;
        pointer.dragX = 0.0F;
        pointer.dragY = 0.0F;
    }
    pointer.pressed = false;
    pointer.released = false;
}

bool UiContext::hovered(const Rect& rect) const { return rect.contains(pointer.x, pointer.y); }

bool UiContext::clicked(const Rect& rect) {
    if (pointer.pressed && hovered(rect)) {
        clickCandidate_ = "pointer";
        return false;
    }
    if (pointer.released && hovered(rect) && clickCandidate_ == "pointer") {
        clickCandidate_.clear();
        return true;
    }
    return false;
}

void UiContext::registerFocusable(std::string_view id, const Rect& rect) {
    focusables_.push_back(Focusable{std::string(id), rect});
}

void UiContext::focus(std::string_view id) { focusedId_ = std::string(id); }

bool UiContext::focused(std::string_view id) const { return !id.empty() && focusedId_ == id; }

bool UiContext::confirmPressed() const {
    return actionPressed(Action::Confirm);
}

bool UiContext::backPressed() const { return actionPressed(Action::Back); }

bool UiContext::actionPressed(Action action) const {
    return std::find(actions.begin(), actions.end(), action) != actions.end();
}

UiContext::WidgetState& UiContext::widget(std::string_view id) { return widgets_[std::string(id)]; }

void UiContext::navigate(Action action) {
    if (focusables_.empty()) {
        return;
    }
    const Focusable* current = nullptr;
    for (const auto& focusable : focusables_) {
        if (focusable.id == focusedId_) {
            current = &focusable;
            break;
        }
    }
    if (current == nullptr) {
        focusedId_ = focusables_.front().id;
        return;
    }
    const float cx = current->rect.x + current->rect.w * 0.5F;
    const float cy = current->rect.y + current->rect.h * 0.5F;
    const Focusable* best = nullptr;
    float bestScore = 0.0F;
    for (const auto& candidate : focusables_) {
        if (candidate.id == current->id) {
            continue;
        }
        const float ox = candidate.rect.x + candidate.rect.w * 0.5F;
        const float oy = candidate.rect.y + candidate.rect.h * 0.5F;
        const float dx = ox - cx;
        const float dy = oy - cy;
        bool ahead = false;
        float primary = 0.0F;
        float secondary = 0.0F;
        switch (action) {
            case Action::Up: ahead = dy < -1.0F; primary = -dy; secondary = std::fabs(dx); break;
            case Action::Down: ahead = dy > 1.0F; primary = dy; secondary = std::fabs(dx); break;
            case Action::Left: ahead = dx < -1.0F; primary = -dx; secondary = std::fabs(dy); break;
            case Action::Right: ahead = dx > 1.0F; primary = dx; secondary = std::fabs(dy); break;
            default: break;
        }
        if (!ahead) {
            continue;
        }
        // Prefer the closest in the travel direction, with a penalty for drift
        // so a row is followed before a diagonal neighbour.
        const float score = primary + secondary * 2.0F;
        if (best == nullptr || score < bestScore) {
            best = &candidate;
            bestScore = score;
        }
    }
    if (best != nullptr) {
        focusedId_ = best->id;
    }
}

bool button(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
            std::string_view label, IconId icon, ButtonStyle style) {
    ui.registerFocusable(id, rect);
    auto& state = ui.widget(id);
    const bool hover = ui.hovered(rect) || ui.focused(id);
    const bool click = ui.clicked(rect) || (ui.focused(id) && ui.confirmPressed());
    state.hover.setTarget(hover ? 1.0F : 0.0F);
    state.press.setTarget(ui.pointer.down && ui.hovered(rect) ? 1.0F : 0.0F);
    const float h = state.hover.update(ui.dt);
    const float p = state.press.update(ui.dt);

    const float radius = ui.theme.radiusSmall + 2.0F * h;
    Color fill = ui.theme.surfaceRaised;
    Color text = ui.theme.text;
    Color border = ui.theme.stroke;
    switch (style) {
        case ButtonStyle::Primary:
            fill = blend(ui.theme.accentDark, ui.theme.accent, h);
            text = ui.theme.onAccent;
            border = withAlpha(ui.theme.accentLight, 0.6F);
            break;
        case ButtonStyle::Secondary:
            fill = blend(ui.theme.surfaceRaised, ui.theme.surface, 0.4F * h);
            border = withAlpha(ui.theme.accentLight, 0.35F * h + 0.1F);
            break;
        case ButtonStyle::Ghost:
            fill = withAlpha(ui.theme.surfaceRaised, 0.35F * h);
            border = withAlpha(ui.theme.stroke, 0.6F);
            break;
        case ButtonStyle::Danger:
            fill = blend(ui.theme.surfaceRaised, ui.theme.danger, 0.75F * h);
            text = h > 0.5F ? ui.theme.onAccent : ui.theme.text;
            border = withAlpha(ui.theme.danger, 0.5F);
            break;
    }
    fill = blend(fill, ui.theme.abyss, 0.12F * p);

    canvas.fillShadow(rect, radius, 8.0F + 6.0F * h, withAlpha(ui.theme.abyss, 0.35F * h));
    canvas.fillGradient(rect, fill, blend(fill, ui.theme.abyss, 0.18F), radius);
    canvas.strokeRect(rect, border, radius, 1.0F + h * 0.5F);

    const float fontSize = std::clamp(rect.h * 0.34F, 11.0F, 20.0F);
    const float iconSize = std::min(rect.h * 0.5F, 24.0F);
    const float textWidth = canvas.measure(label, fontSize, FontStyle::Bold).width;
    const float totalWidth = textWidth + (icon == IconId::None ? 0.0F : iconSize + 8.0F);
    float cursor = rect.x + centered(rect.w, totalWidth);
    if (icon != IconId::None) {
        drawIcon(canvas, icon,
                 Rect{cursor, rect.y + centered(rect.h, iconSize), iconSize, iconSize}, text,
                 2.0F);
        cursor += iconSize + 8.0F;
    }
    canvas.text(Rect{cursor, rect.y, textWidth + 4.0F, rect.h}, label, text, fontSize,
                FontStyle::Bold);
    return click;
}

bool cardRow(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
             std::string_view title, std::string_view subtitle, IconId icon,
             std::uintptr_t thumbnail, bool selected) {
    ui.registerFocusable(id, rect);
    auto& state = ui.widget(id);
    const bool hover = ui.hovered(rect) || ui.focused(id);
    const bool click = ui.clicked(rect) || (ui.focused(id) && ui.confirmPressed());
    state.hover.setTarget(hover ? 1.0F : 0.0F);
    state.selection.setTarget(selected ? 1.0F : 0.0F);
    const float h = state.hover.update(ui.dt);
    const float s = state.selection.update(ui.dt);

    const float radius = ui.theme.radiusSmall + 2.0F * h;
    const Color base = blend(ui.theme.surface, ui.theme.surfaceRaised, 0.55F * h + 0.45F * s);
    canvas.fillShadow(rect, radius, 6.0F + 8.0F * h, withAlpha(ui.theme.abyss, 0.3F * h));
    canvas.fillGradient(rect, base, blend(base, ui.theme.abyss, 0.16F), radius);
    canvas.strokeRect(rect, blend(ui.theme.stroke, ui.theme.accentLight, 0.55F * h + 0.45F * s),
                      radius, 1.0F);

    const float pad = rect.h * 0.16F;
    const float art = rect.h - pad * 2.0F;
    const Rect artRect{rect.x + pad, rect.y + pad, art, art};
    if (thumbnail != 0) {
        canvas.image(artRect, thumbnail, ui.theme.radiusSmall * 0.6F);
    } else if (icon != IconId::None) {
        canvas.fillRect(artRect, withAlpha(ui.theme.accent, 0.14F + 0.1F * h),
                        ui.theme.radiusSmall * 0.6F);
        drawIcon(canvas, icon, artRect.inset(art * 0.24F), ui.theme.accentLight, 2.0F);
    }

    const float textX = artRect.right() + pad;
    const float textWidth = rect.right() - textX - pad * 2.0F;
    const float titleSize = std::clamp(rect.h * 0.26F, 12.0F, 19.0F);
    const float subtitleSize = std::clamp(rect.h * 0.2F, 10.0F, 14.0F);
    canvas.text(Rect{textX, rect.y + rect.h * 0.16F, textWidth, rect.h * 0.44F}, title,
                ui.theme.text, titleSize, FontStyle::Bold);
    if (!subtitle.empty()) {
        canvas.text(Rect{textX, rect.y + rect.h * 0.52F, textWidth, rect.h * 0.34F}, subtitle,
                    ui.theme.textDim, subtitleSize);
    }
    const float chevronSize = rect.h * 0.28F;
    drawIcon(canvas, IconId::ChevronRight,
             Rect{rect.right() - pad - chevronSize, rect.y + centered(rect.h, chevronSize),
                  chevronSize, chevronSize},
             withAlpha(ui.theme.textDim, 0.6F + 0.4F * h), 2.0F);
    return click;
}

bool toggleRow(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
               std::string_view label, std::string_view description, bool& value) {
    ui.registerFocusable(id, rect);
    auto& state = ui.widget(id);
    const bool hover = ui.hovered(rect) || ui.focused(id);
    const bool click = ui.clicked(rect) || (ui.focused(id) && ui.confirmPressed());
    state.hover.setTarget(hover ? 1.0F : 0.0F);
    state.selection.setTarget(value ? 1.0F : 0.0F);
    const float h = state.hover.update(ui.dt);
    const float on = state.selection.update(ui.dt);
    if (click) {
        value = !value;
    }

    const float titleSize = std::clamp(rect.h * 0.3F, 11.0F, 17.0F);
    const float bodySize = std::clamp(rect.h * 0.22F, 9.0F, 13.0F);
    const float switchW = rect.h * 0.9F;
    const float switchH = rect.h * 0.46F;
    const Rect track{rect.right() - switchW - rect.h * 0.12F, rect.y + centered(rect.h, switchH),
                     switchW, switchH};
    const float textWidth = track.x - rect.x - 16.0F;
    canvas.text(Rect{rect.x, rect.y + rect.h * 0.14F, textWidth, rect.h * 0.42F}, label,
                ui.theme.text, titleSize, FontStyle::Medium);
    if (!description.empty()) {
        canvas.text(Rect{rect.x, rect.y + rect.h * 0.52F, textWidth, rect.h * 0.34F}, description,
                    withAlpha(ui.theme.textDim, 0.85F), bodySize);
    }
    canvas.fillRect(track, blend(ui.theme.surfaceSunken, ui.theme.accent, 0.85F * on),
                    switchH * 0.5F);
    canvas.strokeRect(track, withAlpha(ui.theme.stroke, 0.8F + 0.2F * h), switchH * 0.5F, 1.0F);
    const float knob = switchH - 4.0F;
    const float knobX = track.x + 2.0F + (track.w - knob - 4.0F) * on;
    canvas.fillCircle(knobX + knob * 0.5F, track.y + switchH * 0.5F, knob * 0.5F,
                      mix(ui.theme.text, ui.theme.onAccent, on));
    return click;
}

bool sliderRow(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
               std::string_view label, float& value, float minimum, float maximum, float step,
               std::string_view valueText) {
    ui.registerFocusable(id, rect);
    auto& state = ui.widget(id);
    const bool hover = ui.hovered(rect) || ui.focused(id);
    state.hover.setTarget(hover ? 1.0F : 0.0F);
    const float h = state.hover.update(ui.dt);

    const float titleSize = std::clamp(rect.h * 0.3F, 11.0F, 17.0F);
    const float trackH = 6.0F;
    const Rect track{rect.x, rect.y + rect.h * 0.66F, rect.w - rect.h * 0.9F, trackH};
    const float range = std::max(maximum - minimum, 1e-4F);
    bool changed = false;

    if (ui.pointer.down && ui.hovered(rect)) {
        const float t = std::clamp((ui.pointer.x - track.x) / std::max(track.w, 1.0F), 0.0F, 1.0F);
        float next = minimum + t * range;
        if (step > 0.0F) {
            next = minimum + std::round((next - minimum) / step) * step;
        }
        next = std::clamp(next, minimum, maximum);
        if (std::fabs(next - value) > 1e-5F) {
            value = next;
            changed = true;
        }
    }
    if (ui.focused(id)) {
        const float delta = ui.actionPressed(Action::Right) ? range * 0.05F
                            : ui.actionPressed(Action::Left) ? -range * 0.05F
                                                             : 0.0F;
        if (delta != 0.0F) {
            value = std::clamp(value + delta, minimum, maximum);
            changed = true;
        }
    }

    const float t = std::clamp((value - minimum) / range, 0.0F, 1.0F);
    canvas.text(Rect{rect.x, rect.y + rect.h * 0.1F, rect.w * 0.7F, rect.h * 0.4F}, label,
                ui.theme.text, titleSize, FontStyle::Medium);
    const float valueWidth = rect.w * 0.3F;
    canvas.text(Rect{rect.right() - valueWidth, rect.y + rect.h * 0.1F, valueWidth,
                     rect.h * 0.4F},
                valueText, withAlpha(ui.theme.textDim, 0.9F + 0.1F * h), titleSize * 0.9F,
                FontStyle::Medium, Align::Right);

    canvas.fillRect(track, ui.theme.surfaceSunken, trackH * 0.5F);
    canvas.fillRect(Rect{track.x, track.y, track.w * t, track.h}, ui.theme.accent, trackH * 0.5F);
    const float knob = 8.0F + 4.0F * h;
    canvas.fillCircle(track.x + track.w * t, track.y + track.h * 0.5F, knob,
                      mix(ui.theme.text, ui.theme.accentLight, h));
    return changed;
}

bool textField(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
               std::string& text, std::string_view placeholder) {
    ui.registerFocusable(id, rect);
    auto& state = ui.widget(id);
    const bool active = ui.focused(id);
    if (ui.clicked(rect)) {
        ui.focus(id);
    }
    state.hover.setTarget(ui.hovered(rect) ? 1.0F : 0.0F);
    const float h = state.hover.update(ui.dt);
    bool changed = false;
    if (active) {
        if (!ui.typed.empty()) {
            text += ui.typed;
            changed = true;
        }
        if (ui.backspace && !text.empty()) {
            // Drop one UTF-8 sequence, never half of one.
            std::size_t cut = text.size() - 1;
            while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U) {
                --cut;
            }
            text.erase(cut);
            changed = true;
        }
    }
    const float radius = ui.theme.radiusSmall;
    canvas.fillRect(rect, ui.theme.surfaceSunken, radius);
    canvas.strokeRect(rect, withAlpha(active ? ui.theme.accent : ui.theme.stroke, 0.9F), radius,
                      1.0F + 0.5F * h);
    const float iconSize = rect.h * 0.42F;
    drawIcon(canvas, IconId::Search,
             Rect{rect.x + rect.h * 0.3F, rect.y + centered(rect.h, iconSize), iconSize, iconSize},
             withAlpha(ui.theme.textMuted, 0.9F), 1.8F);
    const float fontSize = std::clamp(rect.h * 0.34F, 11.0F, 17.0F);
    const Rect textBox{rect.x + rect.h * 0.3F + iconSize + 10.0F, rect.y,
                       rect.w - rect.h * 0.6F - iconSize - 10.0F, rect.h};
    if (text.empty() && !active) {
        canvas.text(textBox, placeholder, withAlpha(ui.theme.textMuted, 0.8F), fontSize,
                    FontStyle::Regular);
    } else {
        canvas.text(textBox, text, ui.theme.text, fontSize, FontStyle::Regular);
        if (active) {
            const float caretX = textBox.x + canvas.measure(text, fontSize).width + 2.0F;
            canvas.fillRect(Rect{caretX, rect.y + rect.h * 0.24F, 1.5F, rect.h * 0.52F},
                            ui.theme.accentLight, 0.75F);
        }
    }
    return changed;
}

void sectionHeader(Canvas& canvas, const Rect& rect, std::string_view title, const Theme& theme) {
    const float size = std::clamp(rect.h * 0.5F, 11.0F, 16.0F);
    canvas.text(rect, title, withAlpha(theme.textMuted, 0.95F), size, FontStyle::Bold);
}

int tabs(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
         const std::vector<std::string>& labels, int current) {
    if (labels.empty()) {
        return -1;
    }
    const float width = rect.w / static_cast<float>(labels.size());
    int result = -1;
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const std::string itemId = std::string(id) + "." + std::to_string(i);
        const Rect item{rect.x + width * static_cast<float>(i), rect.y, width, rect.h};
        ui.registerFocusable(itemId, item);
        auto& state = ui.widget(itemId);
        const bool hover = ui.hovered(item) || ui.focused(itemId);
        const bool active = static_cast<int>(i) == current;
        state.hover.setTarget(hover ? 1.0F : 0.0F);
        state.selection.setTarget(active ? 1.0F : 0.0F);
        const float h = state.hover.update(ui.dt);
        const float s = state.selection.update(ui.dt);
        if (ui.clicked(item) || (ui.focused(itemId) && ui.confirmPressed())) {
            result = static_cast<int>(i);
        }
        const float fontSize = std::clamp(rect.h * 0.36F, 11.0F, 16.0F);
        canvas.text(item, labels[i], mix(ui.theme.textDim, ui.theme.text, std::max(h, s)), fontSize,
                    s > 0.5F ? FontStyle::Bold : FontStyle::Medium, Align::Center);
        if (s > 0.01F) {
            const float barW = item.w * 0.4F * s;
            canvas.fillRect(Rect{item.x + centered(item.w, barW), item.bottom() - 3.0F, barW, 3.0F},
                            ui.theme.accent, 1.5F);
        }
    }
    return result;
}

void progressBar(Canvas& canvas, const Rect& rect, float fraction, const Theme& theme,
                 const Color& fill) {
    canvas.fillRect(rect, theme.surfaceSunken, rect.h * 0.5F);
    const float clamped = std::clamp(fraction, 0.0F, 1.0F);
    if (clamped > 0.0F) {
        canvas.fillRect(Rect{rect.x, rect.y, rect.w * clamped, rect.h}, fill, rect.h * 0.5F);
    }
}

float scrollArea(UiContext& ui, std::string_view id, const Rect& viewport, float contentHeight,
                 anim::Inertia& inertia, anim::Spring1D& offset) {
    (void)id;
    const float max = maxScroll(contentHeight, viewport.h);
    if (max <= 0.0F) {
        // Content fits: nothing may move, and no rubber band is allowed to leave
        // the list parked a few pixels off zero.
        inertia.stop();
        offset.setTarget(0.0F);
        return std::clamp(offset.update(ui.dt, {260.0F, 30.0F, 1.0F}), -2.0F, 2.0F);
    }
    if (ui.hovered(viewport) && ui.pointer.scroll != 0.0F) {
        inertia.stop();
        offset.setTarget(offset.target() - ui.pointer.scroll * 60.0F);
    }
    if (ui.hovered(viewport) && ui.pointer.released && std::fabs(ui.pointer.dragY) > 0.0F) {
        // dragY carries the last frame's movement; a fast flick keeps scrolling.
        inertia.begin(-ui.pointer.dragY * 60.0F);
    }
    const float carried = inertia.update(ui.dt);
    if (carried != 0.0F) {
        offset.setTarget(offset.target() + carried);
    }
    float target = offset.target();
    if (!ui.pointer.down) {
        // Overscroll is a drag-time affordance only; released content always
        // settles inside the scrollable range.
        target = std::clamp(target, 0.0F, max);
    } else if (target < 0.0F) {
        target = rubberBand(target, viewport.h);
    } else if (target > max) {
        target = max + rubberBand(target - max, viewport.h);
    }
    offset.setTarget(target);
    const float value = offset.update(ui.dt, {260.0F, 30.0F, 1.0F});
    // Spring overshoot must never push content out of the clip in the wrong
    // direction for more than a few pixels.
    return std::clamp(value, -viewport.h * 0.08F, max + viewport.h * 0.08F);
}

}  // namespace caramel::ui
