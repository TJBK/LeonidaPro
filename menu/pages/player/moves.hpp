#pragma once

#include "ol/ol.hpp"

extern const ol::Page movesPage;
extern const ol::Feature movesFeature;

namespace moves {

/* Slow motion, for the page of the world. */
extern int32_t slowness;
extern const char *const slowNames[];

/* Call every frame while the player is on foot, alive and not flying. */
void update(const ol::Player &player);

/* Ends slow motion, the jumps in the air and walking through walls, which are not switches among the settings. */
void stop();

} // namespace moves
