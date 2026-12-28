#pragma once

#include "ol/ol.hpp"

/* One heading of the map legend, with its lists. */
struct PlaceSection {
    const char *name = "";
    uint32_t icon = 0;
    ol::List<const ol::CatalogGroup> groups;
};

extern const ol::List<const PlaceSection> placeSections;

/* Pieces of the longest lists, such as one district each. A list with parts has nothing outside of them, and they stand
 * one after the other. Everything but the pages works with the whole list. */
extern const ol::List<const ol::CatalogGroup> placeParts;

/* Which floor its description names, for a place without a height. Water: at sea, with nothing to stand on.
 * Beside: only roughly known, so the menu goes next to it and marks it on the map. */
enum class PlaceFloor : uint8_t { Street, Roof, Second, Third, Top, Below, Water, Beside };
PlaceFloor floorOf(const ol::CatalogEntry &entry);

/* Where an entry of these groups is. Some have no height: theirs is far below the world. */
ol::Vec3 spotOf(const ol::CatalogEntry &entry);
