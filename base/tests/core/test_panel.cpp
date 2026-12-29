#include "check.hpp"
#include "game.hpp"

#include "core/panel.hpp"

using namespace ol;

namespace {

constexpr float lowest = 2052.0F; /* of the game's safe area */

Panel panelWith(int32_t rows) {
    return {config.theme, rows};
}

Card card() {
    return {config.theme, panelWith(5)};
}

} // namespace

TEST(defaultPlace) {
    test::startWithoutHud();
    const Panel panel = panelWith(17);
    CHECK_EQUAL(panel.frame.x, 2804.0F);
    CHECK_EQUAL(panel.frame.y, 367.0F);
    CHECK_EQUAL(panel.frame.width, 805.0F);
    CHECK_EQUAL(panel.frame.height, 218.0F + (18.0F * 64.0F) + 75.0F);
    CHECK_EQUAL(panel.header.height, 218.0F);
    CHECK_EQUAL(panel.firstRow.height, 64.0F);
    CHECK_EQUAL(panel.footer.height, 75.0F);
    CHECK_EQUAL(panel.footer.bottom(), panel.frame.bottom());
    CHECK_EQUAL(panel.row(17).y, panel.footer.y);
    CHECK_EQUAL(panel.content, panel.scale);
    CHECK_EQUAL(Panel::fittingRows(config.theme), 19);
}

TEST(anchors) {
    test::startWithoutHud();
    config.theme.anchor = static_cast<int32_t>(Anchor::Left);
    CHECK_EQUAL(panelWith(5).frame.x, 231.0F);
    config.theme.anchor = static_cast<int32_t>(Anchor::Centre);
    CHECK_EQUAL(panelWith(5).frame.x, 1517.0F);
}

TEST(cardStandsBesideTheMenu) {
    test::startWithoutHud();
    CHECK_EQUAL(card().frame.width, 598.0F);
    CHECK_EQUAL(card().frame.right(), 2804.0F - 48.0F);
    CHECK_EQUAL(card().frame.y, 367.0F);
    CHECK_EQUAL(card().picture.height, 299.0F);
    CHECK_EQUAL(card().caption.bottom(), card().frame.bottom());

    config.theme.anchor = static_cast<int32_t>(Anchor::Left);
    CHECK_EQUAL(card().frame.x, 231.0F + 805.0F + 48.0F);

    config.theme.offsetY = 1200;
    config.theme.scale = 150;
    CHECK(card().frame.bottom() <= lowest);
}

TEST(rowsFitTheScreen) {
    test::startWithoutHud();
    config.theme.scale = 150;
    const int32_t rows = Panel::fittingRows(config.theme);
    CHECK(rows < 19);
    const Panel panel = panelWith(rows);
    CHECK(panel.frame.bottom() <= lowest);
    CHECK(panel.frame.bottom() + panel.firstRow.height > lowest);

    config.theme.rows = 6;
    CHECK_EQUAL(Panel::fittingRows(config.theme), 6);
}

TEST(lowRowsShrinkTheText) {
    test::startWithoutHud();
    config.theme.row = 44;
    CHECK(panelWith(5).content < panelWith(5).scale);
}

TEST(offsetsStopAtTheEdge) {
    test::startWithoutHud();
    config.theme.offsetX = 1600;
    fitOffsets(config.theme);
    CHECK_EQUAL(config.theme.offsetX, 39);
    CHECK_EQUAL(panelWith(5).frame.right(), 3648.0F);
    config.theme.offsetY = -260;
    fitOffsets(config.theme);
    CHECK_EQUAL(config.theme.offsetY, -259);

    resetLayout();
    CHECK_EQUAL(config.theme.offsetX, 0);
    CHECK_EQUAL(config.theme.offsetY, 0);
}

TEST(partsThatAreSwitchedOffTakeNoRoom) {
    test::startWithoutHud();
    const Panel whole = panelWith(5);
    config.theme.showsHeader = false;
    config.theme.showsFooter = false;
    const Panel panel = panelWith(5);
    CHECK_EQUAL(panel.titleBar.y, panel.frame.y);
    CHECK_EQUAL(panel.row(4).bottom(), panel.frame.bottom());
    CHECK_EQUAL(panel.frame.height, whole.frame.height - whole.header.height - whole.footer.height);
    CHECK_EQUAL(card().caption.height, 75.0F);
}

TEST(hintsStandOutsideThePanel) {
    test::startWithoutHud();
    const Panel panel = panelWith(19);
    CHECK_EQUAL(panel.hints.width, panel.frame.width);
    CHECK(panel.hints.y > panel.frame.bottom());
    CHECK(panel.hints.bottom() < stageHeight);

    config.theme.hints = static_cast<int32_t>(HintPlace::ScreenBottom);
    CHECK_EQUAL(panelWith(1).hints.y, lowest);
}

TEST(theCategoriesStandLeftOfThePage) {
    test::startWithoutHud();
    config.theme.anchor = static_cast<int32_t>(Anchor::Left);
    const Panel classic = panelWith(5);
    CHECK_EQUAL(classic.left, classic.frame.x);
    CHECK_EQUAL(classic.right, classic.frame.right());

    config.theme.style = static_cast<int32_t>(MenuStyle::Categories);
    const Panel page = panelWith(5);
    const Panel categories = Panel::ofCategories(config.theme, page, 14);
    CHECK_EQUAL(categories.frame.x, page.left);
    CHECK_EQUAL(categories.frame.right() + 16.0F, page.frame.x);
    CHECK_EQUAL(page.frame.right(), page.right);
    CHECK_EQUAL(page.titleBar.y, page.frame.y);
    CHECK_EQUAL(page.frame.y, categories.header.bottom()); /* below the picture */
    CHECK_EQUAL(page.row(0).y, categories.row(0).y);
    CHECK_EQUAL(categories.frame.y, classic.frame.y);
    CHECK_EQUAL(categories.row(13).bottom(), categories.footer.y);
    CHECK_EQUAL(page.left, 231.0F);
    CHECK_EQUAL(card().frame.x, page.frame.right() + 48.0F);

    config.theme.anchor = static_cast<int32_t>(Anchor::Centre);
    CHECK_EQUAL(Panel::ofCategories(config.theme, panelWith(5), 14).frame.x, panelWith(5).left);
    CHECK_EQUAL(panelWith(5).frame.right(), panelWith(5).right);
    config.theme.anchor = static_cast<int32_t>(Anchor::Left);

    config.theme.scale = 150;
    config.theme.width = 1000;
    config.theme.offsetX = 1600;
    fitOffsets(config.theme);
    CHECK_EQUAL(panelWith(5).frame.right(), 3648.0F);
}

TEST(theCategoriesStandRightOfThePageInAMenuOnTheRight) {
    test::startWithoutHud();
    const Panel classic = panelWith(5);
    config.theme.style = static_cast<int32_t>(MenuStyle::Categories);
    const Panel page = panelWith(5);
    const Panel categories = Panel::ofCategories(config.theme, page, 14);
    CHECK_EQUAL(categories.frame.right(), classic.frame.right());
    CHECK_EQUAL(categories.frame.right(), page.right);
    CHECK_EQUAL(categories.header.x, categories.frame.x);
    CHECK_EQUAL(categories.row(3).x, categories.frame.x);
    CHECK_EQUAL(page.frame.x, page.left);
    CHECK_EQUAL(page.frame.right() + 16.0F, categories.frame.x);
    CHECK_EQUAL(page.frame.width, classic.frame.width);
    CHECK_EQUAL(page.hints.x, page.frame.x);
    CHECK_EQUAL(page.row(3).x, page.frame.x);
    CHECK_EQUAL(card().frame.right(), page.left - 48.0F);

    config.theme.offsetX = -1600; /* too little room left of it, so the card goes past the categories */
    const Panel moved = panelWith(5);
    CHECK_EQUAL(moved.left, page.left - 1600.0F);
    CHECK_EQUAL(card().frame.x, Panel::ofCategories(config.theme, moved, 14).frame.right() + 48.0F);

    config.theme.scale = 150;
    config.theme.width = 1000;
    config.theme.offsetX = 1600;
    fitOffsets(config.theme);
    CHECK_EQUAL(config.theme.offsetX, 39);
    CHECK_EQUAL(Panel::ofCategories(config.theme, panelWith(5), 14).frame.right(), 3648.0F);
}

TEST(aPageWithoutAPictureBesideItStartsAtTheTop) {
    test::startWithoutHud();
    config.theme.style = static_cast<int32_t>(MenuStyle::Categories);
    config.theme.showsHeader = false;
    CHECK_EQUAL(panelWith(5).frame.y, panelWith(5).top);

    config.theme.showsHeader = true;
    config.theme.offsetY = 5000; /* the offset is the one of the whole menu */
    fitOffsets(config.theme);
    const int32_t fitted = config.theme.offsetY;
    fitOffsets(config.theme);
    CHECK_EQUAL(config.theme.offsetY, fitted);
    CHECK(panelWith(1).frame.bottom() <= 2052.0F);
}

TEST(aPageIsNeverHigherThanTheCategories) {
    test::startWithoutHud();
    config.theme.style = static_cast<int32_t>(MenuStyle::Categories);
    for (const bool hasPicture : {true, false}) {
        config.theme.showsHeader = hasPicture;
        for (int32_t rows = 3; rows <= mostRows; rows++) {
            const Panel page = panelWith(Panel::rowsBeside(config.theme, rows));
            const Panel categories = Panel::ofCategories(config.theme, page, rows);
            CHECK(page.frame.bottom() <= categories.frame.bottom());
            CHECK(page.rowCount == mostRows || page.frame.bottom() + page.firstRow.height > categories.frame.bottom());
        }
    }
}

TEST(hintsAreInTheFooterBesideTheCategories) {
    test::startWithoutHud();
    config.theme.style = static_cast<int32_t>(MenuStyle::Categories);
    CHECK(panelWith(5).hintsInside);
    CHECK_EQUAL(panelWith(5).hints.y, panelWith(5).footer.y);
    CHECK_EQUAL(panelWith(5).hints.bottom(), panelWith(5).frame.bottom());

    config.theme.hints = static_cast<int32_t>(HintPlace::Off);
    CHECK(!panelWith(5).hintsInside);
    CHECK_EQUAL(panelWith(5).row(4).bottom(), panelWith(5).frame.bottom());
}
