#pragma once

#include "ol/ol.hpp"

/* The people on the street fight. */

namespace crowd {

extern int32_t mood;
extern const char *const moodNames[];

/* Call every frame. While it is paused, everybody goes back to their own life. */
void update(bool isPaused);

/* For everything that ends the chaos. They calm down in the next frame of play. */
void stop();

} // namespace crowd
