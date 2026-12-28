#include "check.hpp"
#include "game.hpp"

#include "ol/ol.hpp"
#include "ol_build.hpp"

using namespace ol;

TEST(aboutTellsTheNewestVersion) {
    const auto shown = [](int32_t newestOne, const char *text) {
        test::start();
        test::game.newestVersion = newestOne;
        test::openMenu();
        return test::choose("About") && test::select("Newest version") && test::shows(text);
    };
    const int32_t own = versionNumber(version::menu);
    CHECK(own > 0);
    CHECK(shown(newest::notKnownYet, "Looking..."));
    CHECK(shown(newest::notReached, "GitHub did not answer"));
    CHECK(shown(newest::notAsked, version::updateUrl[0] == '\0' ? "Not in this build" : "Not looked for"));
    CHECK(shown(own, (std::string(version::menu) + ", you have it").c_str()));
    CHECK(shown(999'000'001, "999.0.1, get it on GitHub"));
    CHECK(shown(1, "0.0.1, yours is newer"));
    CHECK(test::choose("Look for a new version"));
    test::press(test::openCombo);
    CHECK(test::game.saved.find("update_check=0\n") != std::string::npos); /* as the loader reads it */
}
