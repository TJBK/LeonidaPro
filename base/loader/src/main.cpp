#include <algorithm>
#include <cstddef>
#include <string>

#include <dlfcn.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ps5/kernel.h>

#include "ol/update.hpp"
#include "ol_build.hpp"
#include "ol_loader/code_hooks.hpp"
#include "ol_loader/files.hpp"
#include "ol_loader/inject.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/menu_api.hpp"
#include "ol_loader/music_player.hpp"
#include "ol_loader/remote.hpp"
#include "ol_loader/update.hpp"
#include "ol_loader/verify.hpp"
#include "ol_loader/wait.hpp"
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

/* Does the file work for the core, which leaves its log and settings in the shared block. */
class CoreMailbox {
  public:
    CoreMailbox(const Process &process, uint64_t shared) : process_(process), shared_(shared) {}

    void poll() {
        copyLog();
        copySettings();
        if (polls_++ % pollsBetweenReadings == 0) {
            tellReadings();
        }
    }

    /* As a number, or one of ol::newest. */
    [[nodiscard]] bool tellNewestVersion(int32_t version) const {
        return process_.write(shared_ + offsetof(SharedBlock, newestVersion), bytesOf(version));
    }

  private:
    static constexpr uint32_t pollsBetweenReadings = 40;

    /* The next time will do when a write fails. */
    void tellReadings() const {
        constexpr int32_t firstSensor = 0;
        int32_t cpu = 0;
        int32_t chip = 0;
        if (sceKernelGetCpuTemperature(&cpu) == 0) {
            static_cast<void>(process_.write(shared_ + offsetof(SharedBlock, cpuTemperature), bytesOf(cpu)));
        }
        if (sceKernelGetSocSensorTemperature(firstSensor, &chip) == 0) {
            static_cast<void>(process_.write(shared_ + offsetof(SharedBlock, chipTemperature), bytesOf(chip)));
        }
        if (const auto fan = readFanSpeed()) {
            static_cast<void>(process_.write(shared_ + offsetof(SharedBlock, fanSpeed), bytesOf(*fan)));
        }
    }

    [[nodiscard]] std::optional<uint32_t> readNumber(size_t place) const {
        return process_.read<uint32_t>(shared_ + place);
    }

    void copyLog() {
        using Line = std::array<char, SharedBlock::logLineSize>;
        constexpr uint32_t lineCount = SharedBlock::logLineCount;
        const uint32_t tail = readNumber(offsetof(SharedBlock, logTail)).value_or(0);
        if (tail <= logSeen_) {
            return;
        }
        for (uint32_t i = std::max(logSeen_, tail > lineCount ? tail - lineCount : 0); i < tail; i++) {
            const uint64_t place = offsetof(SharedBlock, logLines) + ((i % lineCount) * sizeof(Line));
            auto line = process_.read<Line>(shared_ + place);
            if (!line) {
                break;
            }
            line->back() = '\0';
            log("core: ", line->data());
        }
        logSeen_ = tail;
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
};

/* Looks once for a newer version of the menu, beside everything else. */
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
            notify("Version ", text, " is out. Get it on GitHub.");
        }
        toTell_ = answer.version;
    }

    UpdateCheck check_;
    std::optional<int32_t> toTell_ = newest::notAsked;
    int32_t tries_ = 0;
};

/* A waiting loader is easy to send twice, and two of them would both patch the game. The lock goes
 * away with the process that holds it. */
bool isOnlyLoader() {
    mkdir(files::folder, 0777);
    const int file = open(files::lock, O_CREAT | O_RDWR, 0666);
    return file < 0 || flock(file, LOCK_EX | LOCK_NB) == 0;
}

/* Until story mode is up, also when the game closes on the way there and starts again. */
std::optional<Game> waitForStory() {
    while (std::optional<Game> game = waitForGame()) {
        switch (waitForStoryMode(*game)) {
        case StoryWait::Ready:
            return game;
        case StoryWait::GameClosed:
            break;
        case StoryWait::TimedOut:
            notify("Story mode did not start. Send the menu again.");
            return std::nullopt;
        }
    }
    return std::nullopt;
}

/* It may still be starting when the loader is sent. Only call this in story mode: a game that is still starting does
 * not expect calls from outside. */
bool waitForRemoteCalls(const Process &process) {
    constexpr int mostSeconds = 20;
    for (int i = 0; i < mostSeconds; i++) {
        if (remote::isAvailable(process.id())) {
            return true;
        }
        if (i == 0) {
            log("wait: the game hides its code, and kstuff does not answer yet");
        }
        sleep(1);
    }
    return false;
}

std::optional<LoadedCore> inject(Game &game) {
    const bool isHidden = game.process.hidesCode();
    std::optional<LoadedCore> core = loadCore(game);
    if (core && !(isHidden ? installDataHooks(game, *core) : installHooks(game, *core))) {
        core.reset();
    }
    return core;
}

} // namespace

int main() {
    const bool isOnly = isOnlyLoader();
    /* Otherwise the log is still in use by the other loader. */
    if (isOnly) {
        startNewLog();
    }
    log(version::menuName, " ", version::menu, " (base ", version::base, "), Build ID ", version::build, ", firmware ",
        Hex{kernel_get_fw_version()});
    if (!isOnly) {
        log("another loader is already running; exiting");
        notify("Already running.");
        return 0;
    }

    std::optional<Game> game = waitForStory();
    if (!game) {
        return 0;
    }
    if (game->process.hidesCode() && !waitForRemoteCalls(game->process)) {
        log("wait: no answer from kstuff; nothing was written");
        notify("This copy of the game needs kstuff. Load it, then send the menu again.");
        return 1;
    }

    const std::optional<LoadedCore> core = inject(*game);
    if (!core) {
        notify("The menu could not be loaded. See loader.log.");
        return 1;
    }

    CoreMailbox mailbox(game->process, core->shared);
    const CodeHooks codeHooks(game->process, core->shared + offsetof(SharedBlock, codeHooks), core->codeHooks);
    MusicPlayer music(game->process, core->shared + offsetof(SharedBlock, music), files::music);
    MenuApi api(game->process, core->shared + offsetof(SharedBlock, api));
    static Updater updater; /* its thread may outlast this function */
    updater.start();
    constexpr uint32_t stepsBetweenPolls = 5;
    bool hasController = true;
    for (uint32_t step = 0; !game->process.isGone(); step++) {
        const bool isPollDue = step % stepsBetweenPolls == 0;
        if (isPollDue) {
            mailbox.poll();
            updater.poll(mailbox);
            codeHooks.poll();
            if (hasController && !isPadHookInPlace(*game, *core)) {
                hasController = false;
                log("hooks: another tool now reads the controller before the menu");
            }
        }
        api.poll();
        if (isPollDue || music.isPlaying()) {
            music.poll();
        }
        usleep(10'000);
    }
    log("game exited");
    return 0;
}
