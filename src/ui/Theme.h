#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace caramel::ui {

struct Color {
    float r{0.0F};
    float g{0.0F};
    float b{0.0F};
    float a{1.0F};
};

constexpr Color rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255) {
    return Color{static_cast<float>(r) / 255.0F, static_cast<float>(g) / 255.0F,
                 static_cast<float>(b) / 255.0F, static_cast<float>(a) / 255.0F};
}

/// 0xRRGGBBAA, matching the token table in the UI pack.
Color fromHex(std::uint32_t rgba);
std::uint32_t toHex(const Color& color);

Color withAlpha(const Color& color, float alpha);
Color mix(const Color& a, const Color& b, float t);
Color darken(const Color& color, float amount);
Color lighten(const Color& color, float amount);

/// Relative luminance (WCAG 2.1) and contrast ratio. The Settings screen shows
/// the ratio for the chosen accent so a theme cannot silently become unreadable.
float luminance(const Color& color);
float contrastRatio(const Color& a, const Color& b);

struct Accent {
    std::string_view id;
    std::string_view label;
    Color base;
    Color light;
    Color dark;
};

const std::vector<Accent>& accents();
const Accent* findAccent(std::string_view id);

/// The full token set. Values come from the Caramel UI pack so the in-game UI
/// and the launcher read as one product.
struct Theme {
    Color abyss;
    Color navy;
    Color surface;
    Color surfaceRaised;
    Color surfaceSunken;
    Color stroke;
    Color strokeStrong;
    Color text;
    Color textDim;
    Color textMuted;
    Color accent;
    Color accentLight;
    Color accentDark;
    Color onAccent;
    Color success;
    Color warning;
    Color danger;
    float radius{18.0F};
    float radiusSmall{12.0F};
    float spacing{12.0F};
    float spacingTight{8.0F};
    float spacingLoose{20.0F};
    bool glass{true};
};

Theme makeTheme(std::string_view accentId, bool glass);

}  // namespace caramel::ui
