#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ol_loader/builds.hpp"
#include "ol_loader/process.hpp"

namespace ol::loader {

/* The running game and what is known about its version. */
struct Game {
    Process process;
    std::string title;
    const Build *build = nullptr;
    uint64_t base = 0;
    std::vector<uint64_t> natives; /* live addresses by OffsetId::index, from settleNatives; 0 for the others */

    [[nodiscard]] uint64_t address(AddressId id) const { return build->entry(id.index, base); }
    [[nodiscard]] uint64_t value(ValueId id) const { return build->entry(id.index, base); }
};

enum class GameState : uint8_t {
    Ready,
    Missing,
    NotReady,    /* still loading, or changed by another tool */
    HasMenu,     /* a menu is in it already */
    Unsupported, /* no offsets for this version */
};

struct GameCheck {
    GameState state = GameState::Missing;
    Game game;
    std::string version; /* what the console says, which a patch can change */
    std::string detail;  /* what was found, for the log */
};

/* Finds the game, recognizes its version by the pointers in its data, and checks that the offsets fit. Without a version
 * that is known for sure, `build` is nullptr. Only reads. */
GameCheck checkGame();

/* Whether a slot holds the routine of the game, or one of a backport or another tool, which the menu then calls instead. */
bool isExpectedIn(const Game &game, uint64_t slotValue, AddressId routine);

/* Whether the slots that the menu needs lead to a menu already. A second one would run at the same time. */
bool hasMenu(const Game &game);

/* Decides where the natives of the menu are. Those that the files have no address for, or a wrong one, are looked for in
 * the game's code by their uid. What cannot be found for sure stays unknown, and its items are grey. Only reads. */
void settleNatives(Game &game);

/* Logs the natives that are not where the offsets say. */
void logMismatches(const Game &game);

} // namespace ol::loader
