#include "check.hpp"
#include "fake_process.hpp"

#include "ol_loader/game.hpp"

#include <sys/mman.h>

using namespace ol;
using namespace ol::loader;

namespace {

/* A game of one of the supported versions, with the real offsets. It hides its code. */
class HiddenGame {
  public:
    static constexpr uint64_t systemRoutine = 0x900001230;

    explicit HiddenGame(const Build &build)
        : image_(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0)) {
        const auto base = reinterpret_cast<uint64_t>(image_);
        fakeProcess = {.title = build.titleIds[0],
                       .version = build.version,
                       .base = base,
                       .codeEnd = build.entry(addresses::codeEnd.index, base)};
        game_ = {.process = Process(1), .title = build.titleIds[0], .build = &build, .base = base, .natives = {}};
        fillPointers(build.pointers.size());
        put(addresses::acquireSlot, game_.address(addresses::acquireRoutine));
        put(addresses::imageSlot, game_.address(addresses::imageRoutine));
        put(addresses::soundSlot, game_.address(addresses::soundRoutine));
        put(addresses::padSlot, systemRoutine);
    }
    ~HiddenGame() { munmap(image_, size); }
    HiddenGame(const HiddenGame &) = delete;
    HiddenGame &operator=(const HiddenGame &) = delete;

    [[nodiscard]] const Game &game() const { return game_; }
    void put(AddressId slot, uint64_t value) const { *reinterpret_cast<uint64_t *>(game_.address(slot)) = value; }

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
            const KnownPointer &pointer = build.pointers[i];
            const uint64_t target = game_.base + (pointer.target - build.imageBase) + moved;
            *reinterpret_cast<uint64_t *>(game_.base + (pointer.place - build.imageBase)) = i < count ? target : 0;
        }
    }

    /* Nothing is there yet. */
    void emptyPointers() const {
        for (const Build &build : builds) {
            for (const KnownPointer &pointer : build.pointers) {
                *reinterpret_cast<uint64_t *>(game_.base + (pointer.place - build.imageBase)) = 0;
            }
        }
    }

  private:
    static constexpr size_t size = 0x10000000;

    void *image_;
    Game game_;
};

const Build &newest() {
    return *findBuild("PPSA01547", "01.003.001");
}

const Build &older() {
    return *findBuild("PPSA01547", "01.002.001");
}

} // namespace

TEST(knowsEachVersionWithoutItsCode) {
    for (const Build &build : builds) {
        const HiddenGame hidden(build);
        for (const char *version : {"", "01.002.001", "01.003.001", "01.003.002"}) { /* a patch can say anything */
            fakeProcess.version = version;
            const GameCheck check = checkGame();
            CHECK(check.state == GameState::Ready);
            CHECK(check.game.build == &build);
        }
    }
}

TEST(saysWhatItWentBy) {
    const HiddenGame hidden(newest());
    CHECK(checkGame().detail.starts_with("PPSA01547 01.003.001, pid 1, base "));
    CHECK(checkGame().detail.ends_with(": code cannot be read, routines 3/3, controller slot ok, version data 256/256"));
    fakeProcess.version = "01.002.001";
    CHECK(checkGame().detail.starts_with("PPSA01547 01.003.001 (the console says 01.002.001), pid 1, "));
}

TEST(knowsTheOtherTitles) {
    const HiddenGame hidden(newest());
    for (const char *title : {"PPSA29660", "PPSA38500"}) {
        fakeProcess.title = title;
        CHECK(checkGame().state == GameState::Ready);
        hidden.fillPointers(256, 16); /* the same number, but other code */
        CHECK(checkGame().state == GameState::NotReady);
        CHECK(checkGame().game.build == nullptr);
        hidden.fillPointers(256);
    }
    fakeProcess.title = "PPSA00001";
    CHECK(checkGame().state == GameState::Missing);
}

TEST(aTitleThatWasNeverSeenWithAVersionIsNotUsed) {
    const HiddenGame hidden(older());
    fakeProcess.title = "PPSA29660";
    CHECK(checkGame().state == GameState::Unsupported);
    CHECK(checkGame().game.build == nullptr);
}

TEST(waitsUntilTheDataTellsTheVersion) {
    const HiddenGame hidden(newest());
    for (const char *version : {"", "01.003.001", "01.003.002"}) {
        fakeProcess.version = version;
        hidden.emptyPointers();
        CHECK(checkGame().state == GameState::NotReady);
        CHECK(checkGame().game.build == nullptr); /* so nothing is written */
        hidden.fillPointers(247);
        CHECK(checkGame().state == GameState::NotReady);
        hidden.fillPointers(248); /* other tools replaced the rest */
        CHECK(checkGame().state == GameState::Ready);
    }
}

TEST(refusesAnUpdateWhateverItsNumber) {
    const HiddenGame hidden(newest());
    hidden.fillPointers(256, 16);
    CHECK(checkGame().state == GameState::NotReady);
    CHECK(checkGame().game.build == nullptr);
    fakeProcess.version = "01.004.000";
    CHECK(checkGame().state == GameState::Unsupported);
    CHECK(checkGame().game.build == nullptr);
}

TEST(stillNeedsTheSlots) {
    const HiddenGame hidden(older());
    hidden.put(addresses::padSlot, hidden.game().address(addresses::padStub) + 6);
    CHECK(checkGame().state == GameState::NotReady);
    hidden.put(addresses::padSlot, HiddenGame::systemRoutine);
    CHECK(checkGame().state == GameState::Ready);
}

TEST(worksWithSlotsThatABackportChanged) {
    for (const AddressId slot : {addresses::acquireSlot, addresses::imageSlot, addresses::soundSlot, addresses::padSlot}) {
        const HiddenGame hidden(newest());
        for (const uint64_t routine : {uint64_t{0x920004560}, hidden.game().base + 0xe880100}) {
            hidden.put(slot, routine);
            CHECK(checkGame().state == GameState::Ready);
        }
        hidden.put(slot, hidden.game().base + 0x500); /* something else in the game: the address is wrong */
        CHECK(checkGame().state == GameState::NotReady);
        hidden.put(slot, 0);
        CHECK(checkGame().state == GameState::NotReady);
    }
}

TEST(doesNotLoadASecondMenu) {
    constexpr uint64_t menu = 0x880001000;
    const HiddenGame hidden(newest());
    hidden.put(addresses::acquireSlot, menu);
    hidden.put(addresses::imageSlot, menu + 0x40);
    CHECK(checkGame().state == GameState::NotReady);
    CHECK(checkGame().detail.find("a menu is in the game already") != std::string::npos);
}

TEST(readableCodeIsCheckedToo) {
    const HiddenGame hidden(newest());
    *reinterpret_cast<uint8_t *>(hidden.game().address(AddressId{natives::playerHandle.index})) = 1;
    fakeProcess.hidesCode = false; /* but none of the natives is there */
    CHECK(checkGame().state == GameState::NotReady);
    CHECK(checkGame().detail.find("controller stub changed") != std::string::npos);
}

TEST(scriptAddressesFitTogetherInEachVersion) {
    for (const Build &build : builds) {
        const uint64_t threads = build.value[addresses::scriptThreadClass.index];
        CHECK(build.value[addresses::scriptThreads.index] != unknownOffset);
        CHECK(threads != unknownOffset);
        CHECK_EQUAL(build.value[addresses::scriptContextClass.index] - threads, 0x180);
        /* These classes moved together. */
        CHECK_EQUAL(build.value[addresses::imageSlot.index] - threads, 0x2eb20);
        CHECK_EQUAL(threads - build.value[addresses::soundSlot.index], 0x1b4e8);
    }
}
