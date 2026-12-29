#pragma once

#include "ol/ol.hpp"

/* Nobody minds the player, and nothing they do is a crime. */
extern bool worldIgnores;
extern bool policeIgnores;
extern bool noCrimes;

inline constexpr auto policeIgnoresNeeds = ol::listOf<menu::natives::policeIgnore, menu::natives::crimesIgnore>;
inline constexpr auto worldIgnoresNeeds =
    ol::listOf<policeIgnoresNeeds, ol::Player::wantedNeeds, menu::natives::peopleIgnore, menu::natives::pedIgnoreEvents,
               menu::natives::alarmsClear, menu::natives::alarmsOff, menu::natives::angerOff, ol::nearbyNeeds>;

/* In every frame, also while all of it is off. */
void updateIgnored(const ol::Player &player);
