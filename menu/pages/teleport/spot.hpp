#pragma once

#include "ol/ol.hpp"

/* A place in the list, in 8 bytes instead of 12: whole centimetres, as the list has them. One without a height, which is
 * at -100000 or whole thousands below it, has the number of thousands in its place. */
class Spot {
  public:
    explicit(false) consteval Spot(float x, float y, float z)
        : x_(centimetres(x)), y_(centimetres(y)), z_(z <= noHeight ? lowest - thousands(z) : centimetres(z)) {
        const ol::Vec3 kept = position();
        if (kept.x != x || kept.y != y || kept.z != z) {
            doesNotFit();
        }
    }

    [[nodiscard]] constexpr ol::Vec3 position() const {
        return {.x = metres(x_), .y = metres(y_), .z = z_ <= lowest ? noHeight - (1000.0F * static_cast<float>(lowest - z_)) : metres(z_)};
    }

  private:
    static constexpr float noHeight = -100000.0F;
    static constexpr int32_t lowest = -1000000; /* 10 km down, and more of them for the floors */

    static void doesNotFit(); /* not constexpr, so that such a place does not build */

    static consteval int32_t centimetres(float value) {
        return static_cast<int32_t>((static_cast<double>(value) * 100.0) + (value < 0.0F ? -0.5 : 0.5));
    }
    static consteval int32_t thousands(float z) { return static_cast<int32_t>((noHeight - z) / 1000.0F); }

    /* A division gives the same float as the number in the list, and a multiplication by 0.01F would not. */
    static constexpr float metres(int32_t value) { return static_cast<float>(value) / 100.0F; }

    int64_t x_ : 22;
    int64_t y_ : 21;
    int64_t z_ : 21;
};

static_assert(sizeof(Spot) == 8);
