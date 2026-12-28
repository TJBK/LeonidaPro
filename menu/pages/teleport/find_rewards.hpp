#pragma once

#include "teleport/find_items.hpp"

/* Two kinds of finds need more than the mark. The game counts hoops in statistics of their own, and a watch, hat, mask or
 * pair of glasses only counts as owned when it is in a wardrobe. */

/* Has the statistics agree with the marks, within two seconds. They only ever go up. */
void settleHoops();

bool isHoop(uint32_t record);

/* For a find that was just marked. */
ItemGift giveGarmentOf(uint32_t record);

/* The other one of the two when this find is a piece for them and not for whoever is played now, else nullptr. The game only
 * fills the wardrobe of whoever is played. */
const char *waitsForOther(uint32_t record);

/* Does both for all that counts as found. It takes a while and tells the player how it went. While it runs, this stops
 * it. */
void repairFinds();

void resetFindRepair();

inline constexpr auto hoopNeeds = ol::listOf<menu::natives::statGet, menu::natives::statSet, menu::natives::statSetBool,
                                                 menu::addresses::discoverables>;
inline constexpr auto garmentNeeds = ol::listOf<ol::Inventory::wardrobeNeeds, menu::addresses::discoverables>;
