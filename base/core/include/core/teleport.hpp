#pragma once

/* The work behind Player::teleport, which takes some frames. */

namespace ol {

void resetTeleport();

/* Puts the player back where they came from, if one is under way. */
void stopTeleport();

/* Call once per game frame while the player can play. */
void updateTeleport();

} // namespace ol
