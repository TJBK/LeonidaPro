#include "check.hpp"
#include "fake_wardrobe.hpp"

#include "ol/ol.hpp"

#include <algorithm>

/* Fat and muscle, which the player wears like clothes. */

using namespace ol;

namespace {

constexpr ClothesSlot bellyFat{0x79e3b7fc};
constexpr ClothesSlot armFat{0x6a110f78};
constexpr uint32_t tee = 20;
constexpr uint32_t chinos = 30;

/* The belly has 10 pieces that add, 10 that take away and a normal one; the arms have two that add and a normal one. */
constexpr uint32_t firstBelly = 1000;
constexpr uint32_t normalBelly = firstBelly + 20;
constexpr uint32_t firstArm = 2000;
constexpr uint32_t normalArm = firstArm + 2;

void begin(test::FakeWardrobe &wardrobe, uint32_t belly) {
    wardrobe.sell(tee, ClothesSlot::TShirts, test::FakeWardrobe::men);
    wardrobe.sell(chinos, ClothesSlot::Trousers, test::FakeWardrobe::men);
    for (uint32_t i = firstBelly; i <= normalBelly; i++) {
        wardrobe.add(i, bellyFat);
    }
    for (uint32_t i = firstArm; i <= normalArm; i++) {
        wardrobe.add(i, armFat);
    }
    wardrobe.wear({tee, chinos, belly, firstArm + 1});
    test::openMenu();
    CHECK(test::choose("Clothes and looks"));
    CHECK(test::choose("Body shape"));
}

bool wears(const test::FakeWardrobe &wardrobe, std::vector<uint32_t> ids) {
    std::ranges::sort(ids);
    return wardrobe.worn() == ids;
}

} // namespace

TEST(changesOnePartOfTheBody) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe, firstBelly + 2); /* 3 more than normal */
    CHECK_EQUAL(wardrobe.drafts, 0);
    CHECK(test::select("Belly fat"));
    test::press(buttons::padRight);
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 2, firstArm + 1})); /* not before Cross */
    test::press(buttons::cross);
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 3, firstArm + 1}));
    for (int32_t i = 0; i < 5; i++) {
        test::press(buttons::padLeft);
    }
    test::press(buttons::cross); /* 1 less than normal */
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, firstBelly + 10, firstArm + 1}));
    CHECK_EQUAL(wardrobe.drafts, 0);
}

TEST(makesTheBodyNormalAgain) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe, firstBelly + 19);
    CHECK(test::choose("Normal body"));
    test::frames(10);
    CHECK(wears(wardrobe, {tee, chinos, normalBelly, normalArm}));
}

TEST(aBodyWithoutPiecesIsLeftAlone) {
    test::start();
    test::FakeWardrobe wardrobe;
    begin(wardrobe, normalBelly);
    CHECK(test::select("Neck muscle")); /* the game has none here */
    test::press(buttons::padRight);
    test::press(buttons::cross);
    test::frames(10);
    CHECK_EQUAL(test::game.help, "The game refused it.");
    CHECK(wears(wardrobe, {tee, chinos, normalBelly, firstArm + 1}));
    CHECK_EQUAL(wardrobe.drafts, 0);
}
