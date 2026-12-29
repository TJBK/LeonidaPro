#pragma once

#include "ol/ol.hpp"

/* Shows the name of each area when the player gets there. */
extern bool showsAreaNames;

inline constexpr auto areaNamesNeeds =
    ol::listOf<menu::addresses::personAreaPlace, menu::addresses::personAreas, menu::values::areaNames,
               menu::values::areaOnWater, ol::values::entityId, ol::addresses::textFiles>;
