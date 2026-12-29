#pragma once

#include "ol/types.hpp"

/* How the core lets go of the game when the loader asks for it, so that another version can take its place. Its memory
 * goes back to the system after that, so nothing in the game may lead to it any more. */

namespace ol {

/* For a new start of the core. */
void resetLeaving();

bool isLeaving();

/* Whether the loader asked. From then on there is no way back. */
bool agreeToLeave();

/* Turns off what the player turned on. Their settings must be saved before. */
void startLeaving();

/* Once per frame. Returns whether everything is undone. */
bool continueLeaving();

/* The last thing that the core does. */
void tellGone();

/* Whether this is in the memory that goes. */
bool isOwnMemory(uintptr_t address);

/* Before `size` bytes at a place in the game change. Keeps in mind what was there when they lead to the core. */
void noteWrite(uintptr_t place, const void *data, size_t size);

} // namespace ol
