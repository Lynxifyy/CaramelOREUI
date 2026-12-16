#include <cmath>

#include "harness.h"
#include "ui/Layout.h"

using namespace caramel::ui;

TEST(LayoutFlexGrowsIntoFreeSpace) {
    const std::vector<FlexItem> items{{100.0F, 1.0F, 1.0F, 0.0F, 1e9F},
                                      {100.0F, 1.0F, 1.0F, 0.0F, 1e9F}};
    const auto sizes = flexSizes(400.0F, items, 0.0F);
    CHECK_EQ(sizes.size(), std::size_t{2});
    CHECK_CLOSE(sizes[0], 200.0F, 1e-3);
    CHECK_CLOSE(sizes[1], 200.0F, 1e-3);
}

TEST(LayoutFlexShrinksProportionally) {
    const std::vector<FlexItem> items{{300.0F, 0.0F, 1.0F, 0.0F, 1e9F},
                                      {100.0F, 0.0F, 1.0F, 0.0F, 1e9F}};
    const auto sizes = flexSizes(200.0F, items, 0.0F);
    CHECK_CLOSE(sizes[0] + sizes[1], 200.0F, 1e-3);
    CHECK(sizes[0] > sizes[1]);
    CHECK_CLOSE(sizes[0], 150.0F, 1e-3);
}

TEST(LayoutFlexHonoursMinimumAndGap) {
    const std::vector<FlexItem> items{{50.0F, 1.0F, 1.0F, 80.0F, 1e9F},
                                      {50.0F, 1.0F, 1.0F, 0.0F, 1e9F}};
    const auto sizes = flexSizes(300.0F, items, 10.0F);
    CHECK(sizes[0] >= 80.0F);
    CHECK_CLOSE(sizes[0] + sizes[1] + 10.0F, 300.0F, 1e-3);
}

TEST(LayoutFlexEmptyIsSafe) {
    CHECK(flexSizes(100.0F, {}, 5.0F).empty());
}

TEST(LayoutFlexRowsAndColumns) {
    const Rect container{10.0F, 20.0F, 200.0F, 100.0F};
    const std::vector<FlexItem> items{{50.0F, 1.0F, 1.0F, 0.0F, 1e9F},
                                      {50.0F, 1.0F, 1.0F, 0.0F, 1e9F}};
    const auto row = layoutFlex(container, Axis::Row, 0.0F, items);
    CHECK_EQ(row.size(), std::size_t{2});
    CHECK_CLOSE(row[0].x, 10.0F, 1e-3);
    CHECK_CLOSE(row[1].x, 110.0F, 1e-3);
    CHECK_CLOSE(row[0].h, 100.0F, 1e-3);

    const auto column = layoutFlex(container, Axis::Column, 0.0F, items);
    CHECK_CLOSE(column[0].y, 20.0F, 1e-3);
    CHECK_CLOSE(column[1].y, 70.0F, 1e-3);
    CHECK_CLOSE(column[0].w, 200.0F, 1e-3);
}

TEST(LayoutScrollClamping) {
    CHECK_CLOSE(maxScroll(500.0F, 200.0F), 300.0F, 1e-6);
    CHECK_CLOSE(maxScroll(100.0F, 200.0F), 0.0F, 1e-6);
    CHECK_CLOSE(clampScroll(-50.0F, 500.0F, 200.0F), 0.0F, 1e-6);
    CHECK_CLOSE(clampScroll(9999.0F, 500.0F, 200.0F), 300.0F, 1e-6);
    ScrollState state;
    state.contentSize = 1000.0F;
    state.viewportSize = 400.0F;
    state.offset = 300.0F;
    CHECK_CLOSE(state.progress(), 0.5F, 1e-6);
}

TEST(LayoutRubberBandIsSublinear) {
    const float value = rubberBand(200.0F, 500.0F);
    CHECK(value > 0.0F);
    CHECK(value < 200.0F);
    CHECK_CLOSE(rubberBand(0.0F, 500.0F), 0.0F, 1e-6);
}

TEST(LayoutGridFillsWidth) {
    const Rect container{0.0F, 0.0F, 1000.0F, 600.0F};
    const auto cells = grid(container, 200.0F, 120.0F, 20.0F, 4);
    CHECK_EQ(cells.size(), std::size_t{4});
    CHECK_CLOSE(cells[0].x, 0.0F, 1e-3);
    CHECK_CLOSE(cells[3].right(), 1000.0F, 1e-2);
    CHECK_CLOSE(cells[0].w, cells[1].w, 1e-3);
    CHECK_EQ(grid(container, 200.0F, 120.0F, 20.0F, 0).size(), std::size_t{0});
}

TEST(LayoutRectIntersectionAndPadding) {
    const Rect a{0.0F, 0.0F, 100.0F, 100.0F};
    const Rect b{50.0F, 50.0F, 100.0F, 100.0F};
    const auto overlap = a.intersect(b);
    CHECK_CLOSE(overlap.w, 50.0F, 1e-6);
    CHECK_CLOSE(overlap.h, 50.0F, 1e-6);
    CHECK(a.intersect(Rect{200.0F, 200.0F, 10.0F, 10.0F}).w == 0.0F);

    const auto padded = Padding::symmetric(10.0F, 5.0F).apply(a);
    CHECK_CLOSE(padded.x, 10.0F, 1e-6);
    CHECK_CLOSE(padded.y, 5.0F, 1e-6);
    CHECK_CLOSE(padded.w, 80.0F, 1e-6);
    CHECK_CLOSE(padded.h, 90.0F, 1e-6);
    CHECK(a.contains(50.0F, 50.0F));
    CHECK(!a.contains(100.0F, 50.0F));
}
