#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ol_loader/game.hpp"

/* What in the data of the game looks like an address in the memory of the menu. That memory may only be given back when
 * nothing leads to it. The game has many numbers that look like one by chance, such as two small ones side by side. */

namespace ol::loader {

struct Stray {
    uint64_t place;
    uint64_t value;
};

/* All of them in the game's own data, or nothing when it cannot be read. Takes some seconds. */
std::optional<std::vector<Stray>> findStrays(const Game &game, uint64_t region, uint64_t size);

/* Before the menu goes in, all of them are numbers of the game. These places are written down for the way out. */
bool writeStraysBefore(const std::string &folder, const Game &game, uint64_t region, std::span<const Stray> strays);

/* The places, in order. None when they are not of this game and this memory. */
std::vector<uint64_t> readStraysBefore(const std::string &folder, const Game &game, uint64_t region);

/* Whether the game could have got this address from the menu, for one in its code and constants. `before` ends right in
 * front of it, and `at` starts there. Nobody hands out the middle of a text or of a number. */
bool canBeHandedOut(uint64_t address, std::span<const uint8_t> before, std::span<const uint8_t> at);

} // namespace ol::loader
