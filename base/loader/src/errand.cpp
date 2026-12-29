/* Not in the test builds. */
#ifndef OL_CHECK_ONLY

#include "ol_loader/errand.hpp"

#include <algorithm>
#include <array>
#include <vector>

#include <sys/mman.h>
#include <unistd.h>

#include <ps5/kernel.h>

#include "ol_loader/direct_memory.hpp"
#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

/* Waits until the routine is done, or for five seconds. */
MemoryRequest waitForMemory(const Game &game, const Room &room) {
    constexpr int32_t mostTries = 1'000;
    constexpr useconds_t pause = 5'000;
    MemoryRequest request = {};
    for (int32_t i = 0; i < mostTries && request.stage != MemoryRequest::Done && !game.process.isGone(); i++) {
        usleep(pause);
        request = room.request().value_or(request);
    }
    return request;
}

/* Whether no thread is in the routine any more, which nothing leads to now. */
bool waitUntilLeft(const Room &room) {
    constexpr int32_t mostTries = 100;
    constexpr int32_t enough = 10; /* looks in a row, as a call is not counted in its first and last instructions */
    constexpr useconds_t pause = 20'000;
    int32_t quiet = 0;
    for (int32_t i = 0; i < mostTries && quiet < enough; i++) {
        usleep(pause);
        const std::optional<MemoryRequest> request = room.request();
        quiet = request && request->inside == 0 ? quiet + 1 : 0;
    }
    return quiet == enough;
}

} // namespace

bool resetSlot(const Process &process, uint64_t slot, uint64_t ours, uint64_t routine) {
    constexpr int32_t mostTries = 5;
    for (int32_t i = 0; i < mostTries; i++) {
        const auto now = process.read<uint64_t>(slot);
        if (now && *now != ours) {
            return true;
        }
        static_cast<void>(replaceDirectly(process, slot, ours, routine));
    }
    return process.read<uint64_t>(slot) == routine;
}

bool Room::find() {
    constexpr int32_t looks = 5;
    constexpr useconds_t pause = 400'000;
    dynlib_obj_t program = {};
    if (kernel_dynlib_obj(game_.process.id(), 0, &program) != 0 || uint64_t(program.mapbase) != game_.base) {
        log("room: no record of the program");
        return false;
    }
    const uint64_t end = game_.base + uint64_t(program.mapsize);
    const std::vector<Mapping> mappings = mappingsOf(game_.process.id());
    const auto last = std::ranges::find(mappings, end, &Mapping::end);
    if (last == mappings.end() || last->start <= game_.base || end - last->start < size ||
        last->protection != (PROT_READ | PROT_WRITE)) {
        log("room: the end of the program is not plain data here");
        return false;
    }
    mapping_ = *last;
    address_ = end - size;
    for (int32_t i = 0; i < looks; i++) {
        if (!isEmpty()) {
            log("room: ", Hex{address_}, " is in use");
            return false;
        }
        usleep(pause);
    }
    return true;
}

bool Room::fill(const MachineCode &routine) const {
    return routine.size() <= requestPlace && writeDirectly(game_.process, address_, routine) &&
           protect(PROT_READ | PROT_WRITE | PROT_EXEC);
}

bool Room::clear() const {
    constexpr std::array<uint8_t, size> zeros = {};
    const bool isProtected = protect(PROT_READ | PROT_WRITE);
    return (isEmpty() || writeDirectly(game_.process, address_, zeros)) && isEmpty() && isProtected;
}

bool Room::isEmpty() const {
    const auto bytes = game_.process.read<std::array<uint8_t, size>>(address_);
    return bytes && std::ranges::all_of(*bytes, [](uint8_t byte) { return byte == 0; });
}

/* This is for the whole entry of the system's list. */
bool Room::protect(int32_t protection) const {
    const pid_t id = game_.process.id();
    return kernel_mprotect(id, address_, size, protection) == 0 &&
           isOwnEntry(id, mapping_.start, mapping_.end - mapping_.start, protection);
}

Errand runInGame(const Game &game, Room &room, uint64_t padSlot, uint64_t padRoutine, const MachineCode &routine) {
    log("memory: about to put a routine of ", routine.size(), " bytes at ", Hex{room.address()});
    if (!room.fill(routine)) {
        log("memory: the routine could not be placed");
        return {.request = {}, .isRoomClean = room.clear()};
    }
    log("memory: about to let the game run it");
    const bool isHooked = replaceDirectly(game.process, padSlot, padRoutine, room.address());
    const MemoryRequest request = isHooked ? waitForMemory(game, room) : MemoryRequest{};
    const bool isUnhooked = resetSlot(game.process, padSlot, room.address(), padRoutine);
    if (game.process.isGone()) {
        log("memory: the game ended at stage ", request.stage);
        return {.request = {}, .isRoomClean = false};
    }
    const bool isLeft = isUnhooked && waitUntilLeft(room);
    const Errand errand = {.request = room.request().value_or(request), /* it may have come late */
                           .isRoomClean = isLeft && room.clear()};
    const MemoryRequest &last = errand.request;
    log("memory: hooked ", isHooked ? "yes" : "NO", ", stage ", last.stage, ", region ", Hex{last.region}, ", result ", last.protectResult,
        ", unhooked ", isUnhooked ? "yes" : "NO", ", left ", isLeft ? "yes" : "NO", ", room clean ", errand.isRoomClean ? "yes" : "NO");
    return errand;
}

} // namespace ol::loader

#endif
