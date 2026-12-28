#pragma once

#include "ol/types.hpp"

namespace ol {

/* Sees whether something solid is where a person is to stand, such as the box that a pin is for, and finds a spot in
 * front of it on the same floor. From inside, a ray does not meet the thing, but from outside it does. */
class FreeSpot {
  public:
    enum class State : uint8_t { Looking, Free, Beside, Nowhere };

    /* `feet` is on the floor. With `isOutside`, for something on the outer wall of a building: only a spot under the
     * sky is good, if there is one. */
    void start(const Vec3 &feet, bool isOutside);

    /* Looks a few ways. Call it once per frame until it is not Looking any more. */
    State update();

    /* On the floor, once it is Beside. */
    [[nodiscard]] const Vec3 &spot() const { return spot_; }

  private:
    [[nodiscard]] bool isSolid(float distance, float height, bool &isKnown) const;
    bool choose(float distance);
    [[nodiscard]] bool isGood(const Vec3 &place, const Vec3 &way, float &gap, float &floor) const;

    Vec3 feet_;
    Vec3 spot_;
    int32_t round_ = 0;
    float height_ = 0.0F; /* where the thing was met, above the feet */
    bool isInside_ = false;   /* of something solid */
    bool isLooking_ = false;  /* for another spot */
    bool needsSky_ = false;
    int32_t room_ = 0;
};

} // namespace ol
