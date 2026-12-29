#pragma once

/* Draws the published view inside the game's HUD movie, on the render thread. */

namespace ol {

void resetRendering();
void renderMenu(const void *holder);

/* Whether the menu can be shown right now: the HUD is rendering and the menu images are loaded. */
bool isRenderReady();

/* Takes the menu out of the HUD, which stays, for good. This happens the next time that the game draws it. */
void leaveHud();
bool hasLeftHud();
bool isStillInHud(); /* it could not take everything out. Known once it has left */

} // namespace ol
