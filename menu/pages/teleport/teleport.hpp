#pragma once

#include "ol/ol.hpp"

extern const ol::Page teleportPage;
extern const ol::Feature teleportFeature;

/* Ends the collecting and the phone scans, and takes the mark off the map. */
void stopTeleportHelpers();

/* Goes to one place of the lists, by its id. */
void goToPlace(uint64_t id);

/* Where the waypoint is, without a height. Ask only when one is set. Returns false when the game does not say. */
bool readWaypoint(ol::Vec3 &out);
