#include "teleport/find_rewards.hpp"

#include "teleport/finds.hpp"

using namespace ol;

namespace {

/* --- Hoops -------------------------------------------------------------------------------------- */

constexpr uint32_t scoredAt = 0x41f14d28;
constexpr uint32_t everywhere = 0x57682bab; /* the total. There is also one for each county, which the menu leaves alone */

struct HoopCount {
    int32_t found = 0;  /* by the marks */
    int32_t scored = 0; /* by the statistics of each hoop */
    int32_t total = -1; /* what the game shows, -1 when it is not known */
};

struct StatName {
    uint32_t parts[4];
};

constexpr StatName nameOf(uint32_t place) {
    constexpr uint32_t bothCharacters = 0x5b5eeffe;
    constexpr uint32_t endOfName = 0xffffffff;
    return {{scoredAt, place, bothCharacters, endOfName}};
}

int32_t statistic(uint32_t place) {
    const StatName name = nameOf(place);
    int32_t value = 0;
    return (menu::natives::statGet.call<uint32_t>(&name, &value) & 1U) != 0 ? value : -1;
}

/* A yes or no has a function of its own: stat_set does nothing to it. */
void setScored(uint32_t hoop) {
    const StatName name = nameOf(hoop);
    menu::natives::statSetBool.call(&name, 1);
}

void setStatistic(uint32_t place, int32_t value) {
    const StatName name = nameOf(place);
    menu::natives::statSet.call(&name, value);
}

bool isMarked(uint32_t record) {
    return countFinds({&record, 1}).found > 0;
}

/* Sets the marks that are missing, and the total once they are there. The game does both some frames later, so this has to
 * be called again until `isSettled`. */
HoopCount countHoops() {
    HoopCount count;
    const ScriptScope script; /* if there is one */
    for (const uint32_t hoop : hoopRecords) {
        if (!isMarked(hoop)) {
            continue;
        }
        count.found++;
        const int32_t scored = statistic(hoop);
        count.scored += scored > 0 ? 1 : 0;
        if (scored == 0) {
            setScored(hoop);
        }
    }
    count.total = statistic(everywhere);
    if (count.total >= 0 && count.total < count.scored) {
        setStatistic(everywhere, count.scored);
    }
    return count;
}

bool isSettled(const HoopCount &count) {
    return count.scored == count.found && count.total >= count.scored;
}

/* Sees to the hoops until the game agrees, or for two seconds. */
class HoopKeeper {
  public:
    [[nodiscard]] bool isOn() const { return static_cast<bool>(task_); }
    [[nodiscard]] int32_t total() const { return count_.total; }

    void start() {
        count_ = {};
        if (!areKnown(needs<hoopNeeds>)) {
            return;
        }
        tries_ = 0;
        before_ = countHoops();
        count_ = before_;
        if (!isSettled(before_)) {
            task_ = Scheduler::every({.seconds = 0.25F}, [] { keeper.step(); });
        }
    }

    void reset() { task_.cancel(); }

    static HoopKeeper &one() { return keeper; }

  private:
    static constexpr int32_t mostTries = 8;

    void step() {
        count_ = countHoops();
        if (!isSettled(count_) && ++tries_ < mostTries) {
            return;
        }
        task_.cancel();
        char text[160];
        TextWriter(text).append("hoops: marked ", count_.found, ", scored at ", before_.scored, " to ", count_.scored, ", total ",
                                before_.total, " to ", count_.total);
        log(text);
    }

    static HoopKeeper keeper;
    Task task_;
    HoopCount before_;
    HoopCount count_;
    int32_t tries_ = 0;
};

constinit HoopKeeper HoopKeeper::keeper;

/* --- Clothes ------------------------------------------------------------------------------------ */

Inventory inventory() {
    return Player::current().inventory();
}

ItemId itemOf(const FindGarment &find) {
    return static_cast<ItemId>(find.item);
}

bool isOwned(const FindGarment &find) {
    return inventory().isInWardrobe(find.wearer, itemOf(find));
}

bool give(const FindGarment &find) {
    return inventory().addToWardrobe(find.wearer, itemOf(find), find.slot);
}

const char *nameOf(Wearer wearer) {
    return wearer == Wearer::Lucia ? "Lucia" : "Jason";
}

bool isForOther(const FindGarment &find) {
    const Wearer other = find.wearer == Wearer::Lucia ? Wearer::Jason : Wearer::Lucia;
    return inventory().isOf(other);
}

/* One piece at a time, and it looks whether each one arrives. */
class Repairer {
  public:
    [[nodiscard]] bool isOn() const { return static_cast<bool>(task_); }

    void start() {
        next_ = arrived_ = refused_ = waits_ = others_ = 0;
        other_ = nullptr;
        waitsFor_ = nullptr;
        HoopKeeper::one().start();
        task_ = Scheduler::every({.seconds = 0.25F}, [] { repairer.step(); });
    }

    void stop(const char *why) {
        static char text[256];
        task_.cancel();
        TextWriter out(text);
        out.append(why);
        if (const int32_t hoops = HoopKeeper::one().total(); hoops >= 0) {
            out.append(" Hoops the game counts: ", hoops, ".");
        }
        out.append(" Watches and clothes added: ", arrived_, ".");
        if (refused_ > 0) {
            out.append(" Refused: ", refused_, ".");
        }
        if (others_ > 0) {
            out.append(" For ", other_, ": ", others_, ". Switch to ", other_, " and press this again.");
        }
        showHelp(out.text());
        char line[288];
        TextWriter(line).append("repair: end: ", text);
        log(line);
    }

    void reset() { task_.cancel(); }

    static Repairer &one() { return repairer; }

  private:
    static constexpr int32_t mostWaits = 4;

    void step() {
        if (HoopKeeper::one().isOn()) {
            return;
        }
        if (waitsFor_ != nullptr) {
            const bool hasArrived = isOwned(*waitsFor_);
            if (!hasArrived && ++waits_ < mostWaits) {
                return;
            }
            finish(*waitsFor_, hasArrived ? "added" : "NOT THERE", hasArrived);
            waitsFor_ = nullptr;
        }
        while (areKnown(needs<garmentNeeds>) && next_ < findGarments.size()) {
            const FindGarment &find = findGarments[next_++];
            if (!isMarked(find.record) || isOwned(find)) {
                continue;
            }
            if (isForOther(find)) {
                other_ = nameOf(find.wearer);
                others_++;
                continue;
            }
            if (give(find)) {
                waitsFor_ = &find;
                waits_ = 0;
            } else {
                finish(find, "REFUSED", false);
            }
            return;
        }
        stop("Done.");
    }

    void finish(const FindGarment &find, const char *result, bool isGood) {
        (isGood ? arrived_ : refused_)++;
        char text[96];
        TextWriter(text).append("repair: piece ", Hex{find.item}, " for ", nameOf(find.wearer), ": ", result);
        log(text);
    }

    static Repairer repairer;
    Task task_;
    const FindGarment *waitsFor_ = nullptr;
    int32_t next_ = 0;
    int32_t waits_ = 0;
    int32_t arrived_ = 0;
    int32_t refused_ = 0;
    int32_t others_ = 0; /* pieces for whoever is not played now */
    const char *other_ = nullptr;
};

constinit Repairer Repairer::repairer;

} // namespace

bool isHoop(uint32_t record) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const uint32_t hoop : hoopRecords) {
        if (hoop == record) {
            return true;
        }
    }
    return false;
}

const char *waitsForOther(uint32_t record) {
    for (const FindGarment &find : findGarments) {
        if (find.record == record) {
            return areKnown(needs<garmentNeeds>) && !isOwned(find) && isForOther(find) ? nameOf(find.wearer) : nullptr;
        }
    }
    return nullptr;
}

ItemGift giveGarmentOf(uint32_t record) {
    for (const FindGarment &find : findGarments) {
        if (find.record == record) {
            if (!areKnown(needs<garmentNeeds>) || isOwned(find) || isForOther(find)) {
                return ItemGift::None;
            }
            return give(find) ? ItemGift::Given : ItemGift::Refused;
        }
    }
    return ItemGift::None;
}

void repairFinds() {
    if (Repairer::one().isOn()) {
        Repairer::one().stop("Stopped.");
    } else if (countFinds().all == 0) {
        showHelp("The game has no list of finds now. Try again when your save is loaded.");
    } else {
        showHelp("Working on it. Press again to stop.");
        Repairer::one().start();
    }
}

void settleHoops() {
    HoopKeeper::one().start();
}

void resetFindRepair() {
    HoopKeeper::one().reset();
    Repairer::one().reset();
}
