#pragma once

#include "core/atomic.hpp"
#include "ol/menu.hpp"
#include "ol/text.hpp"

/* What is on the quick wheel, drawn on the render thread. */

namespace ol {

inline constexpr int32_t mostSlices = 8;

enum class WheelMode : uint8_t {
    Closed,
    Open,      /* to use a row */
    Arranging, /* to move rows and take them off */
    Replacing, /* it is full, and one row makes room for another */
};

/* The rows stay in place and as they are while the wheel is on the screen. Only their order changes. */
struct WheelView {
    Atomic<WheelMode> mode;
    Atomic<int32_t> chosen; /* a slice, or -1 */
    Atomic<int32_t> size;   /* the slices, clockwise with the first one in the middle at the top */
    Atomic<const Item *> slices[mostSlices];
    Atomic<const Item *> added;   /* the row that needs room, while replacing */
    Atomic<const Item *> changed; /* the row whose new value is shown after closing, or nullptr */
};

extern WheelView wheelView;

/* Writes what can be done with the chosen row, or with none when it is nullptr. It takes up to two lines. */
void writeWheelNotes(TextWriter &first, TextWriter &second, WheelMode mode, const Item *chosen);

/* For the feature. */
void renderWheel();
void forgetWheelObjects();
void takeWheelOutOfHud();

} // namespace ol
