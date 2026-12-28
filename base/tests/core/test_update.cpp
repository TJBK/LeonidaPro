#include "check.hpp"
#include "game.hpp"

#include "ol/ol.hpp"

using namespace ol;

TEST(aNewerVersionIsToldOnce) {
    const auto isTold = [] { return test::game.help.find("is out.") != std::string::npos; };
    const int32_t own = versionNumber(version::menu);
    for (const int32_t none : {newest::notKnownYet, newest::notReached, newest::notAsked, own, 1}) {
        test::start();
        test::game.newestVersion = none;
        test::frames(5);
        CHECK(!isTold());
    }

    /* The answer comes later, while the game cannot show a text. */
    test::start();
    test::frames(5);
    const int32_t before = test::game.helpCalls;
    CHECK_EQUAL(before, 1); /* which buttons open the menu */
    test::game.newestVersion = 999'000'001;
    test::game.helpEnabled = 0;
    test::frames(5);
    CHECK_EQUAL(test::game.helpCalls, before);
    test::game.helpEnabled = 1;
    test::frame();
    CHECK(isTold());
    CHECK(test::game.help.find("999.0.1 is out. You have " + std::string(version::menu) + ".") != std::string::npos);
    for (int32_t i = 0; i < 100; i++) {
        test::game.clock += 1'000'000; /* so the help box would take the same text again */
        test::frame();
    }
    CHECK_EQUAL(test::game.helpCalls, before + 1);

    /* Known from the start: the buttons that open the menu are told too. */
    test::start();
    test::game.newestVersion = 999'000'001;
    test::frames(5);
    CHECK_EQUAL(test::game.helpCalls, 2);
}
