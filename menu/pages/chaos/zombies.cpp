#include "chaos/zombies.hpp"

#include "chaos/targets.hpp"
#include "common/common.hpp"
#include "common/fight.hpp"
#include "common/fixed_list.hpp"

using namespace ol;

namespace {

constexpr uint64_t models[] = {0xfbc06c02c6060292, 0xcf33e8150110e5c8, 0x45ab7e764ce674a0};

constexpr IntRange mostRange = {.min = 1, .max = 20, .step = 1, .initial = 8};

bool isOn;
bool isWaiting; /* for the end of a mission */
int32_t most = mostRange.initial;

int32_t speed;
constexpr const char *speedNames[] = {"Normal", "Fast", "Horde", nullptr};
constexpr uint32_t framesBetween[] = {45, 20, 8};
static_assert(count(speedNames) == count(framesBetween) + 1, "one name for each speed");

struct Difficulty {
    uint32_t walk;
    int32_t health; /* 0 for the game's own */
};

constexpr uint32_t slowWalk = 0xb4de951e;
constexpr uint32_t fastWalk = 0x49ffcfdb;

int32_t difficulty;
constexpr const char *difficultyNames[] = {"Normal", "Hard", "Nightmare", nullptr};
constexpr Difficulty difficulties[] = {
    {.walk = slowWalk, .health = 0},
    {.walk = slowWalk, .health = 300},
    {.walk = fastWalk, .health = 600},
};
static_assert(count(difficultyNames) == count(difficulties) + 1, "one name for each difficulty");

FixedList<Person, mostRange.max> horde;

/* It was asked for some frames ago, so it may not be wanted any more. */
void appeared(const Person &zombie) {
    if (!zombie) {
        return;
    }
    if (!isOn || isWaiting || !horde.add(zombie)) {
        zombie.remove();
        return;
    }
    const Difficulty &chosen = difficulties[difficulty];
    setGroup(zombie, PersonGroup::Zombies);
    makeBrave(zombie);
    menu::natives::pedWalkStyle.call(zombie, chosen.walk);
    if (chosen.health != 0) {
        zombie.setHealth(chosen.health);
    }
    zombie.attack(Player::current());
}

/* Somewhere around the player with no wall in between, as nobody could come out from behind one. */
bool findPlace(const Player &player, Vec3 &out) {
    constexpr int32_t mostTries = 4;
    constexpr float nearest = 18.0F; /* metres */
    constexpr float farthest = 40.0F;
    constexpr Vec3 eyes = {.z = 0.6F};
    constexpr Vec3 up = {.z = 10.0F};
    constexpr Vec3 down = {.z = -20.0F};
    const Vec3 from = player.position();
    for (int32_t i = 0; i < mostTries; i++) {
        const Vec3 place = randomAround(from, nearest, farthest);
        RayEnd end;
        if (!castRay(from + eyes, place + eyes, RayKind::Solid, player, end) || end.hit) {
            continue;
        }
        if (castRay(place + up, place + down, RayKind::World, player, end) && end.hit) {
            out = end.position;
            return true;
        }
    }
    return false;
}

void spawn() {
    constexpr Vec3 middle = {.z = 1.0F}; /* of a person, above the ground */
    const Player player = Player::current();
    Vec3 ground;
    if (!findPlace(player, ground)) {
        return;
    }
    const PersonRequest request = {
        .model = models[randomBelow(count(models))],
        .position = ground + middle,
        .forward = (player.position() - ground).horizontal().normalized(),
    };
    requestPerson(request, appeared); /* a later one comes when the menu is making somebody else */
}

void removeAt(int32_t index) {
    horde[index].remove();
    horde.remove(index);
}

/* Dead ones make room for others, and those that lost the player are sent again. */
void think() {
    constexpr float tooFar = 90.0F; /* metres */
    const Player player = Player::current();
    for (int32_t i = horde.size() - 1; i >= 0; i--) {
        const Person zombie = horde[i];
        if (!zombie) {
            horde.remove(i);
        } else if (zombie.distanceTo(player) > tooFar || horde.size() > most ||
                   (!zombie.isAlive() && horde.size() == most)) {
            removeAt(i);
        } else if (zombie.isAlive()) {
            zombie.attack(player);
        }
    }
}

constexpr auto zombieNeeds =
    listOf<personNeeds, fightNeeds, rayNeeds, Entity::removeNeeds, menu::natives::pedWalkStyle, natives::entityHealth,
           natives::entitySetHealth>;

constexpr Item items[] = {
    Toggle("Zombies", isOn)
        .icon(icons::skull)
        .about("They come from all sides and attack you. Off takes them all away.")
        .pausedWhile(chaosPause)
        .needs(needs<zombieNeeds>),
    Number("How many", most, mostRange).about("At the same time, with the dead ones."),
    Choice("They come", speed, speedNames),
    Choice("Difficulty", difficulty, difficultyNames)
        .about("Hard ones take more hits. Nightmare ones are faster too. For those who come from now on."),
};

} // namespace

const Page zombiesPage = {.title = "Zombies", .items = items};

void zombies::update(bool isPaused) {
    constexpr uint32_t thinkFrames = 60;
    isWaiting = isPaused;
    if (!isOn || isPaused) {
        while (!horde.isEmpty()) {
            removeAt(horde.size() - 1);
        }
        return;
    }
    if (Player::isTeleporting()) {
        return;
    }
    if (isEvery(thinkFrames)) {
        think();
    }
    if (horde.size() < most && isEvery(framesBetween[speed])) {
        spawn();
    }
}

void zombies::stop() {
    isOn = false;
}

bool zombies::has(const Person &person) {
    return horde.has(person);
}
