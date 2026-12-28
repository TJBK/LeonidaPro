#include "core/free_spot.hpp"

#include "ol/angle.hpp"
#include "ol/motion.hpp"
#include "ol/player.hpp"
#include "ol/ray.hpp"

namespace ol {

namespace {

constexpr int32_t ways = 8;
constexpr float heights[] = {0.5F, 1.1F}; /* above the feet */
constexpr float around[] = {1.6F, 3.2F};  /* metres; the second for something big */
constexpr float distances[] = {1.6F, 2.4F, 3.4F, 5.0F};
constexpr int32_t looks = 4; /* each height from each distance */

Vec3 wayOf(int32_t index) {
    const float angle = fullTurn * static_cast<float>(index) / static_cast<float>(ways);
    return {.x = sin(angle), .y = cos(angle)};
}

bool meets(const Vec3 &from, const Vec3 &to, RayEnd &end) {
    return castRay(from, to, RayKind::Solid, Player::current(), end) && end.hit;
}

/* Nothing above it. */
bool isUnderSky(const Vec3 &place, float floor) {
    constexpr float sky = 1000.0F;
    constexpr float same = 0.5F;
    float height = 0.0F;
    return surfaceBelow({.x = place.x, .y = place.y, .z = sky}, height) && height < floor + same;
}

int32_t roomAt(const Vec3 &place) {
    return areKnown(needs<natives::interiorAt>) ? natives::interiorAt.call<int32_t>(place) : 0;
}

} // namespace

void FreeSpot::start(const Vec3 &feet, bool isOutside) {
    feet_ = feet;
    spot_ = feet;
    round_ = 0;
    isInside_ = false;
    isLooking_ = false;
    needsSky_ = isOutside;
}

FreeSpot::State FreeSpot::update() {
    if (!isLooking_) {
        bool isKnown = true;
        const float height = heights[round_ % 2];
        isInside_ = isSolid(around[round_ / 2], height, isKnown);
        round_++;
        const bool isDone = !isKnown || round_ == looks;
        if (isInside_ || (isKnown && isDone && needsSky_ && !isUnderSky(feet_, feet_.z + 1.0F))) {
            height_ = height;
            room_ = roomAt(feet_ + Vec3{.z = 1.0F});
            round_ = 0;
            isLooking_ = true;
            return State::Looking;
        }
        return isDone ? State::Free : State::Looking;
    }
    if (choose(distances[round_++])) {
        return State::Beside;
    }
    if (round_ < static_cast<int32_t>(sizeof distances / sizeof distances[0])) {
        return State::Looking;
    }
    if (needsSky_ && isInside_) { /* then at least not in the thing */
        needsSky_ = false;
        round_ = 0;
        return State::Looking;
    }
    return State::Nowhere;
}

/* The walls of a narrow room are met from outside too, but also from inside. */
bool FreeSpot::isSolid(float distance, float height, bool &isKnown) const {
    constexpr float skin = 0.3F;
    constexpr int32_t enough = 3; /* of the ways; other things may stand close by */
    const Vec3 middle = feet_ + Vec3{.z = height};
    int32_t solid = 0;
    for (int32_t i = 0; i < ways; i++) {
        const Vec3 outside = middle + (wayOf(i) * distance);
        RayEnd end;
        if (!castRay(outside, middle, RayKind::Solid, Player::current(), end)) {
            isKnown = false;
            return false;
        }
        if (end.hit) {
            solid += !meets(middle, outside, end) || end.position.distance(middle) < skin ? 1 : 0;
        }
    }
    return solid >= enough;
}

/* The pin of something on a wall is nearest to its front. */
bool FreeSpot::choose(float distance) {
    bool isFound = false;
    float best = 0.0F;
    for (int32_t i = 0; i < ways; i++) {
        const Vec3 way = wayOf(i);
        const Vec3 place = feet_ + (way * distance);
        float gap = 0.0F;
        float floor = 0.0F;
        if (isGood(place, way, gap, floor) && (!isFound || gap < best)) {
            isFound = true;
            best = gap;
            spot_ = {.x = place.x, .y = place.y, .z = floor};
        }
    }
    return isFound;
}

/* `gap` is from what is met to the middle. */
bool FreeSpot::isGood(const Vec3 &place, const Vec3 &way, float &gap, float &floor) const {
    constexpr float room = 0.7F;      /* in front of a person */
    constexpr float shoulder = 0.45F; /* to each side */
    constexpr float step = 1.0F;      /* up or down */
    constexpr float inFront = 0.05F;
    const Vec3 up = {.z = height_};
    RayEnd end;
    if (!meets(place + up, feet_ + up, end) || end.position.distance(place + up) < room) {
        return false;
    }
    gap = end.position.distance(feet_ + up);
    constexpr float wall = 1.5F; /* the pin is on it, so more is the other side of the building */
    if (needsSky_ && gap > wall) {
        return false;
    }
    /* Back from there, so that it is not inside of the next thing. */
    if (meets(end.position + (way * inFront), place + (way * shoulder) + up, end)) {
        return false;
    }
    const Vec3 side = Vec3{.x = way.y, .y = -way.x} * shoulder;
    if (meets(place + up, place + side + up, end) || meets(place + up, place - side + up, end)) {
        return false;
    }
    return surfaceBelow(place + Vec3{.z = step + 0.1F}, floor) && __builtin_fabsf(floor - feet_.z) < step &&
           (needsSky_ ? isUnderSky(place, floor) : roomAt(place + Vec3{.z = 1.0F}) == room_);
}

} // namespace ol
