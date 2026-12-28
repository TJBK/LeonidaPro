#include "ol_loader/game.hpp"

#include <algorithm>
#include <iterator>
#include <vector>

#include "ol_loader/log.hpp"
#include "ol_loader/verify.hpp"

namespace ol::loader {

namespace {

/* A native's handler has its uid as a constant where it complains about wrong arguments, which can be several KB in
 * (at most about 0x2990 seen). This reads in parts and stops at the first match, or at the first part that will not
 * read. Uids are unique, so running into the next handler cannot match by mistake. */
bool hasUid(const Process &process, uint64_t handler, uint64_t uid) {
    constexpr size_t longest = 0x3000;
    constexpr size_t part = 0x400;
    std::vector<uint8_t> code;
    while (code.size() < longest) {
        const size_t have = code.size();
        code.resize(have + part);
        if (!process.readBytes(handler + have, std::span(code).subspan(have))) {
            return false;
        }
        if (containsUid(code, uid)) {
            return true;
        }
    }
    return false;
}

bool isKnownNative(const Build &build, uint32_t index) {
    return offsetEntries[index].kind == OffsetKind::Native && build.value[index] != unknownOffset;
}

bool isInPlace(const Game &game, const Build &build, uint32_t index) {
    return hasUid(game.process, build.entry(index, game.base), offsetEntries[index].uid);
}

/* The routines that the game's data leads to, for when its code is hidden. */
struct KnownSlot {
    const char *name;
    AddressId place;
    AddressId routine;
};

constexpr KnownSlot knownSlots[] = {
    {.name = "script", .place = addresses::scriptSlot, .routine = addresses::scriptRoutine},
    {.name = "render", .place = addresses::acquireSlot, .routine = addresses::acquireRoutine},
    {.name = "image", .place = addresses::imageSlot, .routine = addresses::imageRoutine},
    {.name = "sound", .place = addresses::soundSlot, .routine = addresses::soundRoutine},
};

uint64_t valueOf(const Game &game, const KnownSlot &slot) {
    return game.process.readPointer(game.address(slot.place));
}

/* Each version has another amount of code. */
bool hasCodeSizeOf(const Game &game, const Build &build) {
    const uint64_t size = build.entry(addresses::codeEnd.index, game.base) - game.base;
    const std::vector<MemoryRange> memory = game.process.memory();
    const auto code = std::ranges::find(memory, game.base, &MemoryRange::start);
    return code != memory.end() && code->end == game.base + remote::wholePages(size);
}

enum class Fit : uint8_t { Same, Other, Unknown };

/* Other tools may have replaced a few of the pointers. A game that still loads has nothing there yet. */
Fit compare(const Game &game, const Build &build) {
    constexpr int32_t mostReplaced = 8;
    int32_t same = 0;
    int32_t others = 0;
    for (const KnownPointer &pointer : build.pointers) {
        const uint64_t found = game.process.readPointer(game.base + (pointer.place - build.imageBase));
        if (found == game.base + (pointer.target - build.imageBase)) {
            same++;
        } else if (isInImage(game.base, found)) {
            others++;
        }
    }
    if (same + mostReplaced >= build.pointers.size()) {
        return Fit::Same;
    }
    return others > mostReplaced ? Fit::Other : Fit::Unknown;
}

struct Recognized {
    const Build *build = nullptr;
    bool isOther = true; /* none of those that are supported */
};

Recognized recognize(const Game &game) {
    Recognized result;
    for (const Build &build : builds) {
        const Fit fit = compare(game, build);
        if (fit == Fit::Same) {
            return {.build = &build, .isOther = false};
        }
        result.isOther = result.isOther && fit == Fit::Other;
    }
    return result;
}

template <typename... Parts> std::string join(const Parts &...parts) {
    char text[256];
    TextWriter(text).append(detail::asText(parts)..., "");
    return text;
}

std::string versionOf(const GameCheck &check) {
    const std::string version = check.game.build->version;
    return check.version == version ? version : version + " (the console says " + check.version + ")";
}

/* Whether the game's code and the controller's slot are as expected. */
void checkCode(GameCheck &check) {
    Game &game = check.game;
    int32_t total = 0;
    int32_t matched = 0;
    for (uint32_t i = 0; i < offsetCount; i++) {
        if (isKnownNative(*game.build, i)) {
            total++;
            matched += isInPlace(game, *game.build, i) ? 1 : 0;
        }
    }

    const uint64_t stubAddress = game.address(addresses::padStub);
    const uint64_t slotAddress = game.address(addresses::padSlot);
    const auto stub = game.process.read<ImportStub>(stubAddress);
    const auto slot = game.process.read<uint64_t>(slotAddress);
    const bool isStubGood = stub && isImportStub(*stub, stubAddress, slotAddress);
    const bool isSlotGood = slot && isImportLoaded(*slot, game.base, stubAddress);

    check.state = matched == total && isStubGood && isSlotGood ? GameState::Ready : GameState::NotReady;
    check.detail = join(game.title, " ", versionOf(check), ", pid ", game.process.id(), ", base ", Hex{game.base},
                        ": natives ", matched, "/", total, ", controller stub ", isStubGood ? "ok" : "MISMATCH",
                        ", slot ", isSlotGood ? "ok" : "not ready");
}

/* The same without reading any code. */
void checkData(GameCheck &check) {
    const Game &game = check.game;
    const bool isSizeGood = hasCodeSizeOf(game, *game.build);
    const auto matched = static_cast<int32_t>(std::ranges::count_if(
        knownSlots, [&](const KnownSlot &slot) { return isExpectedIn(game, valueOf(game, slot), slot.routine); }));
    const auto total = static_cast<int32_t>(std::size(knownSlots));
    const auto pad = game.process.read<uint64_t>(game.address(addresses::padSlot));
    const bool isPadGood = pad && isImportLoaded(*pad, game.base, game.address(addresses::padStub));

    check.state = isSizeGood && matched == total && isPadGood ? GameState::Ready : GameState::NotReady;
    check.detail = join(game.title, " ", versionOf(check), ", pid ", game.process.id(), ", base ", Hex{game.base},
                        ": the code is hidden, its size ", isSizeGood ? "ok" : "MISMATCH", ", routines ", matched, "/",
                        total, ", controller ", isPadGood ? "ok" : "not ready");
}

} // namespace

bool isExpectedIn(const Game &game, uint64_t slotValue, AddressId routine) {
    /* Other tools map their code right behind the image. */
    constexpr uint64_t behindImage = 0xe880000;
    return slotValue == game.address(routine) ||
           (slotValue != 0 && (!isInImage(game.base, slotValue) || slotValue >= game.base + behindImage));
}

GameCheck checkGame() {
    GameCheck check;
    if (!gainDebuggerRights()) {
        check.detail = "could not gain debugger rights";
        return check;
    }
    const std::optional<RunningTitle> running = findRunningTitle(titleIds);
    if (!running) {
        check.detail = "the game is not running";
        return check;
    }

    Game &game = check.game;
    game.process = running->process;
    game.title = running->title;
    check.version = installedVersion(game.title).value_or("unknown version");
    check.state = GameState::NotReady;
    game.base = game.process.base();
    if (game.base == 0) {
        check.detail = join("pid ", game.process.id(), " has no known map base");
        return check;
    }
    game.process.lookAtCode();

    const Recognized recognized = recognize(game);
    if (recognized.isOther) {
        check.state = GameState::Unsupported;
        check.detail = join(game.title, " ", check.version, " is not supported: its functions are in other places");
        return check;
    }
    game.build = recognized.build ? recognized.build : findBuild(game.title, check.version);
    if (!game.build) {
        check.detail = join(game.title, " ", check.version, ": its data is not there yet");
        return check;
    }
    if (game.process.hidesCode()) {
        checkData(check);
    } else {
        checkCode(check);
    }
    return check;
}

void logMismatches(const Game &game) {
    if (!game.build || game.base == 0) {
        return;
    }
    if (game.process.hidesCode()) {
        for (const KnownSlot &slot : knownSlots) {
            log("probe: the ", slot.name, " slot holds ", Hex{valueOf(game, slot)}, ", the routine is at ",
                Hex{game.address(slot.routine)});
        }
        return;
    }
    for (uint32_t i = 0; i < offsetCount; i++) {
        if (isKnownNative(*game.build, i) && !isInPlace(game, *game.build, i)) {
            log("probe: ", offsetEntries[i].name, " is not at ", Hex{game.build->value[i]});
        }
    }
}

} // namespace ol::loader
