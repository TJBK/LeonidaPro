#pragma once

#include "ol/ol.hpp"

/* The text on the license plate of the player's vehicle. */
extern const ol::Page platePage;
extern const ol::Feature plateFeature;

/* Up to eight letters, digits and spaces, in the middle of the plate. Returns false for a vehicle without one. */
bool writePlate(const ol::Vehicle &vehicle, const char *text);
