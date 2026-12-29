#include "chaos/crowd.hpp"

#include "chaos/targets.hpp"
#include "common/common.hpp"
#include "common/fight.hpp"
#include "common/fixed_list.hpp"

using namespace ol;

namespace {

enum class Mood : uint8_t { Normal, Riot, Hostile, Both };

/* Groups that nobody belongs to. */
constexpr auto oneSide = static_cast<PersonGroup>(0xe3410bc9);
constexpr auto otherSide = static_cast<PersonGroup>(0x80f4c78b);

struct Fighter {
    Person person;
    PersonGroup group; /* the one they had */
};

/* The people who fight, and what they were before. */
class Fight {
  public:
    void update(Mood mood) {
        constexpr uint32_t framesBetween = 30;
        if (mood != mood_) {
            calmDown();
            mood_ = mood;
        }
        if (mood_ != Mood::Normal && isEvery(framesBetween)) {
            forgetFar();
            added_ = 0;
            current_ = this;
            eachNear(EntityKind::Person, radius, [](const Entity &entity) { current_->add(entity.asPerson()); });
        }
    }

  private:
    [[nodiscard]] bool has(const Person &person) const {
        // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
        for (const Fighter &fighter : fighters_) {
            if (fighter.person == person) {
                return true;
            }
        }
        return false;
    }

    static constexpr int32_t most = 24;
    static constexpr float radius = 50.0F; /* metres */

    void add(const Person &person) {
        constexpr int32_t mostAtOnce = 4;
        if (added_ >= mostAtOnce || fighters_.isFull() || has(person) || !isStranger(person)) {
            return;
        }
        const Fighter fighter = {.person = person, .group = groupOf(person)};
        const bool isAgainstPlayer = mood_ == Mood::Hostile || (mood_ == Mood::Both && fighters_.size() % 2 == 0);
        const Person target = isAgainstPlayer ? Player::current() : lastOne();
        if (isAgainstPlayer) {
            setGroup(person, mood_ == Mood::Hostile ? PersonGroup::HatesPlayer : otherSide);
        } else {
            setGroup(person, oneSide);
        }
        makeBrave(person);
        if (target) {
            person.attack(target);
        }
        fighters_.add(fighter);
        added_++;
    }

    [[nodiscard]] Person lastOne() const {
        return fighters_.isEmpty() ? Person() : fighters_[fighters_.size() - 1].person;
    }

    /* The dead make room, and who is far away goes back to their life. */
    void forgetFar() {
        constexpr float tooFar = 90.0F; /* metres */
        for (int32_t i = fighters_.size() - 1; i >= 0; i--) {
            const Person &person = fighters_[i].person;
            if (!person || !person.isAlive() || person.distanceTo(Player::current()) > tooFar) {
                giveBack(fighters_[i]);
                fighters_.remove(i);
            }
        }
    }

    static void giveBack(const Fighter &fighter) {
        if (fighter.person && fighter.person.isAlive()) {
            setGroup(fighter.person, fighter.group);
            menu::natives::pedIgnoreEvents.call(fighter.person, false);
            fighter.person.stop();
        }
    }

    void calmDown() {
        for (const Fighter &fighter : fighters_) {
            giveBack(fighter);
        }
        fighters_.clear();
    }

    static inline Fight *current_;
    FixedList<Fighter, most> fighters_;
    int32_t added_ = 0;
    Mood mood_ = Mood::Normal;
};

Fight fight;

} // namespace

int32_t crowd::mood;
const char *const crowd::moodNames[] = {"Normal", "Fight each other", "Attack you", "Both", nullptr};

void crowd::update(bool isPaused) {
    fight.update(isPaused ? Mood::Normal : static_cast<Mood>(mood));
}

void crowd::stop() {
    mood = 0;
}
