#include "check.hpp"
#include "fake_process.hpp"

#include "ol_loader/inject.hpp"

#include <algorithm>
#include <array>
#include <memory>

#include <sys/mman.h>

using namespace ol;
using namespace ol::loader;

namespace {

/* A game of one of the supported versions that hides its code. Reading that ends the test. */
class HiddenGame {
  public:
    static constexpr uint64_t systemRoutine = 0x900001230;

    explicit HiddenGame(const Build &build)
        : image_(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0)) {
        constexpr int runnable = 4;
        const auto base = reinterpret_cast<uint64_t>(image_);
        const uint64_t code = remote::wholePages(build.entry(addresses::codeEnd.index, base) - base);
        mprotect(image_, code, PROT_NONE);
        fakeProcess = {.memory = {{base, base + code, runnable}, {base + code, base + size, PROT_READ | PROT_WRITE}},
                       .title = build.titleIds[0],
                       .version = build.version,
                       .base = base};
        game_ = {.process = Process(1), .title = build.titleIds[0], .build = &build, .base = base};
        fillPointers(build.pointers.size());
        put(addresses::acquireSlot, game_.address(addresses::acquireRoutine));
        put(addresses::scriptSlot, game_.address(addresses::scriptRoutine));
        put(addresses::imageSlot, game_.address(addresses::imageRoutine));
        put(addresses::soundSlot, game_.address(addresses::soundRoutine));
        put(addresses::padSlot, systemRoutine);
    }
    ~HiddenGame() { munmap(image_, size); }
    HiddenGame(const HiddenGame &) = delete;
    HiddenGame &operator=(const HiddenGame &) = delete;

    [[nodiscard]] const Game &game() const { return game_; }
    [[nodiscard]] uint64_t get(AddressId slot) const { return *at(slot); }
    void put(AddressId slot, uint64_t routine) const { *at(slot) = routine; }

    /* The first of those that tell the version, `moved` by some bytes; the others are empty. Where another version has
     * them there is some other function, as in the real game. */
    void fillPointers(int32_t count, uint64_t moved = 0) const {
        const Build &build = *game_.build;
        for (const Build &other : builds) {
            for (const KnownPointer &pointer : other.pointers) {
                *reinterpret_cast<uint64_t *>(game_.base + (pointer.place - other.imageBase)) = game_.base;
            }
        }
        for (int32_t i = 0; i < build.pointers.size(); i++) {
            const KnownPointer &pointer = build.pointers.begin()[i];
            const uint64_t target = game_.base + (pointer.target - build.imageBase) + moved;
            *reinterpret_cast<uint64_t *>(game_.base + (pointer.place - build.imageBase)) = i < count ? target : 0;
        }
    }

  private:
    static constexpr size_t size = 0xe880000;

    [[nodiscard]] uint64_t *at(AddressId slot) const { return reinterpret_cast<uint64_t *>(game_.address(slot)); }

    void *image_;
    Game game_;
};

constexpr std::array slots = {addresses::acquireSlot, addresses::imageSlot, addresses::soundSlot, addresses::padSlot,
                              addresses::scriptSlot};

using Trampolines = std::array<uint8_t, LoadedCore::trampolinesSize>;

LoadedCore coreWith(Trampolines &trampolines) {
    return {.trampolines = reinterpret_cast<uint64_t>(trampolines.data()),
            .codeHooks = 0,
            .shared = 0,
            .tick = 1,
            .pad = 2,
            .render = 4,
            .image = 5,
            .sound = 6,
            .codeSize = remote::pageSize};
}

} // namespace

TEST(knowsEachVersionWithoutItsCode) {
    for (const Build &build : builds) {
        const HiddenGame hidden(build);
        CHECK(checkGame().state == GameState::Ready);
        for (const char *version : {"", "01.002.001", "01.003.001", "01.003.002"}) { /* a patch can say anything */
            fakeProcess.version = version;
            const GameCheck check = checkGame();
            CHECK(check.state == GameState::Ready);
            CHECK(check.game.build == &build);
        }
    }
}

TEST(waitsForTheDataOfAnUnknownVersion) {
    const HiddenGame hidden(builds[1]);
    fakeProcess.version = "01.003.002";
    for (const int32_t count : {0, 128}) {
        hidden.fillPointers(count);
        CHECK(checkGame().state == GameState::NotReady);
    }
    hidden.fillPointers(250); /* other tools replaced the rest */
    CHECK(checkGame().state == GameState::Ready);
}

TEST(goesByTheVersionNumberWhenTheDataDoesNotTell) {
    const HiddenGame hidden(builds[1]);
    hidden.fillPointers(0);
    const GameCheck check = checkGame();
    CHECK(check.state == GameState::Ready);
    CHECK(check.game.build == &builds[1]);
}

TEST(refusesAnUpdateWhateverItsNumber) {
    const HiddenGame hidden(builds[1]);
    hidden.fillPointers(256, 16);
    CHECK(checkGame().state == GameState::Unsupported);
    fakeProcess.version = "01.004.000";
    CHECK(checkGame().state == GameState::Unsupported);
}

TEST(waitsUntilTheSlotsAreFilled) {
    const HiddenGame hidden(builds[0]);
    hidden.put(addresses::padSlot, hidden.game().address(addresses::padStub) + sizeof(ImportStub));
    CHECK(checkGame().state == GameState::NotReady);
    hidden.put(addresses::padSlot, HiddenGame::systemRoutine);
    CHECK(checkGame().state == GameState::Ready);
    hidden.put(addresses::imageSlot, 0);
    CHECK(checkGame().state == GameState::NotReady);
}

TEST(refusesAnotherVersion) {
    const HiddenGame hidden(builds[0]);
    hidden.put(addresses::soundSlot, hidden.game().address(addresses::imageRoutine));
    CHECK(checkGame().state == GameState::NotReady);
    hidden.put(addresses::soundSlot, HiddenGame::systemRoutine); /* of another tool */
    CHECK(checkGame().state == GameState::Ready);
    fakeProcess.memory[0].end += remote::pageSize;
    CHECK(checkGame().state == GameState::NotReady);
}

TEST(hooksTheDataAndNoCode) {
    const HiddenGame hidden(builds[0]);
    const auto trampolines = std::make_unique<Trampolines>();
    const LoadedCore core = coreWith(*trampolines);
    CHECK(installDataHooks(hidden.game(), core));
    for (const AddressId slot : slots) {
        CHECK(hidden.get(slot) >= core.trampolines && hidden.get(slot) < core.trampolines + trampolines->size());
    }
}

TEST(aHookThatFailsTakesTheOthersWithIt) {
    for (int failing = 1; failing <= static_cast<int>(slots.size()); failing++) {
        const HiddenGame hidden(builds[0]);
        std::array<uint64_t, slots.size()> before = {};
        std::ranges::transform(slots, before.begin(), [&](AddressId slot) { return hidden.get(slot); });
        const auto trampolines = std::make_unique<Trampolines>();
        fakeProcess.failingSlotWrite = failing;
        CHECK(!installDataHooks(hidden.game(), coreWith(*trampolines)));
        for (size_t i = 0; i < slots.size(); i++) {
            CHECK_EQUAL(hidden.get(slots[i]), before[i]);
        }
    }
}
