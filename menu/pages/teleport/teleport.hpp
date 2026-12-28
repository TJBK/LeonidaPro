#pragma once

#include "ol/ol.hpp"

extern const ol::Page teleportPage;
extern const ol::Feature teleportFeature;

/* Goes to one place of the lists, by its id. */
void goToPlace(uint64_t id);
