#pragma once

#include "ol/ol.hpp"

/* Things that keep happening around the player. They are not saved. */

extern const ol::Page toysPage;

namespace toys {

/* Call every frame of play. */
void update(bool isPaused);

/* For everything that ends the chaos. */
void stop();

} // namespace toys
