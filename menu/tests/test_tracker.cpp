#include "check.hpp"
#include "fake_car.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "ol/ol.hpp"

/* Trackers, which are parts of a vehicle. */

using namespace ol;

namespace {

constexpr uint32_t engine = 10;
constexpr uint32_t tracker = 20;

void begin(const char *settings = nullptr) {
    test::start(settings);
    FakeCar::use({{.id = engine, .slot = PartSlot::Engine}, {.id = tracker, .slot = static_cast<PartSlot>(textKeyOf("tracker"))}},
                 {engine, tracker});
    test::putRest(needs<menu::natives::vehicleTracker, menu::natives::vehicleSetAlarm>);
    test::openMenu();
    CHECK(test::choose("Vehicles"));
}

} // namespace

TEST(takesTheTrackerOff) {
    begin();
    test::frames(70);
    CHECK(FakeCar::wears(tracker)); /* a car from the street keeps it until asked */
    CHECK(test::choose("Remove the tracker"));
    CHECK_EQUAL(test::game.help, "The tracker is gone.");
    CHECK(!FakeCar::wears(tracker));
    CHECK(FakeCar::wears(engine));
    CHECK(test::choose("Remove the tracker"));
    CHECK_EQUAL(test::game.help, "This vehicle has no tracker.");
}

TEST(alwaysTakesTrackersOff) {
    begin("vehicle_trackers=1\n");
    test::frames(70);
    CHECK(!FakeCar::wears(tracker));
    CHECK(FakeCar::wears(engine));
}

/* The last ones here, as the menu remembers the vehicle that it made. */
namespace {

constexpr uint32_t advanced = textKeyOf("advanced_tracker");

void useCar() {
    constexpr auto slot = static_cast<PartSlot>(textKeyOf("tracker"));
    FakeCar::use({{.id = engine, .slot = PartSlot::Engine}, {.id = tracker, .slot = slot}, {.id = advanced, .slot = slot}},
                 {engine, tracker});
}

void spawnSaved(const char *settings) {
    begin(settings);
    useCar();
    test::putRest(needs<vehicleNeeds>);
    using ModelLoaded = test::Recorded<natives::modelLoaded>;
    ModelLoaded::use();
    ModelLoaded::result = 1;
    test::put(addresses::vehicleCreate, +[](const void * /*options*/, const void * /*extras*/, int32_t *answer) {
        constexpr int32_t queued = 5;
        *answer = queued;
        return 9;
    });
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Spawn saved car"));
    test::frames(5);
    test::FakeEntities<1>::set(0, 0x9c, 4U); /* another one now */
    test::frames(5);
}

} // namespace

TEST(aNewVehicleHasNoTracker) {
    spawnSaved("garage0=00000700000000000a00000k\n"); /* a saved car with both parts */
    CHECK(!FakeCar::wears(tracker));
    CHECK(FakeCar::wears(engine));

    useCar(); /* the game fits it later */
    test::frames(40);
    CHECK(!FakeCar::wears(tracker));
}

TEST(aNewVehicleKeepsTheGamesTracker) {
    spawnSaved("garage0=00000700000000000a00000k\nvehicle_new_tracker=1\nvehicle_trackers=1\n");
    test::frames(70);
    CHECK(FakeCar::wears(tracker));
}

TEST(aNewVehicleGetsTheChosenTracker) {
    spawnSaved("garage0=00000700000000000a00000k\nvehicle_new_tracker=3\nvehicle_trackers=1\n");
    FakeCar::giveLook({engine, advanced});
    test::frames(70);
    CHECK(FakeCar::wears(advanced));
    CHECK(!FakeCar::wears(tracker));
    CHECK(FakeCar::wears(engine));

    test::press(buttons::circle); /* back from the garage */
    CHECK(test::choose("Remove the tracker"));
    test::frames(70);
    CHECK(!FakeCar::wears(advanced)); /* it does not come back */
}

/* It keeps its own when the game never gives the chosen one to the model. */
TEST(aNewVehicleOnlyGetsATrackerThatFitsIt) {
    spawnSaved("garage0=00000700000000000a00000k\nvehicle_new_tracker=3\n");
    test::frames(70);
    CHECK(!FakeCar::wears(advanced));
    CHECK(FakeCar::wears(tracker));
}

TEST(theTrackerSettingLeavesTheLastVehicleAlone) {
    spawnSaved("garage0=00000700000000000a00000k\nvehicle_new_tracker=1\n");
    FakeCar::giveLook({engine, advanced});
    test::press(buttons::circle);
    CHECK(test::select("Tracker on new vehicles"));
    for (int32_t i = 0; i < 5; i++) {
        test::press(buttons::padRight);
        test::frames(70);
        CHECK(FakeCar::wears(tracker));
        CHECK(!FakeCar::wears(advanced));
    }
}

/* The build that had more trackers may have saved one of those. */
TEST(aSavedTrackerThatIsGoneIsNone) {
    spawnSaved("garage0=00000700000000000a00000k\nvehicle_new_tracker=5\n");
    test::frames(70);
    CHECK(!FakeCar::wears(tracker));
}
