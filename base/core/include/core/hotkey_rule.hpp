#pragma once

#include "ol/types.hpp"

namespace ol {

/* The buttons that use a row while others are held. */
struct HotkeyRule {
    uint32_t hold = 0;
    uint32_t used = 0; /* those that have a row */

    /* Whether one of them does so now. Nothing else happens then. */
    [[nodiscard]] constexpr bool isActive(uint32_t held) const {
        return hold != 0 && (held & hold) == hold && (held & used) != 0;
    }
};

} // namespace ol
