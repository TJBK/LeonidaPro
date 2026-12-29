#pragma once

#include "ol/ol.hpp"

/* Hulk, a forcefield, and walking under water. Most of it comes from OpenLeonidaMenu (MIT). */

extern const ol::Page powersPage;
extern const ol::Feature powersFeature;

namespace powers {

/* Nothing hurts the player while it is on: see player.cpp, which has the one switch for that. */
extern bool hulk;

/* How high the jumps of Hulk go, in metres. */
extern float leapHeight;

/* Call every frame while the player is on foot, alive and not flying. */
void update(const ol::Player &player);

/* Everything off, and given back in the next frame. */
void stop();

} // namespace powers
