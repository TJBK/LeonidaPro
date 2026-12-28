#include "about/about.hpp"

#include "ol_build.hpp"

using namespace ol;

namespace {

bool looksForUpdates;
bool isTold; /* that there is a newer version */

void writeNewest(TextWriter &out) {
    constexpr int32_t own = versionNumber(version::menu);
    const int32_t newestOne = newestVersion();
    if (newestOne <= 0) {
        out.append(newestOne == newest::notKnownYet  ? "Looking..."
                   : newestOne == newest::notReached ? "GitHub did not answer"
                   : version::updateUrl[0] == '\0'   ? "Not in this build"
                                                     : "Not looked for");
        return;
    }
    appendVersion(out, newestOne);
    out.append(newestOne > own ? ", get it on GitHub" : newestOne == own ? ", you have it" : ", yours is newer");
}

/* Once per load. The answer comes some seconds after the menu, and the game may not show a text right away. */
void tellAboutNewer() {
    const int32_t newestOne = newestVersion();
    if (isTold || newestOne <= versionNumber(version::menu)) {
        return;
    }
    char text[160];
    TextWriter out(text);
    out.append("~b~", version::menuName, "~s~ ");
    appendVersion(out, newestOne).append(" is out. You have ", version::menu, ".~n~Get it on GitHub.");
    isTold = showHelp(text);
}

/* The loader reads it before the menu is in the game. */
constexpr Setting settings[] = {{"update_check", looksForUpdates, true}};

constexpr Item items[] = {
    Info(version::menuName, [](TextWriter &out) { out.append(version::menu); }),
    Info("Author", [](TextWriter &out) { out.append("xEsurient"); }),
    Info("Newest version", writeNewest),
    Toggle("Look for a new version", looksForUpdates)
        .about("Asks GitHub each time the menu is loaded. Counts from the next time."),
    Info("Build ID", [](TextWriter &out) { out.append(version::build); }),
    Info("Base", [](TextWriter &out) { out.append(version::base); }),
    Info("Game", [](TextWriter &out) { out.append(gameVersion()); }),
    Info("License", [](TextWriter &out) { out.append("MIT"); }),
    Info("Made with", [](TextWriter &out) { out.append("OpenLeonidaMenu, LeonidaX"); }),
};

} // namespace

const Feature aboutFeature = {
    .settings = settings,
    .init = [] { isTold = false; },
    .frame = tellAboutNewer,
};

const Page aboutPage = {
    .title = "About",
    .items = items,
    .note = [](TextWriter &out) { out.append("v", version::menu); },
};
