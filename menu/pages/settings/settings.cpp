#include "settings/settings.hpp"

using namespace ol;

namespace {

constexpr Item items[] = {
    Choice("Theme", config.theme.accent, accentNames).icon(icons::brush),
    Submenu("Layout", layoutPage).icon(icons::laptop),
    Section("While the menu is closed"),
    Submenu("Hotkeys", hotkeysPage)
        .icon(icons::joystick)
        .about("Rows that you use with R3 and R1 held and one more button. Triangle on a row gives it one."),
    Submenu("Quick wheel", quickWheelPage).icon(icons::joystick).about("Triangle on a row puts it on the wheel."),
    Section("Open menu"),
    Choice("Open menu: left button", config.openLeft, openLeftNames),
    Choice("Open menu: right button", config.openRight, openRightNames),
    Section("More"),
    Toggle("Search with R3", config.search)
        .needs(needs<typingNeeds>)
        .about("Finds rows by their name, on this page and the pages below it."),
    Toggle("Start with everything off", startsAllOff)
        .about("Switches that change the game are off after each load of the menu. Numbers and choices stay."),
};

} // namespace

bool startsAllOff;

const Page settingsPage = {.title = "Settings", .items = items};
