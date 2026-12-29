#pragma once

#include "ol/ol.hpp"

/* What the game says about each of its missions, the way to their start, and doing one of a contact again. */
extern const ol::Page missionsPage;
extern const ol::Feature missionsFeature;

/* A way to a start that has not begun yet. */
void stopWayToMission();
