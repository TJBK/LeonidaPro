#include "check.hpp"
#include "fake_entities.hpp"
#include "fake_natives.hpp"
#include "recorded.hpp"

#include "common/fight.hpp"
#include "player/ignored.hpp"

#include "ol/ol.hpp"

#include <string>

/* Who minds the player. */

using namespace ol;

namespace {

using People = test::FakeEntities<1>;
using ByPeople = test::Recorded<menu::natives::peopleIgnore>;
using ByPolice = test::Recorded<menu::natives::policeIgnore>;
using Crimes = test::Recorded<menu::natives::crimesIgnore>;
using Notice = test::Recorded<menu::natives::pedIgnoreEvents>;
using ForgetAlarms = test::Recorded<menu::natives::alarmsClear>;
using NoAlarms = test::Recorded<menu::natives::alarmsOff>;
using NoAnger = test::Recorded<menu::natives::angerOff>;
using Active = test::Recorded<menu::natives::policeActive>;
using Stars = test::Recorded<natives::wantedLevel>;
using SetStars = test::Recorded<natives::wantedSet>;
using Group = test::Recorded<menu::natives::pedGroup>;
using Health = test::Recorded<natives::entityHealth>;

constexpr int32_t enough = 40; /* frames, for what happens now and then */
constexpr const char *theWorld = "The world ignores me";

void begin(const char *settings = nullptr, PersonGroup group = PersonGroup::None) {
    constexpr size_t kindField = 0x30;
    constexpr size_t placeField = 0x70;
    constexpr size_t cellField = 0x7c;
    test::start(settings);
    ByPeople::use();
    ByPolice::use();
    Crimes::use();
    Notice::use();
    ForgetAlarms::use();
    NoAlarms::use();
    NoAnger::use();
    Active::use();
    Stars::use();
    SetStars::use();
    Group::use();
    Group::result = static_cast<uint64_t>(group);
    Health::use();
    Health::result = 200;
    People::use(EntityKind::Person);
    People::set(0, kindField, EntityKind::Person);
    People::set(0, placeField, fake::playerPosition);
    test::put(values::entityKind, kindField);
    test::put(values::entityPlace, placeField);
    test::put(values::entityCell, cellField);
    test::putRest(needs<Player::wantedNeeds, worldIgnoresNeeds>);
    test::openMenu();
    CHECK(test::choose("Player"));
}

void checkNothingIsIgnored() {
    CHECK_EQUAL(ByPeople::args[2].u, 0);
    CHECK_EQUAL(ByPolice::args[2].u, 0);
    CHECK_EQUAL(Notice::args[2].u, 0);
    const int32_t calls = Crimes::count + NoAlarms::count + NoAnger::count;
    test::frames(3);
    CHECK_EQUAL(Crimes::count + NoAlarms::count + NoAnger::count, calls);
}

} // namespace

TEST(theWorldIgnoresThePlayer) {
    begin();
    test::frames(enough);
    CHECK_EQUAL(Crimes::count + NoAlarms::count + NoAnger::count + Notice::count + ForgetAlarms::count, 0);

    CHECK(test::choose(theWorld));
    test::frames(enough);
    CHECK_EQUAL(ByPeople::args[2].u, 1);
    CHECK_EQUAL(ByPolice::args[2].u, 1);
    CHECK_EQUAL(Crimes::args[2].u, 1);
    CHECK(ForgetAlarms::count > 0);
    CHECK(Crimes::count >= enough);
    CHECK_EQUAL(NoAlarms::count, Crimes::count); /* in every frame */
    CHECK_EQUAL(NoAnger::count, Crimes::count);
    CHECK_EQUAL(Notice::count, 1); /* somebody near, once */
    CHECK_EQUAL(Notice::args[0].u, People::handle(0).lo);
    CHECK_EQUAL(Notice::args[2].u, 1);

    CHECK(test::choose(theWorld));
    test::frames(enough);
    CHECK_EQUAL(Notice::count, 2);
    checkNothingIsIgnored();
}

TEST(theWorldForgetsTheStars) {
    begin();
    Stars::result = 3;
    test::frames(enough);
    CHECK_EQUAL(SetStars::count, 0);
    CHECK(test::choose(theWorld));
    test::frames(enough);
    CHECK(SetStars::count > 0);
    CHECK_EQUAL(SetStars::args[2].i, 0);

    Stars::result = 0;
    test::frames(enough);
    SetStars::count = 0;
    test::frames(enough);
    CHECK_EQUAL(SetStars::count, 0);
    Active::result = 1; /* a chase without stars */
    test::frames(enough);
    CHECK(SetStars::count > 0);
}

TEST(choosingStarsEndsIt) {
    begin("player_world_ignores=1\n");
    test::frames(enough);
    CHECK_EQUAL(ByPeople::args[2].u, 1);
    CHECK(test::select("Wanted level"));
    test::press(buttons::padRight);
    test::press(buttons::cross);
    test::frames(enough);
    CHECK_EQUAL(SetStars::args[2].i, 1);
    checkNothingIsIgnored();
}

TEST(friendsStayAsTheyAre) {
    begin("player_world_ignores=1\n", PersonGroup::Player);
    test::frames(enough);
    CHECK_EQUAL(ByPeople::args[2].u, 1);
    CHECK_EQUAL(Notice::count, 0);
}

TEST(turningEverythingOffEndsIt) {
    begin("player_world_ignores=1\n");
    test::frames(enough);
    CHECK_EQUAL(Notice::args[2].u, 1);
    test::press(buttons::circle);
    CHECK(test::choose("Turn everything off"));
    test::frames(enough);
    checkNothingIsIgnored();
    test::press(test::openCombo);
    CHECK(test::game.saved.find("player_world_ignores=1") == std::string::npos);
}

TEST(crimesDoNotCountWhileThePoliceIgnoreThePlayer) {
    begin();
    CHECK(test::choose("Police ignore me"));
    test::frames(enough);
    CHECK_EQUAL(ByPolice::args[2].u, 1);
    CHECK(Crimes::count >= enough);
    CHECK_EQUAL(ByPeople::args[2].u, 0);
    CHECK_EQUAL(NoAlarms::count + Notice::count, 0);
    CHECK_EQUAL(SetStars::count, 0);

    CHECK(test::choose(theWorld)); /* the end of one leaves the other on */
    test::frames(enough);
    CHECK(test::choose(theWorld));
    test::frames(enough);
    CHECK_EQUAL(ByPolice::args[2].u, 1);
    CHECK_EQUAL(ByPeople::args[2].u, 0);

    CHECK(test::choose("Police ignore me"));
    test::frames(enough);
    checkNothingIsIgnored();
}
