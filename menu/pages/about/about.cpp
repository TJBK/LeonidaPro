#include "about/about.hpp"

#include "ol_build.hpp"

using namespace ol;

namespace {

const char *whyNoVersion(int32_t reason) {
    switch (reason) {
    case newest::notKnownYet:
        return "Looking...";
    case newest::notReached:
        return "GitHub did not answer";
    default:
        return version::updateUrl[0] == '\0' ? "Not in this build" : "Not looked for";
    }
}

void writeNewest(TextWriter &out) {
    constexpr int32_t own = versionNumber(version::menu);
    const int32_t newestOne = newestVersion();
    if (newestOne <= 0) {
        out.append(whyNoVersion(newestOne));
        return;
    }
    appendVersion(out, newestOne);
    if (newestOne > own) {
        out.append(", get it on GitHub");
    } else {
        out.append(newestOne == own ? ", you have it" : ", yours is newer");
    }
}

constexpr Item items[] = {
    Info(version::menuName, [](TextWriter &out) { out.append(version::menu); }),
    Info("Newest version", writeNewest),
    Toggle("Look for a new version", config.looksForUpdates)
        .about("Asks GitHub each time the menu is loaded. Counts from the next time."),
    Info("Build ID", [](TextWriter &out) { out.append(version::build); }),
    Info("Base", [](TextWriter &out) { out.append(version::base); }),
    Info("Game", [](TextWriter &out) { out.append(gameVersion()); }),
    Info("License", [](TextWriter &out) { out.append("MIT"); }),
};

} // namespace

const Page aboutPage = {
    .title = "About",
    .items = items,
    .note = [](TextWriter &out) { out.append("v", version::menu); },
};
