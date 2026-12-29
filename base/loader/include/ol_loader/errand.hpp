#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "ol_loader/game.hpp"
#include "ol_loader/stub.hpp"
#include "ol_loader/system_memory.hpp"

/* Lets a thread of the game run a small routine once, for what only the game itself may ask the system. */

namespace ol::loader {

/* Changes a slot back while it leads to `ours`. Returns whether it does not lead there any more. */
bool resetSlot(const Process &process, uint64_t slot, uint64_t ours, uint64_t routine);

/* The unused end of the game's data, which holds a small routine for a moment. */
class Room {
  public:
    static constexpr size_t size = 0x100;
    static constexpr size_t requestPlace = size - 0x20;
    static_assert(requestPlace + sizeof(MemoryRequest) <= size);

    explicit Room(const Game &game) : game_(game) {}

    /* Looks for two seconds whether the room is there and unused. */
    [[nodiscard]] bool find();

    /* Nothing leads to the routine yet. */
    [[nodiscard]] bool fill(const MachineCode &routine) const;

    /* As it was before. */
    [[nodiscard]] bool clear() const;

    [[nodiscard]] uint64_t address() const { return address_; }
    [[nodiscard]] uint64_t requestAddress() const { return address_ + requestPlace; }
    [[nodiscard]] std::optional<MemoryRequest> request() const { return game_.process.read<MemoryRequest>(requestAddress()); }

  private:
    [[nodiscard]] bool isEmpty() const;
    [[nodiscard]] bool protect(int32_t protection) const;

    const Game &game_;
    Mapping mapping_ = {};
    uint64_t address_ = 0;
};

/* How it went. */
struct Errand {
    MemoryRequest request; /* what the routine left */
    bool isRoomClean = true;
};

/* Puts the routine into the room, points the controller slot at it until it is done, and takes everything back. */
Errand runInGame(const Game &game, Room &room, uint64_t padSlot, uint64_t padRoutine, const MachineCode &routine);

} // namespace ol::loader
