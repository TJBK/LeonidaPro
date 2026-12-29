#pragma once

#include "ol/ol.hpp"

/* Zombies that come from all sides. They are not saved. */

extern const ol::Page zombiesPage;

namespace zombies {

/* Call every frame. While it is paused, nobody comes and those who are there go. */
void update(bool isPaused);

/* For everything that ends the chaos. They leave the world in the next frame of play. */
void stop();

/* Whether somebody is one of them. */
bool has(const ol::Person &person);

} // namespace zombies
