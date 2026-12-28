#pragma once

#include "ol/types.hpp"

/* Whether the game's memory is really there. The system is asked once per page and frame. Until the check has started,
 * and when the system's answers are not as expected, only the range of an address counts. */

namespace ol {

/* Tries the system's answers and how long they take, and tells the log. Features may read memory after it. */
void startMemoryCheck();

/* The game may give memory back at any time, so what is known only holds for one frame. */
void forgetPages();

void resetMemoryCheck();

} // namespace ol
