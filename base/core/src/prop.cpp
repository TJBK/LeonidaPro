#include "ol/prop.hpp"

#include "ol/nearby.hpp"
#include "core/spawn.hpp"
#include "ol/entity.hpp"
#include "ol/game.hpp"
#include "ol/memory.hpp"
#include "ol/log.hpp"
#include "ol/text.hpp"
#include "ol/script.hpp"

namespace ol {

namespace {

constexpr uint32_t waitFrames = 300;
constexpr float samePlace = 3.0F; /* metres */

struct PropOptions {
    uint8_t unknown1[0x10];
    float right[4];
    float forward[4];
    float up[4];
    float position[4];
    uint8_t unknown2; /* 2 */
    uint8_t unknown3[3];
    uint32_t unknown4[3]; /* 0x3fffff, -1, 0x3fffff */
    uint64_t model;
    uint64_t unknown5; /* 0x1ffff */
    uint32_t origin;   /* 5 */
    uint32_t unknown6;
    float unknown7; /* 1 */
    uint32_t number;
    uint8_t unknown8[8];
    uint64_t unknown9[3]; /* -1, -1, 0xdffffffff */
    uint8_t unknown10;
    uint8_t unknown11[2]; /* 0x21, 8 */
    uint8_t unknown12[0x15];
    uint16_t unknown13; /* 1 */
    uint8_t unknown14[6];
    uint8_t extras[0x10];
};

static_assert(offsetof(PropOptions, position) == 0x40, "prop options must match the game ABI");
static_assert(offsetof(PropOptions, unknown4) == 0x54, "prop options must match the game ABI");
static_assert(offsetof(PropOptions, model) == 0x60, "prop options must match the game ABI");
static_assert(offsetof(PropOptions, number) == 0x7c, "prop options must match the game ABI");
static_assert(offsetof(PropOptions, unknown9) == 0x88, "prop options must match the game ABI");
static_assert(offsetof(PropOptions, unknown11) == 0xa1, "prop options must match the game ABI");
static_assert(offsetof(PropOptions, unknown13) == 0xb8, "prop options must match the game ABI");
static_assert(offsetof(PropOptions, extras) == 0xc0, "prop options must match the game ABI");

struct UnusedOptions {
    uint64_t zero[16];
}; /* passed by value */

using CreateProp = int32_t(uintptr_t queue, const PropOptions *options, const void *, const void *extras, void *result,
                           UnusedOptions unused);

bool isQueueFull(uintptr_t queue) {
    return memory::read<uint32_t>(queue + 0x18) == memory::read<uint32_t>(queue + 0x1c);
}

uintptr_t archetypeOf(uintptr_t object) {
    return object ? memory::readPointer(object + values::entityArchetype.get()) : 0;
}

/* Makes one object at a time. The game does not say which one it made, so this looks for a new one of the same model
 * at the same place. */
class PropSpawner {
  public:
    bool start(const PropRequest &request, PropReady ready) {
        if (step_ != Step::Idle) {
            return false;
        }
        request_ = request;
        const float length = request.forward.horizontalLength();
        request_.forward = {.x = 0.0F, .y = 1.0F};
        if (length > 0.0F) {
            request_.forward = {.x = request.forward.x / length, .y = request.forward.y / length};
        }
        ready_ = ready;
        step_ = Step::LoadingModel;
        started_ = pacedFrames();
        requestModel(request.model);
        return true;
    }

    void update() {
        if (step_ == Step::Idle) {
            return;
        }
        if (pacedFrames() - started_ > waitFrames) {
            reportFailure();
            finish({});
        } else if (step_ == Step::LoadingModel && isModelLoaded(request_.model)) {
            if (create()) {
                step_ = Step::WaitingForObject;
            }
        } else if (step_ == Step::WaitingForObject) {
            if (const Entity prop = findNew(); prop.handle()) {
                finish(prop);
            }
        }
    }

    void reset() { step_ = Step::Idle; }

    void stop() {
        if (step_ != Step::Idle) {
            releaseModel(request_.model);
            step_ = Step::Idle;
        }
    }

  private:
    enum class Step : uint8_t { Idle, LoadingModel, WaitingForObject };

    void finish(const Entity &prop) {
        releaseModel(request_.model);
        step_ = Step::Idle;
        rememberMade(prop);
        ready_(prop);
    }

    void reportFailure() const {
        char text[96];
        TextWriter out(text);
        out.append(step_ == Step::LoadingModel ? "object: its model did not load: " : "object: made, but not found: ");
        for (int32_t shift = 60; shift >= 0; shift -= 4) {
            const char digit[] = {"0123456789abcdef"[(request_.model >> shift) & 0xfU], '\0'};
            out.append(digit);
        }
        log(text);
    }

    /* Whether an object has the model and place of the request. */
    [[nodiscard]] bool isAlike(uintptr_t object) const {
        return modelOf(object) == request_.model &&
               objectPosition(object).distanceSquared(request_.position) < samePlace * samePlace;
    }

    [[nodiscard]] bool wasThere(uint32_t id) const {
        // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
        for (const uint32_t known : before_) {
            if (known == id) {
                return true;
            }
        }
        return false;
    }

    void rememberAlike() {
        for (const uintptr_t object : EntityList(EntityKind::Object)) {
            if (isAlike(object)) {
                before_[nextBefore_] = numberOf(object);
                nextBefore_ = (nextBefore_ + 1) % count(before_);
            }
        }
    }

    [[nodiscard]] Entity findNew() const {
        for (const uintptr_t object : EntityList(EntityKind::Object)) {
            if (isAlike(object) && !wasThere(numberOf(object))) {
                return Entity::of(object);
            }
        }
        return {};
    }

    /* Returns false when the game's queue is full. */
    bool create();

    Step step_ = Step::Idle;
    uint32_t started_ = 0;
    PropRequest request_ = {};
    PropReady ready_ = nullptr;
    uint32_t before_[16] = {}; /* objects like it that were there before */
    int32_t nextBefore_ = 0;
};

bool PropSpawner::create() {
    alignas(32) static PropOptions options;
    alignas(32) static uint8_t result[0x20];
    auto *const make = addresses::objectCreate.function<CreateProp>();
    auto *const nextNumber = addresses::objectNumber.function<void(uint32_t *number)>();
    const uintptr_t queue = memory::readPointer(addresses::objectQueue.get());
    if (!make || !nextNumber || !queue || isQueueFull(queue)) {
        return false;
    }
    const ScriptScope script; /* the game may drop an object that is no script's */
    rememberAlike();
    const Vec3 &position = request_.position;
    const Vec3 ahead = request_.forward;
    const Vec3 up = {.z = 1.0F};
    const Vec3 forward = request_.lying ? up : ahead;
    const Vec3 top = request_.lying ? ahead : up;
    const float side = request_.lying ? -1.0F : 1.0F;
    options = {
        .right = {ahead.y * side, -ahead.x * side},
        .forward = {forward.x, forward.y, forward.z},
        .up = {top.x, top.y, top.z},
        .position = {position.x, position.y, position.z, position.x},
        .unknown2 = 2,
        .unknown4 = {0x3fffff, 0xffffffff, 0x3fffff},
        .model = request_.model,
        .unknown5 = 0x1ffff,
        .origin = 5,
        .unknown7 = 1.0F,
        .unknown9 = {UINT64_MAX, UINT64_MAX, 0xdffffffff},
        .unknown11 = {0x21, 8},
        .unknown13 = 1,
    };
    nextNumber(&options.number);
    __builtin_memset(result, 0, sizeof result);
    const int32_t answer = make(queue, &options, nullptr, options.extras, result, {});
    char text[80];
    TextWriter(text).append("object: asked for by script ", static_cast<int32_t>(options.number), ", answer ", answer);
    log(text);
    return answer >= 0;
}

PropSpawner spawner;

Vec3 readCorner(uintptr_t address) {
    Vec3 corner = memory::read<Vec3>(address);
    corner.w = 0.0F;
    return corner;
}

} // namespace

bool requestProp(const PropRequest &request, PropReady ready) {
    return spawner.start(request, ready);
}

void updatePropSpawning() {
    spawner.update();
}

void resetPropSpawning() {
    spawner.reset();
}

void stopPropSpawning() {
    spawner.stop();
}

Bounds propBounds(const Entity &prop) {
    const uintptr_t archetype = archetypeOf(prop.object());
    if (!archetype) {
        return {};
    }
    return {.min = readCorner(archetype + 0x30), .max = readCorner(archetype + 0x40)};
}

} // namespace ol
