#include "ui/Canvas.h"

namespace caramel::ui {

void drawPanel(Canvas& canvas, const Rect& rect, const Theme& theme, bool elevated,
               bool withBlur) {
    if (withBlur) {
        canvas.fillShadow(rect, theme.radius, 18.0F, withAlpha(theme.abyss, 0.55F));
    }
    const Color top = elevated ? theme.surfaceRaised : theme.surface;
    canvas.fillGradient(rect, withAlpha(top, top.a), withAlpha(theme.surfaceSunken, top.a),
                        theme.radius);
    canvas.strokeRect(rect, theme.stroke, theme.radius, 1.0F);
}

}  // namespace caramel::ui
