#include "ui/screens/Common.h"

#include <algorithm>
#include <ctime>

#include "core/Strings.h"

namespace caramel::ui::screens {

float drawHeader(Canvas& canvas, const Rect& body, std::string_view title,
                 std::string_view subtitle, const Theme& theme, const HeaderPill& pill) {
    const float titleSize = std::clamp(body.w * 0.028F, 20.0F, 34.0F);
    const float subtitleSize = std::clamp(body.w * 0.013F, 11.0F, 15.0F);
    canvas.text(Rect{body.x, body.y, body.w * 0.7F, titleSize * 1.5F}, title, theme.text,
                titleSize, FontStyle::Display);
    if (!subtitle.empty()) {
        canvas.text(Rect{body.x, body.y + titleSize * 1.3F, body.w * 0.7F, subtitleSize * 1.6F},
                    subtitle, withAlpha(theme.textDim, 0.9F), subtitleSize);
    }
    if (pill.visible && !pill.text.empty()) {
        const float pillH = 30.0F;
        const float textW = canvas.measure(pill.text, 12.5F, FontStyle::Bold).width;
        const Rect box{body.right() - textW - 44.0F, body.y + 6.0F, textW + 32.0F, pillH};
        canvas.fillRect(box, withAlpha(pill.color, 0.16F), pillH * 0.5F);
        canvas.strokeRect(box, withAlpha(pill.color, 0.55F), pillH * 0.5F, 1.0F);
        canvas.fillCircle(box.x + 14.0F, box.y + pillH * 0.5F, 4.0F, pill.color);
        canvas.text(Rect{box.x + 24.0F, box.y, textW + 6.0F, pillH}, pill.text, pill.color, 12.5F,
                    FontStyle::Bold);
    }
    return titleSize * 2.4F;
}

std::string describeWorld(std::uint64_t bytes, std::int64_t modifiedUnix, std::int64_t nowUnix) {
    std::string out = strings::humanBytes(bytes);
    if (modifiedUnix > 0) {
        const std::int64_t delta = std::max<std::int64_t>(nowUnix - modifiedUnix, 0);
        out += "  ·  ";
        if (delta < 60) {
            out += "just now";
        } else if (delta < 3600) {
            out += std::to_string(delta / 60) + " min ago";
        } else if (delta < 86400) {
            out += std::to_string(delta / 3600) + " h ago";
        } else if (delta < 86400 * 30) {
            out += std::to_string(delta / 86400) + " d ago";
        } else {
            std::time_t stamp = static_cast<std::time_t>(modifiedUnix);
            std::tm local{};
            if (localtime_r(&stamp, &local) != nullptr) {
                char buffer[32]{};
                std::strftime(buffer, sizeof(buffer), "%b %d %Y", &local);
                out += buffer;
            }
        }
    }
    return out;
}

}  // namespace caramel::ui::screens
