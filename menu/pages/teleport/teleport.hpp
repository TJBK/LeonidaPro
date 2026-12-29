#pragma once

#include "ol/ol.hpp"

extern const ol::Page teleportPage;
extern const ol::Feature teleportFeature;

/* Ends the collecting and the phone scans, and takes the mark off the map. */
void stopTeleportHelpers();

/* Goes to one place of the lists, by its id. */
void goToPlace(uint64_t id);

/* Next to or on the floor at a place with a known height. Returns false while the player is still on the way. */
bool goToSpot(const ol::Vec3 &spot);

/* The menu has one mark of its own on the map, which moves along. */
void markSpot(const ol::Vec3 &spot);
void unmarkSpot();

/* Where the waypoint is, without a height. Ask only when one is set. Returns false when the game does not say. */
bool readWaypoint(ol::Vec3 &out);
