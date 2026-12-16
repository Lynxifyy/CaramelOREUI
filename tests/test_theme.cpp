#include <string>

#include "harness.h"
#include "ui/Theme.h"

using namespace caramel::ui;

TEST(ThemeHexRoundTrip) {
    const auto color = fromHex(0x4A78FFFF);
    CHECK_CLOSE(color.r, 74.0F / 255.0F, 1e-6);
    CHECK_CLOSE(color.g, 120.0F / 255.0F, 1e-6);
    CHECK_CLOSE(color.b, 1.0F, 1e-6);
    CHECK_CLOSE(color.a, 1.0F, 1e-6);
    CHECK_EQ(toHex(color), std::uint32_t{0x4A78FFFF});
}

TEST(ThemeContrastMatchesWcagExtremes) {
    const auto white = rgb(255, 255, 255);
    const auto black = rgb(0, 0, 0);
    CHECK_CLOSE(contrastRatio(white, black), 21.0F, 0.05);
    CHECK_CLOSE(contrastRatio(white, white), 1.0F, 1e-6);
    CHECK_CLOSE(luminance(black), 0.0F, 1e-6);
}

TEST(ThemeMixAndAlpha) {
    const auto a = rgb(0, 0, 0);
    const auto b = rgb(255, 255, 255);
    CHECK_CLOSE(mix(a, b, 0.5F).r, 0.5F, 1e-6);
    CHECK_CLOSE(withAlpha(a, 0.25F).a, 0.25F, 1e-6);
    CHECK_CLOSE(withAlpha(a, 5.0F).a, 1.0F, 1e-6);
    CHECK(lighten(a, 0.5F).r > a.r);
    CHECK(darken(b, 0.5F).r < b.r);
}

TEST(ThemeAccentTableIsComplete) {
    CHECK_EQ(accents().size(), std::size_t{5});
    for (const auto& accent : accents()) {
        CHECK(!accent.id.empty());
        CHECK(!accent.label.empty());
        CHECK(findAccent(accent.id) == &accent);
    }
    CHECK(findAccent("nope") == nullptr);
}

TEST(ThemeEveryAccentKeepsTextReadable) {
    for (const auto& accent : accents()) {
        const auto theme = makeTheme(accent.id, true);
        CHECK(contrastRatio(theme.onAccent, theme.accent) >= 4.5F);
        CHECK(contrastRatio(theme.text, theme.surface) >= 4.5F);
        CHECK(contrastRatio(theme.textDim, theme.surface) >= 3.0F);
    }
}

TEST(ThemeUnknownAccentFallsBackToBlue) {
    const auto fallback = makeTheme("does-not-exist", true);
    const auto blue = makeTheme("blue", true);
    CHECK_EQ(toHex(fallback.accent), toHex(blue.accent));
}

TEST(ThemeGlassChangesSurfaceAlpha) {
    const auto glass = makeTheme("blue", true);
    const auto solid = makeTheme("blue", false);
    CHECK(glass.glass);
    CHECK(!solid.glass);
    CHECK(glass.surface.a < 1.0F);
    CHECK_CLOSE(solid.surface.a, 1.0F, 1e-6);
}
