#include "check.hpp"
#include "core/host.hpp"
#include "game.hpp"
#include "recorded.hpp"
#include "fake_entities.hpp"

#include "misc/resolution.hpp"
#include "world/density.hpp"

#include "ol/ol.hpp"

#include <string>

using namespace ol;

namespace {

/* Only what the menu looks at. */
struct Upscaler {
    uint64_t functions = 0;
    int32_t kind = 5;
    uint8_t unknown[0x160 - 12] = {};
    float width = 2560.0F;
    float height = 1440.0F;
} upscaler;

void *upscalerPointer;

struct {
    float first;
    float between;
    float second;
} trafficLimits;

struct {
    int32_t others[23];
    int32_t people;
} limitTable;

struct {
    uint8_t unknown[0x20];
    void *table;
} limits;

void *limitsPointer = &limits;

void begin(const char *settings) {
    upscaler = {};
    upscalerPointer = &upscaler;
    test::start(settings);
    test::put(menu::addresses::upscaler, &upscalerPointer);
}

std::string drawn() {
    char text[32];
    TextWriter out(text);
    writeResolution(out);
    return text;
}

} // namespace

TEST(saysHowLargeThePictureIsDrawn) {
    begin("picture_resolution=2");
    CHECK_EQUAL(chosenResolution, 2);
    CHECK_EQUAL(drawn(), "2560 x 1440, 1080p not on yet");
    upscaler.width = 1920.0F;
    upscaler.height = 1080.0F;
    CHECK_EQUAL(drawn(), "1920 x 1080");
    chosenResolution = 0;
    CHECK_EQUAL(drawn(), "1920 x 1080, 1440p not on yet");
    chosenResolution = 1;
    CHECK_EQUAL(drawn(), "1920 x 1080, 1260p not on yet");
    upscaler.width = 2240.0F;
    upscaler.height = 1260.0F;
    CHECK_EQUAL(drawn(), "2240 x 1260");
    chosenResolution = 0;
    upscaler.width = 2560.0F;
    upscaler.height = 1440.0F;
    CHECK_EQUAL(drawn(), "2560 x 1440");
    upscaler.kind = 6; /* a PS5 that is no Pro */
    CHECK_EQUAL(drawn(), "not known");
    upscaler.kind = 5;
    upscaler.width = -1.0F;
    CHECK_EQUAL(drawn(), "not known");
    upscalerPointer = nullptr;
    CHECK_EQUAL(drawn(), "not known");
    test::frames(3);
}

TEST(logsHowLongFramesTake) {
    begin("sixty_fps=1");
    test::game.clock = 1;
    const auto play = [](int32_t pairs) {
        for (int32_t i = 0; i < pairs; i++) {
            test::game.clock += 16'667;
            test::frame();
            test::game.clock += 33'333;
            test::frame();
        }
    };
    const auto linesLike = [](const std::string &part) {
        int32_t found = 0;
        for (const auto &line : host()->shared->logLines) {
            found += std::string(line).find(part) != std::string::npos ? 1 : 0;
        }
        return found;
    };
    play(500); /* 25 seconds */
    CHECK_EQUAL(linesLike("frames: "), 0);
    play(230);
    CHECK_EQUAL(linesLike("frames: 40 FPS; ms <18/21/24/27/30/35/50/more: 50 0 0 0 0 50 0 0 %; 60 on, 1440p, traffic 100, people 100"), 1);
    peoplePercent = 0; /* starts over */
    play(500);
    CHECK_EQUAL(linesLike("frames: "), 1);
    test::game.clock += 20'000'000; /* a pause */
    play(230);
    CHECK_EQUAL(linesLike("frames: 40 FPS"), 2);
    CHECK_EQUAL(linesLike("people 0"), 1);
    peoplePercent = 100;
}

TEST(thinsOutTheStreets) {
    using Traffic = test::Recorded<menu::natives::trafficDensity>;
    using People = test::Recorded<menu::natives::peopleDensity>;
    using StreetPeople = test::Recorded<menu::natives::streetPeopleDensity>;
    using Scenario = test::Recorded<menu::natives::scenarioDensity>;
    trafficLimits = {1.0F, 1.0F, 1.0F};
    limitTable.people = 300;
    limits.table = &limitTable;
    test::start("");
    test::put(menu::addresses::trafficLimits, &trafficLimits);
    test::put(menu::addresses::gameLimits, &limitsPointer);
    Traffic::use();
    People::use();
    StreetPeople::use();
    Scenario::use();
    Traffic::count = 0;
    People::count = 0;
    test::frames(3);
    CHECK_EQUAL(Traffic::count + People::count, 0);
    CHECK_EQUAL(trafficLimits.first, 1.0F);
    CHECK_EQUAL(trafficLimits.second, 1.0F);
    CHECK_EQUAL(trafficLimits.between, 1.0F);
    CHECK_EQUAL(limitTable.people, 300);
    trafficPercent = 50;
    test::frames(2);
    CHECK_EQUAL(Traffic::count, 2);
    CHECK_EQUAL(Traffic::args[0].f, 0.5F);
    CHECK_EQUAL(People::count, 0);
    CHECK_EQUAL(trafficLimits.first, 0.5F);
    CHECK_EQUAL(trafficLimits.second, 0.5F);
    CHECK_EQUAL(trafficLimits.between, 1.0F);
    peoplePercent = 0;
    test::frame();
    CHECK_EQUAL(People::args[0].f, 0.0F);
    CHECK_EQUAL(StreetPeople::args[0].f, 0.0F);
    CHECK_EQUAL(Scenario::args[0].f, 0.0F);
    CHECK_EQUAL(limitTable.people, 5);
    peoplePercent = 50;
    test::frame();
    CHECK_EQUAL(limitTable.people, 150);
    peoplePercent = 100;
    trafficPercent = 100;
    test::frame();
    CHECK_EQUAL(limitTable.people, 300);
    CHECK_EQUAL(trafficLimits.first, 1.0F);
    CHECK_EQUAL(trafficLimits.second, 1.0F);
    CHECK_EQUAL(trafficLimits.between, 1.0F);
    limitTable.people = 5000; /* not what is expected there */
    trafficLimits.first = 7.0F;
    peoplePercent = 50;
    trafficPercent = 50;
    test::frame();
    CHECK_EQUAL(limitTable.people, 5000);
    CHECK_EQUAL(trafficLimits.first, 7.0F);
    limits.table = nullptr;
    test::frame();
}

/* Vehicles of the street go for good, but not the ones of a mission and those right next to the player. */
namespace {

using Cars = test::FakeEntities<40>;
constexpr size_t carNumber = 0x9c;
constexpr size_t carOrigin = 0xa8;
constexpr size_t carPlace = 0x70;
int32_t carsTaken;
int32_t carsOfMission;
int32_t carsNear;

void fillStreet() {
    carsTaken = carsOfMission = carsNear = 0;
    Cars::use(EntityKind::Vehicle);
    test::put(values::entityId, carNumber);
    test::put(values::entityOrigin, carOrigin);
    test::put(values::entityPlace, carPlace);
    test::put(values::entityCell, 0x7c);
    for (int32_t i = 0; i < 40; i++) {
        const uint32_t origin = (i < 10 ? 7U : 2U) << 18U;
        Vec3 place = fake::playerPosition;
        place.x += i >= 30 ? 10.0F : 60.0F;
        Cars::set(i, carNumber, static_cast<uint32_t>(5000 + i));
        Cars::set(i, carOrigin, origin);
        Cars::set(i, carPlace, place);
        Cars::set(i, fake::kindField, static_cast<uint8_t>(EntityKind::Vehicle));
    }
    test::put(addresses::entityDelete, +[](uintptr_t /*object*/) {});
    test::put(addresses::vehicleDelete, +[](uintptr_t object) {
        const int32_t i = static_cast<int32_t>(memory::read<uint32_t>(object + carNumber)) - 5000;
        carsTaken++;
        carsOfMission += i < 10 ? 1 : 0;
        carsNear += i >= 30 ? 1 : 0;
        memory::write<uint32_t>(object + carOrigin, 0); /* gone */
    });
}

} // namespace

TEST(takesVehiclesAway) {
    test::start("");
    fillStreet();
    test::frames(100);
    CHECK_EQUAL(carsTaken, 0);
    trafficPercent = 50;
    test::frames(300);
    const int32_t some = carsTaken;
    CHECK(some > 3 && some < 17);
    test::frames(300);
    CHECK_EQUAL(carsTaken, some); /* the others stay */
    trafficPercent = 0;
    test::frames(300);
    CHECK_EQUAL(carsTaken, 20);
    CHECK_EQUAL(carsOfMission + carsNear, 0);
    trafficPercent = 100;
}
