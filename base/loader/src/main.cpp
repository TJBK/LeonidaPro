#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>

#include <dlfcn.h>
#include <unistd.h>

#ifdef OL_CHECK_ONLY
#include "ol_loader/diagnose.hpp"
#endif
#ifdef OL_CODE_TEST
#include "ol_loader/code_test.hpp"
#endif
#ifdef OL_HOOK_TEST
#include "ol_loader/hook_test.hpp"
#endif
#ifdef OL_SLOT_TEST
#include "ol_loader/slot_test.hpp"
#endif
#ifdef OL_WRITE_TEST
#include "ol_loader/write_test.hpp"
#endif
#include "ol_loader/files.hpp"
#include "ol_loader/handover.hpp"
#include "ol_loader/inject.hpp"
#include "ol_loader/install.hpp"
#include "ol_loader/loader_lock.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/menu_record.hpp"
#include "ol_loader/verify.hpp"
#include "ol_loader/wait.hpp"
#include "ol_loader/direct_memory.hpp"
#include "ol_loader/update.hpp"
#include "ol/update.hpp"
#include "ol_build.hpp"
#include "ol_version.hpp"

extern "C" {
int32_t sceKernelGetCpuTemperature(int32_t *degrees);
int32_t sceKernelGetSocSensorTemperature(int32_t sensor, int32_t *degrees);
}

using namespace ol;
using namespace ol::loader;

namespace {

/* In percent. Only one of the system's libraries has the function, and it may not be there. */
std::optional<int32_t> readFanSpeed() {
    using GetDuty = int32_t(uint16_t *duty, void *details);
    constexpr int32_t fullDuty = 1024;
    static auto *const getDuty = [] {
        void *const library = dlopen("libkernel_sys.sprx", RTLD_LAZY);
        return reinterpret_cast<GetDuty *>(library ? dlsym(library, "sceKernelGetCurrentFanDuty") : nullptr);
    }();
    uint16_t duty = 0;
    std::array<uint64_t, 16> details = {}; /* not known what it writes there */
    if (!getDuty || getDuty(&duty, details.data()) != 0 || duty > fullDuty) {
        return std::nullopt;
    }
    return (duty * 100 + (fullDuty / 2)) / fullDuty;
}

/* For some time after a teleport starts, logs once per second how far the game and the menu are. */
class TeleportWatcher {
  public:
    TeleportWatcher(const Game &game, uint64_t shared) : game_(game), shared_(shared) {}

    void start() { polls_ = longest; }

    /* Every 50 ms. */
    void poll() {
        if (polls_ == 0) {
            return;
        }
        const auto frame = game_.process.read<uint32_t>(game_.address(addresses::frameIndex));
        changes_ += frame && *frame != last_ ? 1 : 0;
        last_ = frame.value_or(last_);
        if (--polls_ % pollsPerSecond != 0) {
            return;
        }
        if (!frame) {
            log("watch: the game cannot be read");
            return;
        }
        log("watch: frame changes ", changes_, ", controller ", number(offsetof(SharedBlock, controllerCalls)), ", ticks ",
            number(offsetof(SharedBlock, ticksStarted)), "/", number(offsetof(SharedBlock, ticksDone)), ", loading ",
            variable(addresses::loading), ", focus ", variable(addresses::focus), ", warp ", variable(addresses::warp) & 0xffU);
        changes_ = 0;
    }

  private:
    static constexpr uint32_t pollsPerSecond = 20;
    static constexpr uint32_t longest = 40 * pollsPerSecond;

    [[nodiscard]] uint32_t number(size_t place) const { return game_.process.read<uint32_t>(shared_ + place).value_or(0); }
    [[nodiscard]] uint32_t variable(AddressId id) const {
        return game_.process.read<uint32_t>(game_.address(id)).value_or(0);
    }

    const Game &game_;
    uint64_t shared_;
    uint32_t polls_ = 0;
    uint32_t last_ = 0;
    uint32_t changes_ = 0;
};

/* Logs when the game draws no new frames, to tell a freeze from a long loading time. Leaving the game also counts. */
class StallWatcher {
  public:
    explicit StallWatcher(const Game &game)
        : process_(game.process), frameIndex_(game.address(addresses::frameIndex)) {}

    /* Every 50 ms. */
    void poll() {
        constexpr uint32_t pollsPerSecond = 20;
        constexpr uint32_t longest = 3 * pollsPerSecond;
        const auto frame = process_.read<uint32_t>(frameIndex_);
        if (!frame) {
            return;
        }
        if (*frame == last_) {
            if (++still_ == longest) {
                log("game: no new frame for 3 seconds");
            }
            return;
        }
        if (still_ >= longest) {
            log("game: goes on after about ", still_ / pollsPerSecond, " seconds");
        }
        last_ = *frame;
        still_ = 0;
    }

  private:
    Process process_;
    uint64_t frameIndex_;
    uint32_t last_ = 0;
    uint32_t still_ = 0;
};

/* Does the file work for the core, which leaves its log and settings in the shared block. */
class CoreMailbox {
  public:
    CoreMailbox(const Process &process, uint64_t shared) : process_(process), shared_(shared) {}

    /* Returns whether a teleport has started. */
    bool poll() {
        const bool hasStarted = copyLog();
        copySettings();
        if (canTell_ && polls_++ % pollsBetweenReadings == 0) {
            tellReadings();
        }
        return hasStarted;
    }

    /* A version, or one of `newest`. */
    [[nodiscard]] bool tellNewestVersion(int32_t version) const {
        return tell(offsetof(SharedBlock, newestVersion), version);
    }

    [[nodiscard]] bool tellInstall(const InstallBox::Answer &answer) const {
        return tell(offsetof(SharedBlock, install) + offsetof(InstallBox, answer), answer);
    }

    [[nodiscard]] std::optional<InstallBox> readInstall() const {
        return process_.read<InstallBox>(shared_ + offsetof(SharedBlock, install));
    }

  private:
    static constexpr uint32_t pollsBetweenReadings = 40;

    /* Newer systems refuse the usual way of writing to a running game, so there is a second one. */
    template <typename T> [[nodiscard]] bool tell(size_t place, const T &value) const {
#ifdef OL_CHECK_ONLY
        return process_.write(shared_ + place, bytesOf(value));
#else
        return process_.write(shared_ + place, bytesOf(value)) || writeDirectly(process_, shared_ + place, bytesOf(value));
#endif
    }

    /* Not again after a write that was refused more than once: the game may change the page between two looks. */
    void tellReadings() {
        constexpr int32_t firstSensor = 0;
        constexpr int32_t mostRefused = 5;
        int32_t cpu = 0;
        int32_t chip = 0;
        const bool hasCpu = sceKernelGetCpuTemperature(&cpu) == 0;
        const bool hasChip = sceKernelGetSocSensorTemperature(firstSensor, &chip) == 0;
        const std::optional<int32_t> fan = readFanSpeed();
        const bool isTold = (!hasCpu || tell(offsetof(SharedBlock, cpuTemperature), cpu)) &&
                            (!hasChip || tell(offsetof(SharedBlock, chipTemperature), chip)) &&
                            (!fan || tell(offsetof(SharedBlock, fanSpeed), *fan));
        if (isTold && !hasTold_) {
            log("readings: CPU ", hasCpu ? cpu : 0, ", chip ", hasChip ? chip : 0, ", fan ", fan.value_or(0),
                " percent; 0 is not known");
            hasTold_ = true;
        }
        refused_ = isTold ? 0 : refused_ + 1;
        if (refused_ >= mostRefused) {
            log("readings: the system does not let the loader write, so the menu gets no temperatures");
            canTell_ = false;
        }
    }

    [[nodiscard]] std::optional<uint32_t> readNumber(size_t place) const {
        return process_.read<uint32_t>(shared_ + place);
    }

    bool copyLog() {
        bool hasStarted = false;
        using Line = std::array<char, SharedBlock::logLineSize>;
        constexpr uint32_t lineCount = SharedBlock::logLineCount;
        const uint32_t tail = readNumber(offsetof(SharedBlock, logTail)).value_or(0);
        if (tail <= logSeen_) {
            return false;
        }
        for (uint32_t i = std::max(logSeen_, tail > lineCount ? tail - lineCount : 0); i < tail; i++) {
            const uint64_t place = offsetof(SharedBlock, logLines) + ((i % lineCount) * sizeof(Line));
            auto line = process_.read<Line>(shared_ + place);
            if (!line) {
                break;
            }
            line->back() = '\0';
            log("core: ", line->data());
            hasStarted = hasStarted || std::string_view(line->data()).starts_with("[ol] teleport: to ");
        }
        logSeen_ = tail;
        return hasStarted;
    }

    void copySettings() {
        const uint32_t sequence = readNumber(offsetof(SharedBlock, settingsSequence)).value_or(settingsSeen_);
        const uint32_t length = readNumber(offsetof(SharedBlock, settingsLength)).value_or(0);
        if (sequence == settingsSeen_ || length > SharedBlock::settingsCapacity) {
            return;
        }
        std::string text(length, '\0');
        const std::span bytes(reinterpret_cast<uint8_t *>(text.data()), text.size());
        if (!process_.readBytes(shared_ + offsetof(SharedBlock, settings), bytes)) {
            return;
        }
        const SettingsCopy copy = {
            .sequence = sequence,
            .text = text,
            .sequenceAfter = readNumber(offsetof(SharedBlock, settingsSequence)).value_or(0),
            .magic = readNumber(offsetof(SharedBlock, magic)).value_or(0),
        };
        if (!copy.isWhole()) {
            return;
        }
        if (replaceFile(files::settings, text)) {
            log("settings saved (", length, " bytes)");
        } else {
            log("settings: could not write ", files::settings);
        }
        settingsSeen_ = sequence;
    }

    Process process_;
    uint64_t shared_;
    uint32_t logSeen_ = 0;
    uint32_t settingsSeen_ = 0;
    uint32_t polls_ = 0;
    bool canTell_ = true;
    bool hasTold_ = false;
    int32_t refused_ = 0;
};

#ifdef OL_CHECK_ONLY

/* From now until the process ends. */
bool isOnlyLoader() {
    constexpr std::chrono::seconds patience{1};
    gainDebuggerRights(); /* to look at the other loaders */
    static LoaderLock lock(files::folder, files::lock);
    return lock.begin() != LoaderLock::Turn::Busy && lock.waitUntilAlone(patience);
}

#endif

} // namespace

#ifdef OL_HOOK_TEST

namespace {

const char *textOf(HookResult result) {
    switch (result) {
    case HookResult::Works:
        return "Hook test PASSED. Everything is put back.";
    case HookResult::Failed:
        return "Hook test FAILED. Everything is put back.";
    case HookResult::NotTried:
        return "Hook test NOT RUN. Be in story mode, cheats off. Game unchanged.";
    case HookResult::NotCalled:
        return "Hook test FAILED: the game did not use the hook. Put back.";
    case HookResult::NoAnswer:
        return "Hook test FAILED: no answer from the game. Put back.";
    case HookResult::Stuck:
        return "Hook test FAILED: it got stuck. Restart the game.";
    case HookResult::LeftOver:
        return "Hook test: some memory is left over. Restart the game later.";
    case HookResult::NotUnhooked:
        return "Hook test: the hook is still in place. Restart the game.";
    case HookResult::NotReleased:
        return "Hook test: the game is still paused. Close it.";
    case HookResult::NotRestored:
        break;
    }
    return "Hook test: could not put the game back. It will close.";
}

} // namespace

int main() {
    log("hook test 4: ", version::menuName, " ", version::menu, ", a routine in the controller slot for 10 seconds");
    if (!isOnlyLoader()) {
        log("hook test: the menu or a check is already running; exiting");
        notify("Already running.");
        return 0;
    }
    if (!gainDebuggerRights()) {
        log("hook test: FAILED, no debugger rights; nothing was done");
        notify("Hook test failed: no debugger rights.");
        return 1;
    }
    const Game game = checkGame().game;
    if (!game.build || game.base == 0 || !checkRoutines(game)) {
        log("hook test: NOT RUN, no known game version is running; nothing was done");
        notify("Hook test not run: start the game first.");
        return 1;
    }
    log("hook test: ", game.title, " ", game.build->version, ", pid ", game.process.id(), ", base ", Hex{game.base});
    notify("Hook test 1/3: pausing the game for a moment.");
    const HookResult result = testHook(game);
    constexpr useconds_t after = 10'000'000;
    usleep(after); /* whether the game goes on */
    log("hook test: 10 seconds later the game is ", game.process.isGone() ? "GONE" : "still running");
    log("hook test: DONE. ", textOf(result));
    notify(textOf(result));
    return result == HookResult::Works ? 0 : 1;
}

#elif defined(OL_SLOT_TEST)

int main() {
    log("slot test 3b: ", version::menuName, " ", version::menu, ", the render slot in read-only data of the game");
    if (!isOnlyLoader()) {
        log("slot test: the menu or a check is already running; exiting");
        notify("Already running.");
        return 0;
    }
    if (!gainDebuggerRights()) {
        log("slot test: FAILED, no debugger rights; nothing was done");
        notify("Slot test failed: no debugger rights.");
        return 1;
    }
    const Game game = checkGame().game;
    if (!game.build || game.base == 0 || !checkRoutines(game)) {
        log("slot test: NOT RUN, no known game version is running; nothing was done");
        notify("Slot test not run: start the game first.");
        return 1;
    }
    log("slot test: ", game.title, " ", game.build->version, ", pid ", game.process.id(), ", base ", Hex{game.base});
    notify("Slot test 1/2: pausing the game for a moment.");
    const SlotResult result = testSlot(game);
    const char *text = "Slot test: could not clean up. Restart the game.";
    switch (result) {
    case SlotResult::Works:
        text = "Slot test PASSED. Everything is put back.";
        break;
    case SlotResult::Unproven:
        text = "Slot test: write accepted, but not proven. Game unchanged.";
        break;
    case SlotResult::Refused:
        text = "Slot test FAILED: write refused. Game unchanged.";
        break;
    case SlotResult::NoEffect:
        text = "Slot test FAILED: writes have no effect. Game unchanged.";
        break;
    case SlotResult::NotTried:
        text = "Slot test NOT RUN. Game unchanged.";
        break;
    case SlotResult::NotAttached:
        text = "Slot test FAILED: could not attach. Game unchanged.";
        break;
    case SlotResult::NotReleased:
        text = "Slot test: the game is still paused. Close it.";
        break;
    case SlotResult::NotRestored:
        break;
    }
    if (result != SlotResult::NotReleased) {
        notify("Slot test 2/2: game goes on. Watching it for 10 seconds.");
    }
    constexpr useconds_t after = 10'000'000;
    usleep(after); /* whether the game goes on */
    log("slot test: 10 seconds later the game is ", game.process.isGone() ? "GONE" : "still running");
    log("slot test: DONE. ", text);
    notify(text);
    return result == SlotResult::Works ? 0 : 1;
}

#elif defined(OL_CODE_TEST)

int main() {
    log("code test 2: ", version::menuName, " ", version::menu, ", two instructions in new memory of the game");
    if (!isOnlyLoader()) {
        log("code test: the menu or a check is already running; exiting");
        notify("Already running.");
        return 0;
    }
    if (!gainDebuggerRights()) {
        log("code test: FAILED, no debugger rights; nothing was done");
        notify("Code test failed: no debugger rights.");
        return 1;
    }
    const Game game = checkGame().game;
    if (!game.build || game.base == 0 || !checkRoutines(game)) {
        log("code test: NOT RUN, no known game version is running; nothing was done");
        notify("Code test not run: start the game first.");
        return 1;
    }
    log("code test: ", game.title, " ", game.build->version, ", pid ", game.process.id(), ", base ", Hex{game.base});
    notify("Code test starts.");
    const CodeResult result = testCode(game);
    const char *text = "Code test: could not put the game back. It will close.";
    switch (result) {
    case CodeResult::Works:
        text = "Code test PASSED. Everything is put back.";
        break;
    case CodeResult::Failed:
        text = "Code test FAILED. Everything is put back.";
        break;
    case CodeResult::NotTried:
        text = "Code test NOT RUN. Game unchanged.";
        break;
    case CodeResult::NotCleaned:
        text = "Code test: some memory is left over. Restart the game.";
        break;
    case CodeResult::NotReleased:
        text = "Code test: the game is still paused. Close it.";
        break;
    case CodeResult::NotRestored:
        break;
    }
    constexpr useconds_t after = 10'000'000;
    usleep(after); /* whether the game goes on */
    log("code test: 10 seconds later the game is ", game.process.isGone() ? "GONE" : "still running");
    log("code test: DONE. ", text);
    notify(text);
    return result == CodeResult::Works ? 0 : 1;
}

#elif defined(OL_WRITE_TEST)

int main() {
    log("write test 1b, attached: ", version::menuName, " ", version::menu, ", a few bytes in unused data of the game");
    if (!isOnlyLoader()) {
        log("write test: the menu or a check is already running; exiting");
        notify("Already running.");
        return 0;
    }
    if (!gainDebuggerRights()) {
        log("write test: FAILED, no debugger rights; nothing was written");
        notify("Write test failed: no debugger rights.");
        return 1;
    }
    const Game game = checkGame().game;
    if (!game.build || game.base == 0 || !checkRoutines(game)) {
        log("write test: NOT RUN, no known game version is running; nothing was written");
        notify("Write test not run: start the game first.");
        return 1;
    }
    log("write test: ", game.title, " ", game.build->version, ", pid ", game.process.id(), ", base ", Hex{game.base});
    notify("Write test starts.");
    const WriteResult result = testWrite(game);
    const char *text = "Write test: could not clean up. Restart the game.";
    switch (result) {
    case WriteResult::Works:
        text = "Write test PASSED. Everything is put back.";
        break;
    case WriteResult::NoEffect:
        text = "Write test FAILED: writes have no effect. Game unchanged.";
        break;
    case WriteResult::NotTried:
        text = "Write test NOT RUN: no safe place. Game unchanged.";
        break;
    case WriteResult::NotAttached:
        text = "Write test FAILED: could not attach. Game unchanged.";
        break;
    case WriteResult::NotReleased:
        text = "Write test: the game is still paused. Close it.";
        break;
    case WriteResult::NotRestored:
        break;
    }
    constexpr useconds_t after = 5'000'000;
    usleep(after); /* whether the game goes on */
    log("write test: 5 seconds later the game is ", game.process.isGone() ? "GONE" : "still running");
    log("write test: DONE. ", text);
    notify(text);
    return result == WriteResult::Works ? 0 : 1;
}

#elif defined(OL_CHECK_ONLY)

/* Goes through what the menu needs before it writes anything. Each step is in the log before it starts. */
int main() {
    log("check: ", version::menuName, " ", version::menu, ", check only: the game is not changed");
    if (!isOnlyLoader()) {
        log("check: the menu or another check is already running; exiting");
        notify("Already running.");
        return 0;
    }
    log("check 1/5: debugger rights");
    if (!gainDebuggerRights()) {
        log("check: FAILED, no debugger rights");
        notify("Check failed: no debugger rights.");
        return 1;
    }
    log("check: a first look at the game's memory");
    const Game seen = checkGame().game;
    diagnose(seen);
    if (seen.build && seen.base != 0 && !isCodeReadable(seen)) {
        log("check: the game's code cannot be read, so this goes by its data");
        const bool isListRight = checkRoutines(seen);
        notify("Checking the game's data. Go to story mode if you are not there.");
        const bool isInStory = waitForStoryMode(seen);
        log("check: DONE BY DATA, list ", isListRight ? "right" : "WRONG", ", story mode ", isInStory ? "found" : "NOT FOUND");
        notify(isListRight && isInStory ? "Data check passed. Nothing was changed." : "Data check failed. Nothing was changed.");
        return 0;
    }
    log("check 2/5: the game, its version and its known code");
    std::optional<Game> game = waitForGame();
    if (!game) {
        log("check: FAILED at the game");
        return 1;
    }
    log("check 3/5: the clock function");
    log("check: sceKernelGetProcessTime at ", Hex{game->process.systemFunction("sceKernelGetProcessTime")});
    log("check 4/5: the code with the natives");
    settleNatives(*game);
    log("check 5/5: story mode");
    if (!waitForStoryMode(*game)) {
        log("check: FAILED, no story mode");
        notify("Check failed: story mode was not found.");
        return 1;
    }
    log("check: ALL PASSED, nothing was changed");
    notify("Check passed. Nothing was changed.");
    return 0;
}

#else

namespace {

const char *textOf(LoadResult result) {
    switch (result) {
    case LoadResult::Loaded:
        return "The menu is in the game.";
    case LoadResult::NotTried:
        return "The menu was not loaded. Restart the game and send it again.";
    case LoadResult::Failed:
        return "The menu could not be loaded. The game is unchanged.";
    case LoadResult::LeftOver:
        break;
    }
    return "The menu could not be loaded. Restart the game.";
}

/* Tells the player that there is a menu already. */
void tellMenu(const std::optional<MenuRecord> &menu) {
    if (!menu) { /* one of ours from before 1.48.2 says nothing about itself */
        log("a menu is in the game that this loader knows nothing about; nothing was written");
        notify("Another menu is in the game, or an older ", version::menuName, ". Restart the game, then send this one.");
        return;
    }
    const std::string running = menu->version.data();
    log(version::menuName, " ", running, " is in the game already; nothing was written");
    if (running == version::menu) {
        notify(version::menuName, " ", running, " is already running.");
    } else {
        notify(version::menuName, " ", running, " is already running. Restart the game to use ", version::menu, ".");
    }
}

/* What this menu's loaders wrote about the menu that is in the game. */
std::optional<MenuRecord> findOwnMenu(const Game &game) {
    const std::optional<MenuRecord> record = readMenuRecord(files::folder);
    return game.build && game.base != 0 && record && record->isIn(game) ? record : std::nullopt;
}

/* When another loader is running. */
void tellBusy() {
    const Game game = checkGame().game;
    const bool isKnown = game.build && game.base != 0;
    const std::optional<MenuRecord> menu = findOwnMenu(game);
    if (menu || (isKnown && hasMenu(game))) {
        tellMenu(menu);
        return;
    }
    log("another loader is already running, and has no menu in the game yet; exiting");
    notify(version::menuName, " is already running. The menu appears in story mode.");
}

const char *textOf(Handover result) {
    switch (result) {
    case Handover::NotOurs:
        return "Another menu is in the game. Restart the game to use this one.";
    case Handover::NotReady:
        return "The menu in the game stays. Restart the game to use this one.";
    case Handover::NoAnswer:
        return "The menu in the game did not make room. Be in story mode, not in a menu, and send it again.";
    case Handover::Slow:
        return "The menu in the game is still leaving. Go back to playing and send it again.";
    case Handover::LoaderStays:
        return "The old menu left, but not its loader. Restart the game.";
    case Handover::GameGone:
        return "The game closed. Send the menu again.";
    case Handover::Kept:
    case Handover::Done:
        break;
    }
    return "The old menu left, but its memory is still in use. Restart the game.";
}

/* Looks once whether there is a newer version, and tells the player and the menu. */
class Updater {
  public:
    void start() {
        if (version::updateUrl[0] == '\0') {
            log("update: not looked for, this build does not know where");
        } else if (!isUpdateCheckOn(readFile(files::settings).value_or(""))) {
            log("update: not looked for, it is turned off");
        } else if (check_.start(version::updateUrl)) {
            log("update: looking at ", version::updateUrl);
            toTell_.reset();
        } else {
            toTell_ = newest::notReached;
        }
    }

    void poll(const CoreMailbox &mailbox) {
        if (const std::optional<WebAnswer> answer = check_.poll()) {
            receive(*answer);
        }
        constexpr int32_t mostTries = 5;
        if (toTell_ && (mailbox.tellNewestVersion(*toTell_) || ++tries_ >= mostTries)) {
            toTell_.reset();
        }
    }

    /* What the check found, when it did. */
    [[nodiscard]] std::optional<int32_t> newest() const { return newest_; }

  private:
    void receive(const WebAnswer &answer) {
        if (answer.version == 0) {
            log("update: no answer, failed at ", answer.problem ? answer.problem : "?", ", error ",
                Hex{static_cast<uint32_t>(answer.error)});
            toTell_ = newest::notReached;
            return;
        }
        char text[24];
        TextWriter out(text);
        appendVersion(out, answer.version);
        constexpr int32_t own = versionNumber(version::menu);
        const bool isNewer = own != 0 && answer.version > own;
        log("update: the newest version is ", text, isNewer ? ", which is newer" : ", nothing newer");
        if (isNewer) {
            constexpr bool canInstall = version::releaseUrl[0] != '\0';
            notify("Version ", text, canInstall ? " is out. Install it in About." : " is out. Get it on GitHub.");
        }
        newest_ = answer.version;
        toTell_ = answer.version;
    }

    UpdateCheck check_;
    std::optional<int32_t> newest_;
    std::optional<int32_t> toTell_ = newest::notAsked;
    int32_t tries_ = 0;
};

/* Installs a newer version when the player asks for it in the menu. */
class InstallDesk {
  public:
    void poll(const CoreMailbox &mailbox, std::optional<int32_t> newest) {
        constexpr int32_t mostTries = 5;
        if (const std::optional<InstallBox> box = mailbox.readInstall()) {
            if (const std::optional<InstallBox::Answer> answer = installer_->poll(*box, newest)) {
                toTell_ = answer;
                tries_ = 0;
            }
        }
        if (toTell_ && (mailbox.tellInstall(*toTell_) || ++tries_ >= mostTries)) {
            toTell_.reset();
        }
    }

  private:
    /* Never deleted, as its thread may outlast everything else. */
    Installer *const installer_ = new Installer({.own = versionNumber(version::menu), .releases = version::releaseUrl});
    std::optional<InstallBox::Answer> toTell_;
    int32_t tries_ = 0;
};

/* Does the file work for the menu until the game ends or the menu left it. */
void serve(const Game &game, uint64_t shared, const std::optional<MenuPlace> &place, Updater *updater) {
    constexpr useconds_t betweenPolls = 50'000;
    CoreMailbox mailbox(game.process, shared);
    StallWatcher watcher(game);
    TeleportWatcher teleports(game, shared);
    InstallDesk installs;
    while (!game.process.isGone()) {
        if (mailbox.poll()) {
            teleports.start();
        }
        if (updater) {
            updater->poll(mailbox);
        }
        installs.poll(mailbox, updater ? updater->newest() : std::nullopt);
        watcher.poll();
        teleports.poll();
        if (place && hasLeft(game.process, *place)) {
            mailbox.poll(); /* its last lines */
            log("the menu made room for another version; exiting");
            return;
        }
        usleep(betweenPolls);
    }
    log("game exited");
}

/* Takes the menu of another version out of the game, if it is there. Returns whether this one can go in now. */
bool makeRoom(const Game &game, const std::optional<MenuRecord> &own, LoaderLock &lock) {
    constexpr std::chrono::seconds patience{3};
    const std::optional<MenuPlace> place = readMenuPlace(files::folder);
    if (own && place) {
        log(version::menuName, " ", own->version.data(), " is in the game at ", Hex{place->region}, ", to be replaced");
        const Handover result = takeOut(game, *place, lock);
        if (result != Handover::Done) {
            log("the menu was not replaced, result ", static_cast<int32_t>(result));
            notify(textOf(result));
        }
        return result == Handover::Done;
    }
    const std::optional<MenuRecord> last = readMenuRecord(files::folder);
    if (last && place && isLeftOver(game, *last, *place)) { /* the game does not have the memory for two */
        log("the memory of an earlier menu is still in the game at ", Hex{place->region}, "; exiting");
        notify(textOf(Handover::Kept));
        return false;
    }
    if (!lock.waitUntilAlone(patience)) {
        tellBusy();
        return false;
    }
    return true;
}

/* Whether this menu can go in the place of the one that is in the game. The same version has nothing new. */
bool canReplace(const MenuRecord &own) {
    return std::string_view(own.version.data()) != version::menu && readMenuPlace(files::folder);
}

} // namespace

int main() {
    log(version::menuName, " ", version::menu, " (base ", version::base, ")");
    constexpr std::chrono::seconds patience{1}; /* a loader ends shortly after its game */
    gainDebuggerRights(); /* to look at the other loaders */
    static LoaderLock lock(files::folder, files::lock); /* until the process ends */
    const LoaderLock::Turn turn = lock.begin();
    const std::optional<MenuRecord> running = turn == LoaderLock::Turn::Second ? findOwnMenu(checkGame().game) : std::nullopt;
    const bool isReplacing = running && canReplace(*running);
    if (turn == LoaderLock::Turn::Busy || (!isReplacing && !lock.waitUntilAlone(running ? std::chrono::seconds{0} : patience))) {
        tellBusy();
        return 0;
    }

    std::optional<Game> game = waitForGame();
    if (!game) {
        return 0;
    }
    const std::optional<MenuRecord> own = findOwnMenu(*game);
    if ((own && !canReplace(*own)) || (!own && hasMenu(*game))) {
        tellMenu(own);
        if (own && own->isOwn(*game) && lock.waitUntilAlone({})) { /* its loader was closed, and without one nothing is saved */
            log("going on for the loader that put it there");
            serve(*game, own->shared, readMenuPlace(files::folder), nullptr);
        }
        return 0;
    }
    if (!waitForStoryMode(*game)) {
        log("wait: never reached story mode; nothing was written");
        notify("Story mode did not start. Send the menu again.");
        return 0;
    }

    settleNatives(*game);
    if (!makeRoom(*game, own, lock)) {
        return 1;
    }
    const LoadedMenu menu = loadMenu(*game);
    if (menu.result != LoadResult::Loaded) {
        notify(textOf(menu.result));
        return 1;
    }

    if (!writeMenuRecord(files::folder, MenuRecord::of(*game, menu.shared), menu.place)) {
        log("the menu could not be written down, so a later one cannot replace it");
    }

    static Updater updater; /* its thread may outlast this function */
    updater.start();
    serve(*game, menu.shared, menu.place, &updater);
    return 0;
}

#endif
