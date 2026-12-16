#include "ui/Screen.h"

#include <algorithm>
#include <utility>

#include "ui/Icons.h"

namespace caramel::ui {
namespace {

constexpr float kTransitionSeconds = 0.22F;

}  // namespace

void Router::beginTransition() {
    transition_ = 0.0F;
}

void Router::push(std::unique_ptr<Screen> screen) {
    if (!screen) {
        return;
    }
    if (!stack_.empty()) {
        pushing_ = true;
        beginTransition();
    }
    screen->enter();
    stack_.push_back(std::move(screen));
}

void Router::pop() {
    if (stack_.size() <= 1) {
        return;
    }
    pushing_ = false;
    beginTransition();
    stack_.pop_back();
}

void Router::replace(std::unique_ptr<Screen> screen) {
    if (!screen) {
        return;
    }
    if (!stack_.empty()) {
        stack_.pop_back();
    }
    screen->enter();
    stack_.push_back(std::move(screen));
    pushing_ = true;
    beginTransition();
}

void Router::reset(std::unique_ptr<Screen> screen) {
    stack_.clear();
    transition_ = 1.0F;
    if (screen) {
        screen->enter();
        stack_.push_back(std::move(screen));
    }
}

Screen* Router::current() const { return stack_.empty() ? nullptr : stack_.back().get(); }

void Router::update(UiContext& ui, float dt) {
    if (transition_ < 1.0F) {
        const float step = ui.motion.reduced() ? 1.0F : dt / kTransitionSeconds;
        transition_ = std::min(1.0F, transition_ + std::max(step, 0.0F));
    }
    if (Screen* screen = current()) {
        screen->update(ui, dt);
    }
}

void Router::draw(UiContext& ui, Canvas& canvas, const Rect& body) {
    if (stack_.empty()) {
        return;
    }
    Screen* incoming = stack_.back().get();
    canvas.pushClip(body);
    if (transition_ < 1.0F && stack_.size() >= 2) {
        Screen* outgoing = stack_[stack_.size() - 2].get();
        const float eased = anim::easeOutCubic(transition_);
        const float incomingX = pushing_ ? body.w * (1.0F - eased) : -body.w * 0.25F * (1.0F - eased);
        const float outgoingX = pushing_ ? -body.w * 0.25F * eased : body.w * eased;
        canvas.pushScale(1.0F, body.x, body.y);
        {
            const Rect offset{body.x + outgoingX, body.y, body.w, body.h};
            canvas.pushClip(offset);
            outgoing->draw(ui, canvas, offset);
            canvas.popClip();
        }
        {
            const Rect offset{body.x + incomingX, body.y, body.w, body.h};
            canvas.pushClip(offset);
            incoming->draw(ui, canvas, offset);
            canvas.popClip();
        }
        canvas.popScale();
    } else {
        incoming->draw(ui, canvas, body);
    }
    canvas.popClip();
}

}  // namespace caramel::ui
