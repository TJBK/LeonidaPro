#pragma once

#include "ol/ol.hpp"

/* Test: has the game itself mark things as found, one by one. */
extern const ol::Page unlockPage;
extern const ol::Feature unlockFeature;

/* Ends what is still being unlocked, given or repaired. */
void stopUnlocking();
