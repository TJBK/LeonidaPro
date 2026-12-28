#pragma once

#include "ol/types.hpp"

namespace ol {

/* Where the memory of the running thread's own variables ends. The tests put another function here. */
extern uintptr_t (*threadEnd)();

/* Forgets where the game keeps the running script. */
void resetScriptSlot();

} // namespace ol
