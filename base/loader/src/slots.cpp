#include <array>

#include "ol_loader/game.hpp"
#include "ol_loader/verify.hpp"

namespace ol::loader {

bool isExpectedIn(const Game &game, uint64_t slotValue, AddressId routine) {
    return slotValue == game.address(routine) || (slotValue != 0 && !isInImage(game.base, slotValue));
}

bool hasMenu(const Game &game) {
    const auto valueOf = [&game](AddressId slot) { return game.process.readPointer(game.address(slot)); };
    const std::array<uint64_t, 3> values = {valueOf(addresses::padSlot), valueOf(addresses::acquireSlot),
                                            valueOf(addresses::imageSlot)};
    return areFromOneMenu(game.base, values);
}

} // namespace ol::loader
