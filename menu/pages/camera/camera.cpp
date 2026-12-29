#include "camera/camera.hpp"

using namespace ol;

namespace {

bool freeCam;
bool topDown;
bool orbit;
bool wardrobeCam; /* from the front */
int32_t height;    /* metres */
int32_t distance;  /* metres */
int32_t turnSpeed; /* degrees per second */

/* The camera level, looking up by `pitch` and turned by `yaw`. */
CameraPose turned(const Vec3 &position, float pitch, float yaw) {
    return {
        .right = {.x = cos(yaw), .y = sin(yaw)},
        .forward = {.x = -sin(yaw) * cos(pitch), .y = cos(yaw) * cos(pitch), .z = sin(pitch)},
        .up = {.x = sin(yaw) * sin(pitch), .y = -cos(yaw) * sin(pitch), .z = cos(pitch)},
        .position = position,
    };
}

/* The same, looking at a place that is not straight above or below. */
CameraPose lookingAt(const Vec3 &position, const Vec3 &target) {
    const Vec3 forward = (target - position).normalized();
    const Vec3 flat = forward.horizontal().normalized();
    const float level = forward.dot(flat);
    return {
        .right = {.x = flat.y, .y = -flat.x},
        .forward = forward,
        .up = {.x = -flat.x * forward.z, .y = -flat.y * forward.z, .z = level},
        .position = position,
    };
}

/* Between -1 and 1. */
float tilt(int32_t stick) {
    constexpr int32_t deadZone = 12;
    constexpr float most = 127.0F;
    return stick > deadZone || stick < -deadZone ? static_cast<float>(stick) / most : 0.0F;
}

/* Shows one of the views at a time. */
class ViewChanger {
  public:
    enum class View : uint8_t { None, Free, TopDown, Orbit, Wardrobe };

    void update(View wanted) {
        if (wanted != shown_) {
            close();
            if (wanted != View::None) {
                open(wanted);
            }
        }
        if (shown_ == View::None) {
            return;
        }
        stayAwake();
        if (shown_ == View::Free) {
            fly();
        } else if (shown_ == View::TopDown) {
            hover();
        } else if (shown_ == View::Orbit) {
            circle();
        } else if (shown_ == View::Wardrobe) {
            admire();
        }
        if (shown_ != View::None) {
            checkPicture();
        }
    }

  private:
    /* It starts where the normal camera is. */
    void open(View wanted) {
        const Player player = Player::current();
        const Vec3 forward = cameraForward();
        place_ = cameraPosition();
        pitch_ = 0.0F;
        yaw_ = headingOf(forward.x, forward.y);
        shown_ = wanted;
        frames_ = 0;
        if (wanted == View::Wardrobe) {
            yaw_ = freeSideOf(player);
            zoom_ = 0.0F;
        }
        if (wanted == View::Wardrobe || wanted == View::Free) {
            freeze(player);
        }
    }

    /* The game may be showing another camera than the one that this changes. */
    void checkPicture() {
        constexpr int32_t enough = 90;
        if (frames_ > enough || ++frames_ != enough) {
            return;
        }
        const uint32_t shown = posesShown();
        char text[96];
        TextWriter(text).append("camera: view ", static_cast<int32_t>(shown_), " was drawn ", shown, " times in ", enough);
        log(text);
        if (shown == 0) {
            close();
            stopViews();
            showHelp("The game does not use its normal camera right now. Try again on foot.");
        }
    }

    /* The game shows its own idle camera when nobody touches the controller for half a minute. */
    static void stayAwake() {
        constexpr uint32_t every = 300; /* frames */
        constexpr Stick aBit = {.x = 60};
        constexpr Stick back = {.x = -60};
        const uint32_t frame = frameNumber() % every;
        if (frame < 2) {
            pretendRightStick(frame == 0 ? aBit : back);
        }
    }

    void freeze(const Player &player) {
        player.setFrozen(true);
        frozen_ = player;
    }

    void close() {
        if (shown_ == View::None) {
            return;
        }
        endPose();
        natives::focusClear.call();
        if (frozen_.handle()) {
            frozen_.setFrozen(false);
            frozen_ = {};
        }
        shown_ = View::None;
    }

    void fly() {
        constexpr float speed = 12.0F; /* metres per second */
        constexpr float fast = 6.0F;
        constexpr float turnSpeed = 120.0F * degree; /* per second */
        constexpr float steepest = 85.0F * degree;
        const Input &input = padInput();
        const float turn = turnSpeed * frameSeconds();
        yaw_ = withinTurn(yaw_ - (tilt(input.rightStick.x) * turn));
        pitch_ = clamp(pitch_ - (tilt(input.rightStick.y) * turn), -steepest, steepest);

        const CameraPose now = turned(place_, pitch_, yaw_);
        Vec3 direction = (now.forward * -tilt(input.leftStick.y)) + (now.right * tilt(input.leftStick.x));
        direction.z += input.isHeld(buttons::r1) ? 1.0F : 0.0F;
        direction.z -= input.isHeld(buttons::l1) ? 1.0F : 0.0F;
        place_ += direction * (speed * (input.isHeld(buttons::l3) ? fast : 1.0F) * frameSeconds());

        showPose(turned(place_, pitch_, yaw_));
        /* The world is only loaded around the point the game thinks the player looks from. */
        natives::sceneFocus.call(place_, Vec3{});
        if (input.isPressed(buttons::square)) {
            freeCam = false;
            close();
            Player::teleport(place_);
        }
    }

    /* North is up. */
    static void hover() {
        constexpr float down = -89.0F * degree;
        const Vec3 above = {.z = static_cast<float>(height)};
        showPose(turned(Player::current().position() + above, down, 0.0F));
    }

    void circle() {
        constexpr float above = 1.0F;      /* metres above the middle of the player */
        constexpr float lookHeight = 0.5F; /* the same */
        const auto radius = static_cast<float>(distance);
        yaw_ = withinTurn(yaw_ + (static_cast<float>(turnSpeed) * degree * frameSeconds()));
        const Vec3 offset = {.x = cos(yaw_) * radius, .y = sin(yaw_) * radius, .z = above};
        const Vec3 middle = Player::current().position();
        showPose(lookingAt(middle + offset, middle + Vec3{.z = lookHeight}));
    }

    /* Metres from the middle of the player to a camera on this side, before something is in the way. */
    static float roomBehindCamera(const Player &player, float yaw) {
        constexpr float beforeWall = 0.2F;
        const Vec3 middle = player.position();
        RayEnd end;
        if (!castRay(middle, middle + (sideOf(yaw) * farthest), RayKind::World, player, end) || !end.hit) {
            return farthest;
        }
        return end.position.distance(middle) - beforeWall;
    }

    static Vec3 sideOf(float yaw) { return {.x = -sin(yaw), .y = cos(yaw)}; }

    /* The front of the player, or else the nearest side without a wall. */
    static float freeSideOf(const Player &player) {
        constexpr int32_t sides = 8;
        const Vec3 forward = player.forward();
        const float front = headingOf(forward.x, forward.y);
        for (int32_t i = 0; i < sides; i++) {
            const auto steps = static_cast<float>(i % 2 == 0 ? i / 2 : -(i + 1) / 2);
            const float yaw = withinTurn(front + (steps * (fullTurn / sides)));
            if (roomBehindCamera(player, yaw) >= farthest) {
                return yaw;
            }
        }
        return front;
    }

    /* From the whole body to only the face. */
    void admire() {
        constexpr float faceHeight = 0.65F;          /* metres above the middle of the player */
        constexpr float turnSpeed = 150.0F * degree; /* per second */
        const Input &input = padInput();
        yaw_ = withinTurn(yaw_ + (tilt(input.rightStick.x) * turnSpeed * frameSeconds()));
        zoom_ = clamp(zoom_ - (tilt(input.rightStick.y) * frameSeconds()), 0.0F, 1.0F);

        const Player player = Player::current();
        const float wanted = farthest + ((nearest - farthest) * zoom_);
        const float radius = clamp(roomBehindCamera(player, yaw_), nearest, wanted);
        const float height = faceHeight * zoom_;
        const Vec3 target = player.position() + Vec3{.z = height};
        showPose(lookingAt(target + (sideOf(yaw_) * radius), target));
    }

    static constexpr float farthest = 2.6F; /* metres from the player in the wardrobe */
    static constexpr float nearest = 0.7F;

    Vec3 place_;
    float pitch_ = 0.0F;
    float yaw_ = 0.0F;
    float zoom_ = 0.0F; /* 0 to 1 */
    int32_t frames_ = 0; /* since it opened */
    Player frozen_;
    View shown_ = View::None;
};

ViewChanger views;

ViewChanger::View wantedView() {
    using enum ViewChanger::View;
    if (!Player::current()) {
        return None;
    }
    if (freeCam) {
        return Free;
    }
    if (topDown) {
        return TopDown;
    }
    if (wardrobeCam) {
        return Wardrobe;
    }
    return orbit ? Orbit : None;
}

bool wasInPlay; /* in the last frame */

/* A loading screen ends the views: the place of the free camera is far from where the player is after it. The next
 * frame in play gives back what belongs to the player, as the game may need its focus until then. */
void endAfterLoading() {
    if (!wasInPlay) {
        stopViews();
        endPose();
    }
    wasInPlay = false;
}

void update() {
    wasInPlay = true;
    views.update(wantedView());
}

constexpr IntRange heightRange = {.min = 5, .max = 200, .step = 5, .initial = 30};
constexpr IntRange distanceRange = {.min = 2, .max = 30, .step = 1, .initial = 5};
constexpr IntRange speedRange = {.min = -90, .max = 90, .step = 5, .initial = 30};

constexpr Setting settings[] = {
    {"top_down_height", height, heightRange},
    {"orbit_distance", distance, distanceRange},
    {"orbit_speed", turnSpeed, speedRange},
};

/* Only one of the views is on at a time. */
void chooseView(const Item &item) {
    bool *const all[] = {&freeCam, &topDown, &orbit, &wardrobeCam};
    for (bool *view : all) {
        if (view != &item.toggle()) {
            *view = false;
        }
    }
}

constexpr auto cameraNeeds = listOf<cameraHookNeeds, natives::cameraPosition, addresses::cameraForward>;

constexpr Item items[] = {
    Toggle("Free cam (Square: land there)", freeCam)
        .onChange(chooseView)
        .needs(needs<cameraNeeds, natives::sceneFocus, Player::teleportNeeds>)
        .about("Left stick moves, right stick turns, R1 up, L1 down, L3 fast; you stay."),
    Toggle("Top-down cam", topDown)
        .onChange(chooseView)
        .needs(needs<cameraNeeds>)
        .about("Looks at you from straight above."),
    Number("Top-down height (m)", height, heightRange),
    Toggle("Orbit cam (360)", orbit)
        .onChange(chooseView)
        .needs(needs<cameraNeeds>)
        .about("The camera circles around you."),
    Number("Orbit distance (m)", distance, distanceRange),
    Number("Orbit speed (deg/s)", turnSpeed, speedRange).about("Less than 0 turns the other way."),
    Toggle("Look at yourself (right stick)", wardrobeCam)
        .onChange(chooseView)
        .needs(needs<cameraNeeds, rayNeeds>)
        .about("Shows you from the front. The stick turns the camera and zooms in."),
};

} // namespace

void stopViews() {
    freeCam = topDown = orbit = wardrobeCam = false;
}

const Feature cameraFeature = {.settings = settings, .background = endAfterLoading, .frame = update};

const Page cameraPage = {.title = "Free, top-down and orbit camera", .items = items};
