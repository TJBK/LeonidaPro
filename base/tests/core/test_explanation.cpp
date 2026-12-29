#include "check.hpp"
#include "fake_gfx.hpp"
#include "game.hpp"

#include "core/panel.hpp"
#include "core/view.hpp"
#include "ol/ol.hpp"

using namespace ol;

namespace {

constexpr float highest = 100.0F; /* of a strip */
constexpr float safeTop = 108.0F;
constexpr float safeBottom = 2052.0F;

constexpr Item items[] = {
    Info("Plain", nullptr),
    Info("Magnet", nullptr).about("People come closer").with(nullptr),
    Info("Sail", nullptr).about("Cars drive over water and people walk on it"),
};
constexpr Page page = {.title = "Page", .items = items};

/* Shows the page with the cursor on a row, and renders it. */
class ShownPage {
  public:
    explicit ShownPage(const Page &shown = page) : navigation_(shown, 8, test::openCombo) {
        fakeGfx.letterWidth = 10.0;
        press(test::openCombo);
        movie_.render(FakeMovie::readyRenders + 1);
    }

    void press(uint32_t button) {
        navigation_.update(nextInput({}, button, button, {}, {}));
        render();
    }

    void render() {
        publishView(navigation_, config.theme);
        movie_.render(1);
    }

  private:
    Navigation navigation_;
    FakeMovie movie_{FakeMovie::hudPath, 10};
};

/* The text fields whose last text has these words in it. */
std::vector<const FakeObject *> fieldsWith(const std::string &words) {
    std::vector<const FakeObject *> fields;
    for (const auto &[number, object] : fakeGfx.objects) {
        if (object.html.find(words) != std::string::npos) {
            fields.push_back(&object);
        }
    }
    return fields;
}

int32_t timesSet(const std::string &text) {
    int32_t times = 0;
    for (size_t at = fakeGfx.text.find(text); at != std::string::npos; at = fakeGfx.text.find(text, at + 1)) {
        times++;
    }
    return times;
}

Box stripOf(int32_t rows, float height = highest) {
    return Panel(config.theme, rows).strip(config.theme, height, highest);
}

} // namespace

TEST(anItemKeepsItsExplanation) {
    static_assert(items[0].explanation() == nullptr);
    CHECK_EQUAL(std::string(items[1].explanation()), "People come closer");
}

TEST(onlyTheSelectedRowIsExplained) {
    test::startWithoutHud();
    ShownPage shown;
    CHECK(fieldsWith("People").empty());
    shown.press(buttons::padDown);
    CHECK_EQUAL(timesSet(">People come closer<"), 2); /* the first render also measures it */
    shown.render();
    CHECK_EQUAL(timesSet(">People come closer<"), 1);
    shown.press(buttons::padUp);
    CHECK_EQUAL(timesSet("People"), 0);
}

TEST(explanationsCanBeSwitchedOff) {
    test::startWithoutHud();
    config.theme.showsExplanations = false;
    ShownPage shown;
    shown.press(buttons::padDown);
    CHECK(fieldsWith("People").empty());
    config.theme.showsExplanations = true;
    shown.render();
    CHECK_EQUAL(fieldsWith("People").size(), 1U);
}

TEST(aLongExplanationGetsTwoLines) {
    test::startWithoutHud();
    ShownPage shown;
    fakeGfx.letterWidth = 25.0; /* 30 letters are as wide as the menu */
    shown.press(buttons::padUp);
    shown.render();
    CHECK_EQUAL(timesSet(">Cars drive over water and<"), 1);
    CHECK_EQUAL(timesSet(">people walk on it<"), 1);
    const FakeObject &first = *fieldsWith(">Cars drive").at(0);
    const FakeObject &second = *fieldsWith(">people walk").at(0);
    CHECK_EQUAL(first.numbers.at("x"), second.numbers.at("x"));
    CHECK(second.numbers.at("y") > first.numbers.at("y"));

    /* Another width divides it again. */
    config.theme.width = layout::width.max;
    fakeGfx.letterWidth = 20.0;
    shown.render();
    CHECK_EQUAL(fieldsWith(">Cars drive over water and people walk on it<").size(), 1U);
}

/* Letters of three bytes, in the font that has them. */
TEST(aLongJapaneseNameIsCutBetweenLetters) {
    static constexpr Item names[] = {
        Info("Short", nullptr),
        Info("東京都渋谷区神南一丁目東京都渋谷区神南", nullptr),
    };
    static constexpr Page japanese = {.title = "Names", .items = names};
    test::startWithoutHud();
    ShownPage shown(japanese);
    const std::string before = fieldsWith(">Short<").at(0)->html;
    fakeGfx.sizeOfLetterWidth = std::atoi(before.c_str() + before.find("size=\"") + 6);
    fakeGfx.letterWidth = 22.0;
    config.theme.width = 500; /* measures again */
    shown.render();
    CHECK_EQUAL(fieldsWith("...<").size(), 1U);
    const std::string html = fieldsWith("...<").at(0)->html;
    CHECK(html.find("$font11") != std::string::npos);
    CHECK(fieldsWith(">Short<").at(0)->html.find("$font30") != std::string::npos);
    const size_t start = html.find("東京");
    const size_t end = html.find("...<");
    CHECK(start != std::string::npos && end > start);
    CHECK_EQUAL((end - start) % 3, 0U);

    shown.press(buttons::padDown);
    shown.press(0);
    bool isAtEnd = false;
    for (int32_t i = 0; i < 400; i++) { /* it moves along, a letter at a time */
        shown.render();
        const auto moved = fieldsWith("神南<");
        isAtEnd = isAtEnd || (moved.size() == 1 && moved.at(0)->html.find("東京都渋谷区神南一") == std::string::npos);
    }
    CHECK(isAtEnd);
}

/* The rows are 700 wide, with a small mark before the name. */
TEST(aLongNameStaysInItsRow) {
    static constexpr Item names[] = {
        Info("Short", nullptr).mark(1),
        Info("A name that is a little too long", nullptr).mark(1),
        Info("Here is one that is so long that it has to move <along>", nullptr).mark(1),
        Submenu("Here is a page with so long a name that it has to move", page),
    };
    static constexpr Page longNames = {.title = "Names", .items = names};
    test::startWithoutHud();
    ShownPage shown(longNames);
    const std::string html = fieldsWith(">Short<").at(0)->html;
    const int32_t size = std::atoi(html.c_str() + html.find("size=\"") + 6);
    CHECK(fieldsWith(">Short<").at(0)->numbers.at("x") - fieldsWith(">Here is a page").at(0)->numbers.at("x") < 40.0);

    fakeGfx.sizeOfLetterWidth = size;
    fakeGfx.letterWidth = 22.0;
    config.theme.width = 680; /* measures again */
    shown.render();
    CHECK(fieldsWith(">Short<").at(0)->html.find("size=\"" + std::to_string(size) + "\"") != std::string::npos);
    const std::string smaller = fieldsWith(">A name that is a little too long<").at(0)->html;
    CHECK(std::atoi(smaller.c_str() + smaller.find("size=\"") + 6) < size);
    CHECK_EQUAL(fieldsWith("...<").size(), 2U);
    CHECK(fieldsWith("...<").at(0)->html.find(">Here is one that is so long") != std::string::npos);

    shown.press(buttons::padDown);
    shown.press(0);
    shown.press(buttons::padDown);
    shown.press(0);
    CHECK_EQUAL(fieldsWith("...<").size(), 1U);
    CHECK_EQUAL(fieldsWith(">Here is one that is so long that it has to move &lt;along&gt;<").size(), 1U);
    for (int32_t i = 0; i < 60; i++) {
        shown.render();
    }
    CHECK(fieldsWith(">Here is one").empty());
    bool isEndShown = false;
    bool isStartShown = false;
    for (int32_t i = 0; i < 400; i++) {
        shown.render();
        CHECK_EQUAL(fieldsWith("along&gt;<").size(), 1U); /* it never moves past its end */
        isStartShown = isStartShown || (isEndShown && !fieldsWith(">Here is one").empty());
        isEndShown = isEndShown || fieldsWith(">Here is one").empty();
    }
    CHECK(isStartShown);
}

TEST(aTextThatIsMuchTooLongIsMadeSmaller) {
    test::startWithoutHud();
    ShownPage shown;
    shown.press(buttons::padUp);
    const std::string normal = fieldsWith(">Cars drive").at(0)->html;
    fakeGfx.letterWidth = 60.0;
    config.theme.width -= layout::width.step;
    shown.render();
    CHECK(fieldsWith(">Cars").at(0)->html.find("size=\"32\"") == std::string::npos);
    CHECK(normal.find("size=\"32\"") != std::string::npos);
}

TEST(explanationsStandUnderTheMenu) {
    test::startWithoutHud();
    const Panel panel(config.theme, 5);
    CHECK(stripOf(5).y > panel.hints.bottom());
    CHECK_EQUAL(stripOf(5).x, panel.frame.x);
    CHECK_EQUAL(stripOf(5).width, panel.frame.width);

    config.theme.hints = static_cast<int32_t>(HintPlace::Off);
    CHECK(stripOf(5).y > panel.frame.bottom());
    CHECK(stripOf(5).y < panel.hints.bottom());
}

TEST(explanationsStandAboveALongMenu) {
    test::startWithoutHud();
    const Panel panel(config.theme, 19);
    CHECK(stripOf(19).bottom() < panel.frame.y);
    CHECK_EQUAL(stripOf(19, highest / 2.0F).bottom(), stripOf(19).bottom());

    /* A menu that is as high as the screen has no room for them. */
    config.theme.offsetY = layout::offsetY.min;
    config.theme.scale = layout::scale.max;
    CHECK_EQUAL(stripOf(Panel::fittingRows(config.theme)).height, 0.0F);
    CHECK_EQUAL(stripOf(5).height, highest);
}

/* In every layout it is on the screen, and not on the panel or the hints. */
TEST(explanationsNeverCoverTheMenu) {
    test::startWithoutHud();
    for (int32_t style = 0; style < 2; style++) {
        for (int32_t hints = 0; hints < 3; hints++) {
            for (int32_t scale = layout::scale.min; scale <= layout::scale.max; scale += 35) {
                for (int32_t offset = layout::offsetY.min; offset <= layout::offsetY.max; offset += 100) {
                    config.theme.style = style;
                    config.theme.hints = hints;
                    config.theme.scale = scale;
                    config.theme.offsetY = offset;
                    for (int32_t rows = 1; rows <= Panel::fittingRows(config.theme); rows++) {
                        const Panel panel(config.theme, rows);
                        const Box strip = stripOf(rows);
                        if (strip.height == 0.0F) {
                            continue;
                        }
                        CHECK(strip.y >= safeTop && strip.bottom() <= safeBottom);
                        CHECK(strip.bottom() < panel.frame.y || strip.y > panel.frame.bottom());
                        CHECK(hints == 0 || strip.bottom() < panel.hints.y || strip.y > panel.hints.bottom());
                    }
                }
            }
        }
    }
}

TEST(aLongChoiceIsMadeSmallerBeforeItsNameGoes) {
    static int32_t index;
    static constexpr const char *names[] = {"Short", "A list with quite a long name in it", nullptr};
    static constexpr Item choices[] = {Choice("List", index, names)};
    static constexpr Page choicePage = {.title = "Page", .items = choices};
    test::startWithoutHud();
    index = 0;
    ShownPage shown(choicePage);
    CHECK_EQUAL(fieldsWith("Short").size(), 1U);
    const std::string html = fieldsWith("Short").at(0)->html;
    fakeGfx.sizeOfLetterWidth = std::atoi(html.c_str() + html.find("size=\"") + 6);
    fakeGfx.letterWidth = 20.0;
    index = 1;
    shown.render();
    CHECK_EQUAL(fieldsWith(">A list with quite a long name in it<").size(), 1U);
    CHECK(fieldsWith(">A list with").at(0)->html.find("size=\"" + std::to_string(static_cast<int32_t>(fakeGfx.sizeOfLetterWidth)) + "\"") ==
          std::string::npos);
    fakeGfx.letterWidth = 200.0; /* no size is small enough */
    shown.render();
    CHECK(fieldsWith("A list with").empty());
}
