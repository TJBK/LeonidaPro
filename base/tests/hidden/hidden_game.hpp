#pragma once

#include "fake_process.hpp"

#include "ol_loader/game.hpp"

#include <sys/mman.h>

using namespace ol;
using namespace ol::loader;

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

inline const Build &newest() {
    return *findBuild("PPSA01547", "01.003.001");
}

inline const Build &older() {
    return *findBuild("PPSA01547", "01.002.001");
}
