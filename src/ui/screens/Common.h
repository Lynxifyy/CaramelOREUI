#pragma once

#include <string_view>

#include "ui/Canvas.h"
#include "ui/Widgets.h"

namespace caramel::ui::screens {

/// Standard screen header: title, one-line subtitle, optional right-hand pill.
struct HeaderPill {
    std::string_view text;
    Color color{};
    bool visible{false};
};

float drawHeader(Canvas& canvas, const Rect& body, std::string_view title,
                 std::string_view subtitle, const Theme& theme, const HeaderPill& pill = {});

/// Formats a world size + age for the world cards.
std::string describeWorld(std::uint64_t bytes, std::int64_t modifiedUnix, std::int64_t nowUnix);

}  // namespace caramel::ui::screens
