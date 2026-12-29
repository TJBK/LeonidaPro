#include "missions/missions.hpp"

#include "common/second_press.hpp"
#include "missions/mission_list.hpp"
#include "missions/mission_replay.hpp"
#include "missions/wanted_cars.hpp"
#include "people/hunting.hpp"
#include "teleport/teleport.hpp"

using namespace ol;

namespace {

struct StateInfo {
    const char *name = "";
    Icon icon;
    MissionState state = MissionState::Unknown;
};

/* In the order of the page. */
constexpr StateInfo states[] = {
    {.name = "Running", .icon = {.texture = icons::clock, .color = 0x4da6ff}, .state = MissionState::Running},
    {.name = "Available", .icon = {.texture = icons::star, .color = 0xffd24d}, .state = MissionState::Available},
    {.name = "Not offered now", .icon = {.texture = icons::starOutline}, .state = MissionState::Paused},
    {.name = "Done", .icon = {.texture = icons::check, .color = 0x5fd35f}, .state = MissionState::Done},
    {.name = "Locked", .icon = {.texture = icons::lock, .color = 0x9a9a9a}, .state = MissionState::Locked},
    {.name = "Not known", .icon = {.texture = icons::eye, .color = 0x9a9a9a}, .state = MissionState::Unknown},
};

const char *nameOf(MissionState state) {
    for (const StateInfo &info : states) {
        if (info.state == state) {
            return info.name;
        }
    }
    return "";
}

MissionList list; /* of the group that is open */
MissionKind listed;
Mission chosen;
MissionReplay replay;
SecondPress replayPress; /* for the mission that is open */

void startReplay() {
    if (replay.isPending()) {
        showHelp("Put back the mission that is replayed now first.");
    } else if (replayPress.confirms(
                   "This changes your save: it is not done until you finish it. Save first, then press again.")) {
        replay.start(chosen.part);
    }
}

/* On foot, because many missions start inside a building. */
class WayToStart {
  public:
    void begin(const Vec3 &start) {
        constexpr int32_t atOnce = 16;
        start_ = start;
        frames_ = 0;
        isGoing_ = true;
        const Player player = Player::current();
        if (player.vehicle()) {
            menu::natives::pedLeaveVehicle.call(player, 0, atOnce);
        }
    }

    void update() {
        constexpr int32_t mostFrames = 60; /* to get out */
        if (isGoing_ && (!Player::current().vehicle() || ++frames_ > mostFrames)) {
            isGoing_ = false;
            if (goToSpot(start_)) {
                markSpot(start_); /* the floor there may be a few metres away */
            }
        }
    }

    void reset() { isGoing_ = false; }

  private:
    Vec3 start_;
    int32_t frames_ = 0;
    bool isGoing_ = false;
};

WayToStart wayToStart;

void goToStart() {
    Vec3 start;
    if (findStart(chosen.part, start)) {
        wayToStart.begin(start);
    } else {
        showHelp("The game has no place for the start of this mission.");
    }
}

void markStart() {
    Vec3 start;
    if (findStart(chosen.part, start)) {
        markSpot(start);
        showHelp("Its start is on your map.");
    } else {
        showHelp("The game has no place for the start of this mission.");
    }
}

void putBack() {
    static SecondPress press;
    if (!replay.isUndone() ||
        press.confirms("This marks it as done. Press again if this is the save you replay it in.")) {
        replay.putBack();
    }
}

/* What the story does when one of its missions runs a second time is not known. */
constexpr Pause onlyContacts = {.isOn = [] { return listed != MissionKind::Contacts; },
                                .reason = "Only for contacts and strangers. "
                                          "A story mission done twice may break your story."};

constexpr Item missionItems[] = {
    Info("Status", [](TextWriter &out) { out.append(nameOf(readAgain(chosen.part).state())); })
        .needs(needs<missionNeeds>),
    Info("Number in the story",
         [](TextWriter &out) {
             if (chosen.number > 0) {
                 out.append(chosen.number);
             } else {
                 out.append("none");
             }
         })
        .about("Its place in the order of the story"),
    Section("Its start"),
    Action("Go to its start", goToStart)
        .icon(icons::pin)
        .needs(needs<missionNeeds, Player::teleportNeeds, menu::natives::pedLeaveVehicle>)
        .about("You get out of your vehicle first. The mission is not opened by this."),
    Action("Mark its start on the map", markStart)
        .needs(needs<missionNeeds, menu::natives::mapMarkAdd, menu::natives::mapMarkMove>),
    Action("Remove the mark", unmarkSpot).needs(needs<menu::natives::markRemove>),
    Section("Replay (test)"),
    Action("Offer it again", startReplay)
        .icon(icons::clock)
        .pausedWhile(onlyContacts)
        .needs(needs<replayNeeds>)
        .about("Changes your save: not done until you finish it. Save first. Asks for a second press."),
};

Page missionPages[MissionList::most];
Item rows[MissionList::most + count(states)];
char headings[count(states)][32];

void openMission(const Page &page) {
    const Mission &mission = list.missions()[static_cast<int32_t>(&page - missionPages)];
    if (mission.part.record != chosen.part.record) {
        replayPress = {};
    }
    chosen = mission;
}

/* One heading for each state, with its missions below it. */
List<const Item> writeRows() {
    const List<const Mission> missions = list.missions();
    int32_t used = 0;
    for (int32_t i = 0; i < count(states); i++) {
        const int32_t heading = used++;
        for (int32_t mission = 0; mission < missions.size(); mission++) {
            if (missions[mission].part.state() == states[i].state) {
                Page &page = missionPages[mission];
                page = {.title = missions[mission].title, .items = missionItems, .opened = openMission};
                rows[used++] = Submenu(page.title, page).icon(states[i].icon.texture, states[i].icon.color);
            }
        }
        const int32_t size = used - heading - 1;
        if (size == 0) {
            used--;
            continue;
        }
        TextWriter(headings[i]).append(states[i].name, " (", size, ")");
        rows[heading] = Section(headings[i]);
    }
    return {rows, used};
}

constexpr Item nothing[] = {Info("Nothing", [](TextWriter &out) { out.append("known by the game"); })};

void openGroup(const Page &page);

struct Group {
    Page page;
    MissionKind kind;
};

constexpr Page groupPage(const char *title) {
    return {.title = title, .items = nothing, .opened = openGroup};
}

Group groups[] = {
    {.page = groupPage("Story"), .kind = MissionKind::Story},
    {.page = groupPage("Contacts & strangers"), .kind = MissionKind::Contacts},
    {.page = groupPage("Races & challenges"), .kind = MissionKind::Races},
    {.page = groupPage("Activities"), .kind = MissionKind::Activities},
};

void openGroup(const Page &page) {
    for (Group &group : groups) {
        if (&group.page == &page) {
            listed = group.kind;
            list.read(listed);
            const List<const Item> items = writeRows();
            group.page.items = items.size() > 0 ? items : List<const Item>(nothing);
        }
    }
}

constexpr Item items[] = {
    Submenu("Story", groups[0].page).icon(icons::star).needs(needs<missionNeeds>),
    Submenu("Contacts & strangers", groups[1].page).icon(icons::people).needs(needs<missionNeeds>),
    Submenu("Races & challenges", groups[2].page).icon(icons::raceFlag).needs(needs<missionNeeds>),
    Submenu("Activities", groups[3].page).icon(icons::golf).needs(needs<missionNeeds>),
    Submenu("Hunting for Bret", huntingPage)
        .icon(icons::star)
        .about("The animals Bret asks for, standing still in front of you."),
    Submenu("Cars for Moses, Randy and Wyman", wantedCarsPage)
        .icon(icons::carKey)
        .about("Get the cars they ask for, and go to where they are."),
    Section("Replay (test)"),
    Info("Replayed mission", [](TextWriter &out) { replay.writeStatus(out); }).needs(needs<replayNeeds>),
    Action("Put it back as it was", putBack)
        .needs(needs<replayNeeds>)
        .about("Ends the replay, and the mission counts as done again. Changes your save."),
};

constexpr Setting settings[] = {
    {"mission_replay", replay.saved()},
};

void frame() {
    wayToStart.update();
    if (areKnown(needs<replayNeeds>)) {
        replay.update();
    }
}

} // namespace

void stopWayToMission() {
    wayToStart.reset();
}

/* The way and the running mission belong to the save that was played. */
constexpr Events events = {.playEnded = [] {
    wayToStart.reset();
    replay.playEnded();
}};

const Feature missionsFeature = {.settings = settings, .init = stopWayToMission, .frame = frame, .events = &events};

const Page missionsPage = {.title = "Missions", .items = items};
