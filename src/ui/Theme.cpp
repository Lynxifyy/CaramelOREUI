#include "ui/Theme.h"

#include <algorithm>
#include <cmath>

namespace caramel::ui {
namespace {

float srgbToLinear(float channel) {
    return channel <= 0.04045F ? channel / 12.92F
                               : std::pow((channel + 0.055F) / 1.055F, 2.4F);
}

}  // namespace

Color fromHex(std::uint32_t rgba) {
    return Color{static_cast<float>((rgba >> 24) & 0xFFU) / 255.0F,
                 static_cast<float>((rgba >> 16) & 0xFFU) / 255.0F,
                 static_cast<float>((rgba >> 8) & 0xFFU) / 255.0F,
                 static_cast<float>(rgba & 0xFFU) / 255.0F};
}

std::uint32_t toHex(const Color& color) {
    const auto channel = [](float value) {
        const float clamped = std::clamp(value, 0.0F, 1.0F);
        return static_cast<std::uint32_t>(std::lround(clamped * 255.0F));
    };
    return (channel(color.r) << 24) | (channel(color.g) << 16) | (channel(color.b) << 8) |
           channel(color.a);
}

Color withAlpha(const Color& color, float alpha) {
    Color out = color;
    out.a = std::clamp(alpha, 0.0F, 1.0F);
    return out;
}

Color mix(const Color& a, const Color& b, float t) {
    const float x = std::clamp(t, 0.0F, 1.0F);
    return Color{a.r + (b.r - a.r) * x, a.g + (b.g - a.g) * x, a.b + (b.b - a.b) * x,
                 a.a + (b.a - a.a) * x};
}

Color darken(const Color& color, float amount) {
    return mix(color, Color{0.0F, 0.0F, 0.0F, color.a}, amount);
}

Color lighten(const Color& color, float amount) {
    return mix(color, Color{1.0F, 1.0F, 1.0F, color.a}, amount);
}

float luminance(const Color& color) {
    return 0.2126F * srgbToLinear(std::clamp(color.r, 0.0F, 1.0F)) +
           0.7152F * srgbToLinear(std::clamp(color.g, 0.0F, 1.0F)) +
           0.0722F * srgbToLinear(std::clamp(color.b, 0.0F, 1.0F));
}

float contrastRatio(const Color& a, const Color& b) {
    const float la = luminance(a);
    const float lb = luminance(b);
    const float lighter = std::max(la, lb);
    const float darker = std::min(la, lb);
    return (lighter + 0.05F) / (darker + 0.05F);
}

namespace {

/// Picks the foreground that actually reads best on a filled surface. Choosing
/// by luminance alone fails WCAG on saturated mid-tones (blue at 3.6:1), so the
/// decision is made on the measured contrast instead.
Color bestForeground(const Color& background) {
    const Color light = fromHex(0xFFFFFFFF);
    const Color dark = fromHex(0x060B1AFF);
    return contrastRatio(light, background) >= contrastRatio(dark, background) ? light : dark;
}

}  // namespace

const std::vector<Accent>& accents() {
    static const std::vector<Accent> table{
        {"blue", "Blue", rgb(74, 120, 255), rgb(98, 140, 255), rgb(52, 88, 230)},
        {"caramel", "Caramel", rgb(245, 167, 66), rgb(255, 190, 110), rgb(200, 130, 40)},
        {"green", "Green", rgb(47, 211, 107), rgb(62, 226, 122), rgb(24, 160, 80)},
        {"red", "Red", rgb(255, 84, 104), rgb(255, 120, 136), rgb(214, 52, 74)},
        {"violet", "Violet", rgb(150, 110, 255), rgb(174, 140, 255), rgb(116, 80, 220)},
    };
    return table;
}

const Accent* findAccent(std::string_view id) {
    for (const auto& accent : accents()) {
        if (accent.id == id) {
            return &accent;
        }
    }
    return nullptr;
}

Theme makeTheme(std::string_view accentId, bool glass) {
    const Accent* accent = findAccent(accentId);
    if (accent == nullptr) {
        accent = &accents().front();
    }
    Theme theme;
    theme.abyss = fromHex(0x060B1AFF);
    theme.navy = fromHex(0x0A1330FF);
    theme.surface = glass ? fromHex(0x111C3CEB) : fromHex(0x121D3CFF);
    theme.surfaceRaised = glass ? fromHex(0x1A2850F2) : fromHex(0x1B2A52FF);
    theme.surfaceSunken = fromHex(0x0B1430FF);
    theme.stroke = fromHex(0xFFFFFF1F);
    theme.strokeStrong = fromHex(0xFFFFFF38);
    theme.text = fromHex(0xEAF0FFFF);
    theme.textDim = fromHex(0x9AA8D0FF);
    theme.textMuted = fromHex(0x66749EFF);
    theme.accent = accent->base;
    theme.accentLight = accent->light;
    theme.accentDark = accent->dark;
    theme.onAccent = bestForeground(accent->base);
    theme.success = fromHex(0x2FD36BFF);
    theme.warning = fromHex(0xFF9F2EFF);
    theme.danger = fromHex(0xFF5468FF);
    theme.glass = glass;
    return theme;
}

}  // namespace caramel::ui
