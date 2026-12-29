#include "check.hpp"
#include "fake_wardrobe.hpp"

#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "clothes/lent_ties.hpp"
#include "clothes/street_list.hpp"

/* What only people in the street have. */

using namespace ol;
using test::FakeWardrobe;

namespace {

constexpr uint64_t lucia = 0x6b13b6b43f959856;
constexpr uint64_t jason = 0xfbf1dae41545b75d;

constexpr uint32_t shirt = 80;
constexpr uint32_t slacks = 81;
constexpr uint32_t jacket = 82;
constexpr uint32_t ownHat = 83;
constexpr uint32_t navy = 0xc2919766;
constexpr uint32_t striped = 0xa062151c;
constexpr uint32_t redScarf = 0xebdc77de;

using Ids = std::vector<uint32_t>;

Ids sorted(Ids ids) {
    std::ranges::sort(ids);
    return ids;
}

void become(uint64_t model) {
    alignas(8) static uint8_t archetype[0x80];
    std::memcpy(archetype + 0x60, &model, sizeof model);
    const uint8_t *const kind = archetype;
    std::memcpy(fake::playerObject + 0x20, &kind, sizeof kind);
    test::put(values::entityArchetype, 0x20);
    test::put(values::archetypeModel, 0x60);
}

const StreetKind &kindOf(ClothesSlot slot) {
    static const List<const StreetKind> all = streetKinds();
    return *std::ranges::find(all.begin(), all.end(), slot, &StreetKind::slot);
}

/* Somebody with a shirt, slacks and an own hat, in a game with all pieces of the list. */
struct Street {
    explicit Street(uint64_t model) : isMan(model == jason) {
        const uint32_t wearer = isMan ? FakeWardrobe::men : FakeWardrobe::women;
        wardrobe.sell(shirt, ClothesSlot::Shirts, wearer);
        wardrobe.sell(slacks, ClothesSlot::Trousers, wearer);
        wardrobe.sell(jacket, ClothesSlot::Jackets, wearer);
        wardrobe.sell(ownHat, ClothesSlot::Hats, wearer);
        for (const ClothesSlot slot : {ClothesSlot::Hats, ClothesSlot::Masks, ClothesSlot::Neckwear}) {
            for (const StreetPiece &piece : isMan ? kindOf(slot).men : kindOf(slot).women) {
                wardrobe.add(piece.id, slot);
            }
        }
        const uint64_t manager = hashOf("a_m_m_aa_corporate_formal_mixed_high_00");
        wardrobe.lend(navy, ClothesSlot::Neckwear, manager, textKeyOf("outfit_16"));
        wardrobe.lend(striped, ClothesSlot::Neckwear, manager, textKeyOf("outfit_25"));
        wardrobe.wear({shirt, slacks, ownHat});
        become(model);
    }

    ~Street() { become(0); }
    Street(const Street &) = delete;
    Street &operator=(const Street &) = delete;

    static void open() {
        test::openMenu();
        CHECK(test::choose("Clothes and looks"));
        CHECK(test::choose("From people in the street"));
    }

    [[nodiscard]] bool wears(const Ids &ids) const { return wardrobe.worn() == sorted(ids); }

    bool isMan;
    FakeWardrobe wardrobe;
};

} // namespace

TEST(streetPiecesAreEachThereOnce) {
    std::set<uint32_t> seen;
    int32_t all = 0;
    CHECK_EQUAL(streetKinds().size(), streetKindCount);
    for (const StreetKind &kind : streetKinds()) {
        CHECK(kind.women.size() + kind.men.size() > 0);
        CHECK(kind.women.size() < 320); /* with its headings on one page */
        CHECK(kind.men.size() < 320);
        for (const auto &pieces : {kind.women, kind.men}) {
            for (const StreetPiece &piece : pieces) {
                seen.insert(piece.id);
                all++;
            }
        }
    }
    CHECK_EQUAL(static_cast<int32_t>(seen.size()), all);
    CHECK_EQUAL(all, 1078);
}

/* The game calls the place of the tank "backpacks", but only divers have something there. */
TEST(theTankOfADiverIsCalledThat) {
    CHECK_EQUAL(std::string(kindOf(ClothesSlot::BackPacks).one), "Scuba oxygen tank");
    CHECK_EQUAL(std::string(kindOf(ClothesSlot::Lights).one), "Diving light");
    for (const StreetKind &kind : streetKinds()) {
        CHECK(std::string(kind.name).find("ackpack") == std::string::npos);
    }
}

TEST(aHatFromTheStreetGivesTheOwnOneBack) {
    test::start();
    Street street(jason);
    const List<const StreetPiece> hats = kindOf(ClothesSlot::Hats).men;
    /* The text of the game for clothes of the same shape, with a number. */
    street.wardrobe.sell(hats[0].like, ClothesSlot::Hats, FakeWardrobe::men);
    street.wardrobe.name(hats[0].like, "Baseball Cap", "Black");
    Street::open();
    CHECK(test::shows("Ties"));
    CHECK(!test::shows("Scarves"));
    CHECK(test::choose("Hats"));
    CHECK(test::choose("Baseball Cap 2"));
    test::frames(10);
    CHECK(street.wears({shirt, slacks, hats[1].id}));
    CHECK(test::choose("Baseball Cap 3")); /* one after the other: the own one is still kept */
    test::frames(10);
    CHECK(street.wears({shirt, slacks, hats[2].id}));
    CHECK(test::choose("Baseball Cap 3"));
    test::frames(10);
    CHECK(street.wears({shirt, slacks, ownHat}));
    CHECK_EQUAL(street.wardrobe.drafts, 0);
}

TEST(aPieceFromTheStreetComesOffWhenNothingWasThere) {
    test::start();
    Street street(lucia);
    const uint32_t mask = kindOf(ClothesSlot::Masks).women[0].id;
    street.wardrobe.wear({shirt, slacks, ownHat, mask}); /* from an earlier time */
    Street::open();
    CHECK(!test::shows("Ties"));
    CHECK(test::choose("Scarves"));
    CHECK(test::choose("Red scarf"));
    test::frames(10);
    CHECK(street.wears({shirt, slacks, ownHat, mask, redScarf}));
    test::press(buttons::circle);
    CHECK(test::choose("Put my own things back"));
    test::frames(10);
    CHECK(street.wears({shirt, slacks, ownHat}));
    CHECK_EQUAL(test::game.help, "Your own things are back.");
    test::frames(10);
    CHECK(test::choose("Put my own things back"));
    CHECK_EQUAL(test::game.help, "You wear nothing from here.");
}

TEST(theOwnHatIsKnownAfterARestart) {
    test::start();
    const uint32_t hat = kindOf(ClothesSlot::Hats).women[0].id;
    std::string saved;
    {
        Street street(lucia);
        Street::open();
        CHECK(test::choose("Hats"));
        test::press(buttons::padDown);
        CHECK(selectedItem() != nullptr);
        test::press(buttons::cross);
        test::frames(10);
        CHECK(!street.wears({shirt, slacks, ownHat}));
        test::press(test::openCombo);
        saved = test::game.saved;
    }
    test::start(saved.c_str());
    Street street(lucia);
    street.wardrobe.wear({shirt, slacks, hat});
    Street::open();
    CHECK(test::choose("Put my own things back"));
    test::frames(10);
    CHECK(street.wears({shirt, slacks, ownHat}));
}

TEST(nobodyElseGetsPiecesFromTheStreet) {
    test::start();
    Street street(12345);
    Street::open();
    CHECK(test::shows("Only for Lucia and Jason as they are"));
    CHECK(!test::shows("Hats"));
    CHECK(test::choose("Put my own things back"));
    CHECK(street.wears({shirt, slacks, ownHat}));
}

TEST(piecesThatTheGameDoesNotHaveAreLeftOut) {
    test::start();
    Street street(jason);
    Street::open();
    CHECK(test::choose("Watches")); /* none was added */
    CHECK(!test::shows("Watch 1"));
}

TEST(aTieIsBorrowedForAsLongAsItIsWorn) {
    test::start();
    Street street(jason);
    Street::open();
    CHECK(test::choose("Ties"));
    CHECK(test::choose("Navy, checked"));
    test::frames(90);
    CHECK(street.wears({shirt, slacks, ownHat, navy}));
    CHECK_EQUAL(street.wardrobe.styleOf(navy), 0xd9f54b42U);
    CHECK_EQUAL(street.wardrobe.lent(), 1);
    test::frames(200);
    CHECK_EQUAL(street.wardrobe.lent(), 1);
    CHECK(test::choose("Navy 1")); /* another lender */
    test::frames(200);
    CHECK(street.wears({shirt, slacks, ownHat, striped}));
    CHECK_EQUAL(street.wardrobe.lent(), 1);
    CHECK(test::choose("Navy 1"));
    test::frames(200);
    CHECK(street.wears({shirt, slacks, ownHat}));
    CHECK_EQUAL(street.wardrobe.lent(), 0);
}

TEST(aTieChangesWithTheJacket) {
    test::start();
    Street street(jason);
    Street::open();
    CHECK(test::choose("Ties"));
    CHECK(test::choose("Navy, checked"));
    test::frames(200);
    street.wardrobe.wear({slacks, jacket, navy});
    test::frames(200);
    CHECK(street.wears({slacks, jacket, navy}));
    CHECK_EQUAL(street.wardrobe.styleOf(navy), FakeWardrobe::usualStyle);
    street.wardrobe.wear({shirt, slacks, navy});
    test::frames(200);
    CHECK_EQUAL(street.wardrobe.styleOf(navy), 0xd9f54b42U);
}

TEST(aTieThatDoesNotLoadIsGivenBack) {
    test::start();
    Street street(jason);
    street.wardrobe.canLend = false;
    Street::open();
    CHECK(test::choose("Ties"));
    CHECK(test::choose("Navy, checked"));
    test::frames(100);
    CHECK_EQUAL(street.wardrobe.lent(), 1);
    CHECK(test::choose("Navy 1"));
    CHECK_EQUAL(test::game.help, "Still changing the last one.");
    test::frames(900);
    CHECK_EQUAL(test::game.help, "It did not load. Try again.");
    CHECK_EQUAL(street.wardrobe.lent(), 0);
    CHECK(test::choose("Purple")); /* nobody in this game has it */
    test::frames(5);
    CHECK_EQUAL(test::game.help, "The game does not have this one.");
    CHECK(street.wears({shirt, slacks, ownHat}));
}

TEST(everythingOffTakesTheTieOff) {
    test::start();
    Street street(jason);
    Street::open();
    CHECK(test::choose("Ties"));
    CHECK(test::choose("Navy, checked"));
    test::frames(200);
    for (int32_t i = 0; i < 3; i++) {
        test::press(buttons::circle);
    }
    CHECK(test::choose("Turn everything off"));
    test::frames(300);
    CHECK(street.wears({shirt, slacks, ownHat}));
    CHECK_EQUAL(street.wardrobe.lent(), 0);
}

TEST(aTieComesBackAfterALoad) {
    test::start();
    std::string saved;
    {
        Street street(jason);
        Street::open();
        CHECK(test::choose("Ties"));
        CHECK(test::choose("Navy, checked"));
        test::frames(200);
        test::press(test::openCombo);
        saved = test::game.saved;
    }
    test::start(saved.c_str());
    Street street(jason);
    test::frames(400);
    CHECK(street.wears({shirt, slacks, ownHat, navy}));
    CHECK_EQUAL(street.wardrobe.lent(), 1);
    street.wardrobe.wear({shirt, slacks}); /* the wardrobe of the game took it off: that counts */
    test::frames(300);
    CHECK(street.wears({shirt, slacks}));
    CHECK_EQUAL(street.wardrobe.lent(), 0);
}

TEST(everyTieHasItsPlace) {
    for (int32_t tie = 0; tie < ties::count; tie++) {
        CHECK_EQUAL(ties::find(ties::idOf(tie)), tie);
    }
    CHECK_EQUAL(ties::find(0), -1);
}

/* It stays in the settings, so the next version puts it on again. */
TEST(aTieIsGivenBackWhenAnotherVersionTakesOver) {
    for (const int32_t worn : {0, 90, 97, 200}) { /* also right after it was put on */
        test::start();
        Street street(jason);
        Street::open();
        CHECK(test::choose("Ties"));
        CHECK(test::choose("Navy, checked"));
        test::frames(worn);
        LeaveBox &box = test::game.host.shared->leave;
        box.isAsked = 1;
        test::frames(600);
        CHECK(box.stage == LeaveBox::Stage::Gone);
        CHECK_EQUAL(box.pointersLeft, 0U);
        CHECK(street.wears({shirt, slacks, ownHat}));
        CHECK_EQUAL(street.wardrobe.lent(), 0);
        CHECK(worn < 200 || test::game.saved.find("street_tie=0") == std::string::npos);
    }
}
