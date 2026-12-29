#include "about/about.hpp"

#include "common/second_press.hpp"
#include "ol_build.hpp"

using namespace ol;

namespace {

bool looksForUpdates;
bool isTold; /* that there is a newer version */

InstallStage toldStage; /* the last one that the help box had */

/* Whether there is a newer version, and this build knows where to get it. */
bool canInstall() {
    return version::releaseUrl[0] != '\0' && newestVersion() > versionNumber(version::menu);
}

/* What the page and the help box say about a stage. */
struct StageTexts {
    InstallStage stage;
    const char *shortOne;
    const char *longOne;
};

constexpr StageTexts stageTexts[] = {
    {InstallStage::Asked, "Starting the download...", nullptr},
    {InstallStage::Downloading, "Downloading", nullptr},
    {InstallStage::Starting, "Starting, keep playing",
     "The new version starts. Keep playing: this menu closes, and the new one tells you when it is there."},
    {InstallStage::NoAnswer, "The loader does not answer",
     "The loader of this menu does not answer. Send the new version to the console yourself."},
    {InstallStage::NotReached, "GitHub did not answer",
     "GitHub could not be reached, so nothing was changed. Check the connection and try again, or send the new version "
     "yourself."},
    {InstallStage::NotTrusted, "Stopped, not proven to be GitHub",
     "The server did not prove that it is GitHub, so nothing was used or changed. Send the new version to the console "
     "yourself."},
    {InstallStage::WrongDate, "Stopped, check the date",
     "GitHub's certificate does not fit the date of this console. Nothing was changed. Set the date, or send the new "
     "version yourself."},
    {InstallStage::CannotCheck, "Stopped, cannot check GitHub",
     "This console could not check that the server is GitHub, so nothing was changed. Send the new version to the "
     "console "
     "yourself."},
    {InstallStage::NotFound, "Not on GitHub yet",
     "GitHub does not have the file of this version. Nothing was changed. Try again later."},
    {InstallStage::TooSlow, "The download was too slow",
     "The download took too long and was stopped. Nothing was changed. Try again."},
    {InstallStage::CutOff, "The download broke off", "The download broke off. Nothing was changed. Try again."},
    {InstallStage::Damaged, "Stopped, wrong checksum",
     "The file does not have the checksum of the release, so it was not used. Nothing was changed. Try again."},
    {InstallStage::WrongFile, "Stopped, wrong file",
     "The file is not this version of the menu, so it was not used. Nothing was changed. Get it on GitHub."},
    {InstallStage::NotNewer, "Not newer than yours", "That version is not newer than this one. Nothing was changed."},
    {InstallStage::NoMemory, "Not enough memory",
     "The console has no memory left for the download. Nothing was changed. Send the new version yourself."},
    {InstallStage::NoElfLoader, "No ELF loader on port 9021",
     "No ELF loader listens on port 9021. Start yours and try again, or send the new version yourself, "
     "as you did with this one."},
    {InstallStage::NotTaken, "The ELF loader broke off",
     "The ELF loader did not take the whole file. Nothing was changed. Send the new version yourself."},
    {InstallStage::NotStarted, "It did not take over",
     "The new version did not take the place of this one. A message of the console may say why. "
     "You can send it yourself."},
};

const StageTexts *textsOf(InstallStage stage) {
    for (const StageTexts &texts : stageTexts) {
        if (texts.stage == stage) {
            return &texts;
        }
    }
    return nullptr;
}

void writeNewest(TextWriter &out) {
    constexpr int32_t own = versionNumber(version::menu);
    const InstallState state = installState();
    if (const StageTexts *const texts = textsOf(state.stage)) {
        out.append(texts->shortOne);
        if (state.stage == InstallStage::Downloading) {
            out.append(", ", state.percent, " %");
        }
        return;
    }
    const int32_t newestOne = newestVersion();
    if (newestOne <= 0) {
        out.append(newestOne == newest::notKnownYet  ? "Looking..."
                   : newestOne == newest::notReached ? "GitHub did not answer"
                   : version::updateUrl[0] == '\0'   ? "Not in this build"
                                                     : "Not looked for");
        return;
    }
    appendVersion(out, newestOne);
    out.append(newestOne == own  ? ", you have it"
               : newestOne < own ? ", yours is newer"
               : canInstall()    ? ", see above"
                                 : ", get it on GitHub");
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
    appendVersion(out, newestOne)
        .append(" is out. You have ", version::menu,
                canInstall() ? ".~n~Install it in About." : ".~n~Get it on GitHub.");
    isTold = showHelp(text);
}

/* How an installation goes on, also when the menu is closed by now. */
void tellAboutInstalling() {
    const InstallStage stage = installState().stage;
    if (stage == toldStage) {
        return;
    }
    const StageTexts *const texts = textsOf(stage);
    if (!texts || !texts->longOne || showHelp(texts->longOne)) {
        toldStage = stage;
    }
}

void installNewest() {
    static SecondPress second;
    if (isBusy(installState().stage)) {
        showHelp("The new version is on its way already.");
        return;
    }
    if (!canInstall()) { /* from quick access, where the row stays */
        showHelp("There is no newer version to install.");
        return;
    }
    char text[200];
    TextWriter out(text);
    out.append("Gets version ");
    appendVersion(out, newestVersion())
        .append(" from GitHub and puts it in the place of this one. Your settings stay. Press again to do it.");
    if (second.confirms(text) && installVersion(newestVersion())) {
        toldStage = InstallStage::None; /* it may end the same way as the last time */
        showHelp("Downloading the new version. You can go on playing.");
    }
}

char installLabel[48] = "Install the newest version";

/* The loader reads it before the menu is in the game. */
constexpr Setting settings[] = {{"update_check", looksForUpdates, true}};

/* The first row is only there when there is something to install. */
constexpr Item items[] = {
    Action("Install the newest version", installNewest)
        .named(installLabel)
        .about("This menu makes room for it, and the game goes on. You have to press it twice.")
        .id("install_newest"),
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

constexpr int32_t usualRows = count(items) - 1;

void showRows(const Page & /*page*/) {
    if (!canInstall()) {
        aboutPage.items = {items + 1, usualRows};
        return;
    }
    TextWriter out(installLabel);
    appendVersion(out.append("Install version "), newestVersion()).append(" now");
    aboutPage.items = items;
}

} // namespace

const Feature aboutFeature = {
    .settings = settings,
    .init =
        [] {
            isTold = false;
            toldStage = InstallStage::None;
        },
    .frame =
        [] {
            tellAboutNewer();
            tellAboutInstalling();
        },
};

Page aboutPage = {
    .title = "About",
    .items = {items + 1, usualRows},
    .opened = showRows,
    .hasFixedRows = true,
    .note = [](TextWriter &out) { out.append("v", version::menu); },
};
