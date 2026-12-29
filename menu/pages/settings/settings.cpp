#include "settings/settings.hpp"

using namespace ol;

namespace {

constexpr Item items[] = {
    Choice("Theme", config.theme.accent, accentNames).icon(icons::brush),
    Submenu("Layout", layoutPage).icon(icons::laptop),
    Toggle("Search with R3", config.search)
        .needs(needs<typingNeeds>)
        .about("Finds rows by their name, on this page and the pages below it."),
    Toggle("Start with everything off", startsAllOff)
        .about("Switches that change the game are off after each load of the menu. Numbers and choices stay."),
    Section("Open menu"),
    Choice("Open menu: left button", config.openLeft, openLeftNames),
    Choice("Open menu: right button", config.openRight, openRightNames),
    Section("While the menu is closed"),
    Submenu("Hotkeys", hotkeysPage)
        .icon(icons::joystick)
        .about("Rows that you use with R3 and R1 held and one more button. Triangle on a row gives it one."),
};

} // namespace

bool startsAllOff;

const Page settingsPage = {.title = "Settings", .items = items};
