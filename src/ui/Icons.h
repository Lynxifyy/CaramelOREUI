#pragma once

#include "ui/Canvas.h"

namespace caramel::ui {

/// Draws one icon inside @p box using only primitives the backend already has.
/// Icons are geometry, not images: they stay crisp at any display scale and cost
/// no texture memory.
void drawIcon(Canvas& canvas, IconId id, const Rect& box, const Color& color,
              float thickness = 2.0F);

}  // namespace caramel::ui
