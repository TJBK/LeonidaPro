#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "camera/camera.hpp"

#include "ol/ol.hpp"

#include <cstring>

using namespace ol;

/* --- Player Camera --------------------------------------------------------------------------- */

namespace {

using FirstPersonSet = test::Recorded<menu::natives::firstPersonSet>;
using FirstPersonOn = test::Recorded<menu::natives::firstPersonOn>;
using GameCameraShown = test::Recorded<menu::natives::gameCameraShown>;
using PedVehicle = test::Recorded<natives::pedVehicle>;
using Entities = test::FakeEntities<4>;

/* The camera of the game, which looks north and is widened by the menu. */
struct FakeCamera {
    using Finish = void(void *camera);

    static constexpr size_t viewField = 0x20;
    static constexpr float normalField = 50.0F;

    const void *functions;
    alignas(16) uint8_t unknown[viewField - 16];
    Vec3 right, forward, up, position;
    float unknown2[4];
    float fieldOfView;

    static void finish(void *camera) {
        auto &self = *static_cast<FakeCamera *>(camera);
        self.forward = {.y = 1.0F};
        constexpr int16_t square[] = {-187, 140}; /* of 32 metres, and the rest */
        self.position = {.x = 5.0F, .y = 5.0F, .z = 5.0F};
        std::memcpy(&self.position.w, square, sizeof square);
        self.fieldOfView = normalField;
    }

    /* Where it is in the world, as the game reads it. */
    [[nodiscard]] Vec3 place() const {
        int16_t square[2];
        std::memcpy(square, &position.w, sizeof square);
        return {.x = position.x + (32.0F * square[0]), .y = position.y + (32.0F * square[1]), .z = position.z};
    }

    /* As the game does in each frame. */
    void update() { static_cast<Finish *const *>(functions)[14](this); }

    [[nodiscard]] bool isNormal() const { return functions == normalTable + 2; }

    static inline Finish *normalTable[26];

    static FakeCamera &use() {
        static FakeCamera camera;
        static const FakeCamera *pointer = &camera;
        normalTable[2 + 14] = finish;
        camera.functions = normalTable + 2;
        test::put(menu::addresses::gameCamera, &pointer);
        test::put(menu::addresses::gameCameraClass, normalTable + 2);
        test::put(menu::values::gameCameraView, viewField);
        FirstPersonSet::use();
        FirstPersonOn::use();
        GameCameraShown::use();
        GameCameraShown::result = 1;
        PedVehicle::use();
        Entities::use(EntityKind::Vehicle);
        return camera;
    }
};

} // namespace

TEST(widensTheView) {
    test::start("field_of_view=150");
    FakeCamera &camera = FakeCamera::use();
    test::frame();
    CHECK(!camera.isNormal());
    camera.update();
    CHECK_EQUAL(camera.fieldOfView, 75.0F);
    CHECK_EQUAL(camera.position.y, 5.0F);
}

TEST(givesTheCameraBack) {
    test::start("field_of_view=150");
    FakeCamera &camera = FakeCamera::use();
    test::openMenu();
    CHECK(test::choose("Camera"));
    CHECK(test::choose("Field of view and first person"));
    CHECK(!camera.isNormal());
    CHECK(test::choose("Reset field of view"));
    test::frame();
    CHECK(camera.isNormal());
}

TEST(movesBackOnlyBehindVehicles) {
    test::start("driving_view=2");
    FakeCamera &camera = FakeCamera::use();
    test::frame();
    CHECK(camera.isNormal());

    PedVehicle::result = Entities::handle(0).lo;
    test::frame();
    for (int32_t i = 0; i < 200; i++) {
        camera.update();
    }
    CHECK(camera.position.y < 2.1F && camera.position.y > 1.9F);
    CHECK(camera.position.z > 5.4F);

    FirstPersonOn::result = 1;
    test::frame();
    CHECK(camera.isNormal());
}

TEST(staysInFirstPersonOnFoot) {
    constexpr int32_t enough = 20;
    test::start("first_person_on_foot=1");
    FakeCamera::use();
    test::frames(enough);
    CHECK(FirstPersonSet::count > 0);
    CHECK_EQUAL(FirstPersonSet::args[0].u, 1);

    FirstPersonOn::result = 1;
    FirstPersonSet::count = 0;
    test::frames(enough);
    CHECK_EQUAL(FirstPersonSet::count, 0);

    PedVehicle::result = Entities::handle(0).lo; /* where it was not asked for */
    test::frames(enough);
    CHECK_EQUAL(FirstPersonSet::args[0].u, 0);

    FirstPersonOn::result = 0;
    test::frames(enough);
    FirstPersonOn::result = 1; /* the player's own choice */
    FirstPersonSet::count = 0;
    test::frames(enough);
    CHECK_EQUAL(FirstPersonSet::count, 0);
}

/* --- Free, top-down and orbit camera --------------------------------------------------------- */

namespace {

using Focus = test::Recorded<natives::sceneFocus>;
using NoFocus = test::Recorded<natives::focusClear>;
using Freeze = test::Recorded<natives::entityFreeze>;

Vec3 looksAt;

FakeCamera *shownBy;

/* As the game does it: the menu first, then the camera. */
void play(int32_t frames = 1) {
    for (int32_t i = 0; i < frames; i++) {
        test::frame();
        shownBy->update();
    }
}

bool isNear(const Vec3 &a, const Vec3 &b) { return a.distance(b) < 0.05F; }

void openViews() {
    looksAt = {.y = 1.0F};
    test::start();
    shownBy = &FakeCamera::use();
    Focus::use();
    NoFocus::use();
    Freeze::use();
    test::put(addresses::cameraForward, &looksAt);
    test::put(
        natives::cameraPosition,
        +[](NativeContext *context) { std::memcpy(context->result, &fake::playerPosition, sizeof(Vec3)); });
    test::putRest(needs<Player::teleportNeeds, rayNeeds>);
    test::openMenu();
    CHECK(test::choose("Camera"));
    CHECK(test::choose("Free, top-down and orbit camera"));
}

} // namespace

TEST(theFreeCameraStartsAndGivesEverythingBack) {
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    CHECK(!shownBy->isNormal());
    CHECK(isNear(shownBy->place(), fake::playerPosition));
    CHECK(isNear(shownBy->forward, {.y = 1.0F}));
    CHECK(isNear(shownBy->up, {.z = 1.0F}));
    CHECK_EQUAL(shownBy->fieldOfView, FakeCamera::normalField);
    CHECK_EQUAL(Freeze::args[2].u, 1);
    CHECK(Focus::count > 0);

    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    CHECK(shownBy->isNormal());
    CHECK_EQUAL(shownBy->position.x, 5.0F);
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK_EQUAL(NoFocus::count, 1);
}

TEST(looksDownFromAbove) {
    openViews();
    CHECK(test::choose("Top-down cam"));
    play(200);
    CHECK(!shownBy->isNormal());
    CHECK(isNear(shownBy->place(), fake::playerPosition + Vec3{.z = 30.0F}));
    CHECK(shownBy->forward.z < -0.99F);
    CHECK(shownBy->up.y > 0.99F);
    CHECK(isNear(shownBy->right, {.x = 1.0F}));
}

TEST(circlesAroundThePlayer) {
    openViews();
    CHECK(test::choose("Orbit cam (360)"));
    for (int32_t i = 0; i < 100; i++) {
        test::game.clock += 33'333;
        play();
        const Vec3 way = fake::playerPosition + Vec3{.z = 0.5F} - shownBy->place();
        CHECK(isNear(shownBy->forward, way.normalized()));
        CHECK(shownBy->up.z > 0.9F);
        const Vec3 &r = shownBy->right;
        const Vec3 &f = shownBy->forward;
        const Vec3 up = {.x = (r.y * f.z) - (r.z * f.y), .y = (r.z * f.x) - (r.x * f.z), .z = (r.x * f.y) - (r.y * f.x)};
        CHECK(isNear(shownBy->up, up));
    }
}

TEST(onlyOneViewIsOnAtATime) {
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    CHECK(test::choose("Top-down cam"));
    play();
    CHECK(shownBy->forward.z < -0.99F);
    CHECK_EQUAL(Freeze::args[2].u, 0); /* the player can walk below it */
    resetCamera();
    play();
    CHECK(shownBy->isNormal());
}

TEST(turningEverythingOffAlsoEndsTheViews) {
    openViews();
    CHECK(test::choose("Orbit cam (360)"));
    play();
    test::press(test::openCombo);
    test::openMenu();
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::openMenu();
    CHECK(test::choose("Turn everything off"));
    play();
    CHECK(shownBy->isNormal());
}

TEST(saysWhenTheGameShowsAnotherCamera) {
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    test::frames(100);
    CHECK(shownBy->isNormal());
    CHECK_EQUAL(Freeze::args[2].u, 0);
    CHECK(test::game.help.find("does not use its normal camera") != std::string::npos);
}

TEST(aLoadingScreenEndsTheFreeCamera) {
    openViews();
    CHECK(test::choose("Free cam (Square: land there)"));
    play();
    CHECK(!shownBy->isNormal());
    test::game.loading = 1;
    play(3);
    CHECK_EQUAL(shownBy->position.x, 5.0F); /* the game's own picture */
    test::game.loading = 0;
    play(60);
    CHECK(shownBy->isNormal());
    CHECK_EQUAL(Freeze::args[2].u, 0);
}
