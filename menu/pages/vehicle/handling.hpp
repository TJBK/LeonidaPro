#pragma once

#include "ol/ol.hpp"

/* How the vehicle that the player drives behaves. The game has these numbers once for all vehicles of a model, so they
 * get their own values back as soon as the player leaves it. */
extern const ol::Page handlingPage;
extern const ol::Feature handlingFeature;

/* At once, and not in the next frame. */
void stopHandling();
