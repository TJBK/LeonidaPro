#pragma once

#include "ol/ol.hpp"

/* The full-screen effects of the game. Only the strength is saved. */
extern const ol::Page screenEffectsPage;
extern const ol::Feature screenEffectsFeature;

/* It goes away in the next frame of play. */
void stopScreenEffect();
