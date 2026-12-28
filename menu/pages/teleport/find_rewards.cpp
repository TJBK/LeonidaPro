#include "teleport/find_rewards.hpp"

#include "teleport/finds.hpp"

using namespace ol;

namespace {

/* --- Hoops -------------------------------------------------------------------------------------- */

constexpr uint32_t scoredAt = 0x41f14d28;
constexpr uint32_t everywhere = 0x57682bab; /* the total. There is also one for each county, which the menu leaves alone */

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

void setStatistic(uint32_t place, int32_t value) {
    const StatName name = nameOf(place);
    menu::natives::statSet.call(&name, value);
}

bool isMarked(uint32_t record) {
    return countFinds({&record, 1}).found > 0;
}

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

/* One piece at a time, and it looks whether each one arrives. */
class Repairer {
  public:
    [[nodiscard]] bool isOn() const { return static_cast<bool>(task_); }

    void start() {
        next_ = arrived_ = refused_ = waits_ = 0;
        waitsFor_ = nullptr;
        hoops_ = areKnown(needs<hoopNeeds>) ? countHoops() : HoopCount{};
        task_ = Scheduler::every({.seconds = 0.25F}, [] { repairer.step(); });
    }

    void stop(const char *why) {
        static char text[192];
        task_.cancel();
        TextWriter out(text);
        out.append(why);
        if (hoops_.total >= 0) {
            out.append(" Hoops the game counts: ", hoops_.total, ".");
        }
        out.append(" Watches and clothes added: ", arrived_, ".");
        if (refused_ > 0) {
            out.append(" Refused: ", refused_, ".");
        }
        showHelp(out.text());
        char line[224];
        TextWriter(line).append("repair: end: ", text);
        log(line);
    }

    void reset() { task_.cancel(); }

    static Repairer &one() { return repairer; }

  private:
    static constexpr int32_t mostWaits = 4;

    void step() {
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
        TextWriter(text).append("repair: piece ", Hex{find.item}, find.wearer == Wearer::Lucia ? " for Lucia: " : " for Jason: ",
                                result);
        log(text);
    }

    static Repairer repairer;
    Task task_;
    HoopCount hoops_;
    const FindGarment *waitsFor_ = nullptr;
    int32_t next_ = 0;
    int32_t waits_ = 0;
    int32_t arrived_ = 0;
    int32_t refused_ = 0;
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

HoopCount countHoops() {
    HoopCount count;
    if (!areKnown(needs<hoopNeeds>)) {
        return count;
    }
    const ScriptScope script; /* if there is one */
    int32_t changed = 0;
    for (const uint32_t hoop : hoopRecords) {
        if (!isMarked(hoop)) {
            continue;
        }
        count.found++;
        if (statistic(hoop) == 0) {
            setStatistic(hoop, 1);
            changed++;
        }
        count.scored += statistic(hoop) > 0 ? 1 : 0;
    }
    const int32_t before = statistic(everywhere);
    if (before >= 0 && before < count.scored) {
        setStatistic(everywhere, count.scored);
    }
    count.total = statistic(everywhere);
    if (changed > 0 || before != count.total) {
        char text[160];
        TextWriter(text).append("hoops: marked ", count.found, ", set now ", changed, ", scored at ", count.scored, ", total ", before,
                                " to ", count.total);
        log(text);
    }
    return count;
}

ItemGift giveGarmentOf(uint32_t record) {
    for (const FindGarment &find : findGarments) {
        if (find.record == record) {
            if (!areKnown(needs<garmentNeeds>) || isOwned(find)) {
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

void resetFindRepair() {
    Repairer::one().reset();
}
