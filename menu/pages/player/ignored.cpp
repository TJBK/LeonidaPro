#include "player/ignored.hpp"

#include "common/common.hpp"
#include "common/fight.hpp"
#include "common/fixed_list.hpp"
#include "people/hunting.hpp"

using namespace ol;

/* Who minds the player and what they do. Most of it comes from OpenLeonidaMenu (MIT). */

bool worldIgnores;
bool policeIgnores;
bool noCrimes;

namespace {

bool isIgnoredByPolice; /* one switch for both reasons, so that the end of one does not undo the other */

EntitySwitch byPolice(isIgnoredByPolice, [](const Entity &player, bool on) { menu::natives::policeIgnore.call(player, on); });
EntitySwitch byPeople(worldIgnores, [](const Entity &player, bool on) {
    menu::natives::peopleIgnore.call(player, on);
    menu::natives::alarmsClear.call(0);
});

/* The game's own switch for people leaves out animals and those who noticed the player before. */
class Unaware {
  public:
    static void update(const Player &player) {
        constexpr uint32_t framesBetween = 10;
        constexpr float reach = 30.0F; /* metres */
        constexpr float leaveReach = 40.0F;
        if (!isEvery(framesBetween)) {
            return;
        }
        for (int32_t i = people_.size() - 1; i >= 0; i--) {
            const Person person = people_[i];
            if (worldIgnores && person && person.distanceTo(player) < leaveReach) {
                continue;
            }
            if (person) {
                menu::natives::pedIgnoreEvents.call(person, false);
            }
            people_.remove(i);
        }
        if (worldIgnores && areKnown(needs<worldIgnoresNeeds>)) {
            eachNear(EntityKind::Person, reach, [](const Entity &entity) { consider(entity.asPerson()); });
        }
    }

  private:
    static void consider(const Person &person) {
        if (people_.has(person) || people_.isFull() || person == Player::current() || !person.isAlive() ||
            isFriend(person) || isHuntingAnimal(person)) {
            return;
        }
        menu::natives::pedIgnoreEvents.call(person, true);
        people_.add(person);
    }

    static inline FixedList<Person, 64> people_;
};

} // namespace

void updateIgnored(const Player &player) {
    constexpr uint32_t clearFrames = 10;
    isIgnoredByPolice = policeIgnores || worldIgnores;
    byPolice.update(player);
    byPeople.update(player);
    Unaware::update(player);
    /* The game forgets these after each frame. */
    if (noCrimes || isIgnoredByPolice) {
        menu::natives::crimesIgnore.call(player, true);
    }
    if (!worldIgnores) {
        return;
    }
    menu::natives::alarmsOff.call();
    menu::natives::angerOff.call();
    /* The level is 0 during some chases. */
    if (isEvery(clearFrames) && (player.wantedLevel() > 0 || menu::natives::policeActive.call<bool>(player, 0, 1))) {
        player.setWantedLevel(0);
    }
}
