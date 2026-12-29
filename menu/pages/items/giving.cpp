#include "items/giving.hpp"

using namespace ol;

namespace giving {

namespace {

struct Order {
    ItemId item = {};
    int32_t amount = 0;
    int32_t before = 0; /* how many they had */
    int32_t had = 0;    /* the same before the last request */
    int32_t request = 0;
    int32_t arrived = 0;
    Done *done = nullptr;
} order;

bool isBusy;
void (*stuckDone)(Stuck stuck);
void (*bagDone)(worn_bag::Look look);
worn_bag::Look bagLook;
void (*afterBag)();
Task waiting; /* the next step: there is one order at a time */

bool later(const Wait &wait, void (*next)()) {
    waiting = Scheduler::later(wait, next);
    return static_cast<bool>(waiting);
}

Inventory inventory() {
    return Player::current().inventory();
}

void logBags(const char *what) {
    static char text[208];
    const StashBags bags = inventory().stashBags();
    log(TextWriter(text)
            .append("items: ", what, ": bags ", bags.all, ", worn ", bags.worn, ", last in ", Hex{bags.slot}, ", stuck ", bags.isStuck ? "yes" : "no", bags.isSecond ? ", in the SECOND place" : "")
            .append(", amount ", order.before, " to ", order.item == ItemId::None ? 0 : inventory().amountOf(order.item))
            .text());
}

void finish(Outcome outcome) {
    const Order last = order;
    isBusy = false;
    if (goesInBag(last.item)) {
        logBags(outcome == Outcome::InBag   ? "for a bag, given"
                : outcome == Outcome::NoBag   ? "for a bag, NO BAG"
                : outcome == Outcome::Refused ? "for a bag, REFUSED"
                : outcome == Outcome::Some    ? "for a bag, SOME"
                                              : "for a bag, given");
    }
    last.done(last.item, outcome, last.arrived);
}

void finishOrder() {
    const bool isInTrunk = goesInBag(order.item) && inventory().stashBags().worn == 0;
    if (order.arrived <= 0) {
        finish(isInTrunk ? Outcome::NoBag : Outcome::Refused);
    } else if (isInTrunk) {
        finish(Outcome::InBag);
    } else {
        finish(order.arrived < order.amount ? Outcome::Some : Outcome::Given);
    }
}

void checkStuck() {
    logBags("stuck bag taken away");
    isBusy = false;
    stuckDone(inventory().stashBags().isStuck ? Stuck::Stays : Stuck::Gone);
}

/* --- A bag on the back ------------------------------------------------------------------------ */

void bagMoved() {
    worn_bag::tieAgain();
    logBags("bag moved to the first place");
    afterBag();
}

/* The game hands out a bag for the second place when there is an item in the first, and moves the item there. Loot only
 * goes in a bag in the first. */
void putFirst() {
    if (!inventory().stashBags().isSecond) {
        afterBag();
    } else if (!inventory().moveBagFirst()) {
        logBags("bag NOT MOVED");
        afterBag();
    } else if (!later({.seconds = 1.0F}, bagMoved)) {
        bagMoved();
    }
}

void showBag() {
    worn_bag::show(order.item == ItemId::None, [](worn_bag::Look look) {
        bagLook = look;
        putFirst();
    });
}

void bagArrived() {
    logBags("bag given");
    showBag();
}

void giveBag() {
    const bool isGiven = inventory().giveStashBag();
    if (!isGiven) {
        logBags("bag REFUSED");
    }
    if (!isGiven || !later({.seconds = 1.0F}, bagArrived)) {
        showBag();
    }
}

/* Calls `then` in any case. An empty bag in the wrong place goes first, or the game may take that one for theirs. */
void getBag(void (*then)()) {
    afterBag = then;
    const StashBags bags = inventory().stashBags();
    if (bags.worn > 0 && order.item != ItemId::None) {
        putFirst(); /* do not try to show it again for every item */
    } else if (bags.worn > 0) {
        showBag();
    } else if (!bags.isStuck || !inventory().removeStuckBag() || !later({.seconds = 0.7F}, giveBag)) {
        giveBag();
    }
}

/* --- The item ----------------------------------------------------------------------------------- */

void giveIt();

/* Returns false when nothing is left to ask for. */
bool asksForMore(bool isRefused) {
    const int32_t left = order.amount - order.arrived;
    const int32_t most = isRefused ? order.request / 2 : order.request;
    order.request = most < left ? most : left;
    return order.request > 0;
}

/* The game may accept an item that has no place, and then nothing arrives. */
void check() {
    const int32_t now = inventory().amountOf(order.item);
    const int32_t came = now - order.had;
    order.arrived = now - order.before;
    if (asksForMore(came <= 0)) {
        giveIt();
    } else {
        finishOrder();
    }
}

/* Loot is counted, as the game may say nothing although it arrived. Of anything else it is enough that the game takes it. */
void giveIt() {
    order.had = inventory().amountOf(order.item);
    const bool isTaken = inventory().giveItem(order.item, order.request);
    if (goesInBag(order.item)) {
        if (!later({.seconds = 0.5F}, check)) {
            order.amount = order.request; /* no second try */
            check();
        }
        return;
    }
    const int32_t came = inventory().amountOf(order.item) - order.had;
    if (isTaken || came > 0) {
        order.arrived += order.request;
    }
    if (asksForMore(!isTaken && came <= 0)) {
        giveIt();
    } else {
        finishOrder();
    }
}

void giveFirst() {
    order.before = inventory().amountOf(order.item);
    order.request = order.amount;
    giveIt();
}

} // namespace

bool start(ItemId item, int32_t amount, Done *done) {
    if (isBusy) {
        return false;
    }
    isBusy = true;
    order = {.item = item, .amount = amount, .done = done};
    if (goesInBag(item)) {
        getBag(giveFirst);
    } else {
        giveFirst();
    }
    return true;
}

bool startBag(void (*done)(worn_bag::Look look)) {
    if (isBusy) {
        return false;
    }
    isBusy = true;
    order = {};
    bagDone = done;
    getBag([] {
        isBusy = false;
        bagDone(bagLook);
    });
    return true;
}

bool clearStuckBag(void (*done)(Stuck stuck)) {
    if (isBusy) {
        return false;
    }
    if (!inventory().stashBags().isStuck) {
        done(Stuck::None);
        return true;
    }
    order = {};
    stuckDone = done;
    isBusy = inventory().removeStuckBag() && later({.seconds = 0.7F}, checkStuck);
    if (!isBusy) {
        logBags("stuck bag REFUSED");
        done(Stuck::Stays);
    }
    return true;
}

const char *explain(Outcome outcome) {
    if (outcome == Outcome::InBag) {
        return "You have no bag on your back, so it is in a stash bag in the trunk of one of your cars.";
    }
    if (outcome == Outcome::Some) {
        return "There was no room for all of them.";
    }
    return outcome == Outcome::NoBag ? "This needs a stash bag. Pick one up in the game first, then try again."
                                     : "The game refused it. There may be no room for more.";
}

void reset() {
    waiting.cancel();
    worn_bag::reset();
    isBusy = false;
}

} // namespace giving
