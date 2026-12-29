#include "world/world.hpp"

#include "common/common.hpp"
#include "player/moves.hpp"
#include "world/density.hpp"
#include "world/secrets.hpp"
#include "world/snow.hpp"

using namespace ol;

namespace {

int32_t weather;     /* the one in the row, which may not be in use */
int32_t usedWeather; /* what the player has set, plus 1; 0 is left to the game */
bool keepsWeather;
bool clockStands;
bool clockRaces;

constexpr const char *weatherNames[] = {"Sunny", "Clear",   "Clouds",       "Overcast",  "Dark clouds", "Misty",
                                        "Fog",   "Drizzle", "Shower",       "Rain",      "Thunder",     "Thunderstorm",
                                        "Hurricane", "Sandstorm", nullptr};
constexpr Weather weathers[] = {Weather::Sunny,     Weather::Clear,        Weather::Clouds,    Weather::Overcast,
                                Weather::DarkOvercast, Weather::Misty,     Weather::Fog,       Weather::Drizzle,
                                Weather::Shower,    Weather::Rain,         Weather::Thunder,   Weather::Thunderstorm,
                                Weather::Hurricane, Weather::Sandstorm};
static_assert(count(weathers) == count(weatherNames) - 1);

struct Preset {
    const char *name;
    TimeOfDay time;
};

constexpr Preset presets[] = {
    {.name = "Dawn, 05:30", .time = {.hour = 5, .minute = 30}},   {.name = "Morning, 08:00", .time = {.hour = 8}},
    {.name = "Noon, 12:00", .time = {.hour = 12}},                {.name = "Sunset, 19:00", .time = {.hour = 19}},
    {.name = "Night, 22:00", .time = {.hour = 22}},               {.name = "Midnight, 00:00", .time = {}},
};

void usePreset(const Item &item) {
    World::setTime(item.context<Preset>().time);
}

void writeTime(TextWriter &out) {
    const TimeOfDay now = World::time();
    out.append(now.hour, now.minute < 10 ? ":0" : ":", now.minute);
}

void sendWeather() {
    if (usedWeather != 0) {
        World::setWeather(weathers[usedWeather - 1], keepsWeather);
    }
}

void useWeather() {
    usedWeather = weather + 1;
    sendWeather();
}

void useNaturalWeather() {
    usedWeather = 0;
    World::resetWeather();
}

/* The game sets its own speed again now and then. */
void frame() {
    static bool wasChanged;
    const bool isChanged = clockStands || clockRaces;
    if (isChanged && isEvery(30)) {
        constexpr int32_t fastMinute = 40;
        World::setMinuteLength(clockStands ? World::endlessMinute : fastMinute);
    } else if (!isChanged && wasChanged) {
        World::setMinuteLength(World::normalMinute);
    }
    wasChanged = isChanged;
}

constexpr Setting settings[] = {
    {"world_weather", weather, weatherNames, 0},
    {"world_keep_weather", keepsWeather, true},
    {"world_clock_stands", clockStands, false},
    {"world_clock_races", clockRaces, false},
};

constexpr auto timeOf = [](const Preset &preset) {
    return Action(preset.name, usePreset).with(&preset).needs(needs<World::timeNeeds>);
};

constexpr Item items[] = {
    Section("Weather"),
    Choice("Weather", weather, weatherNames)
        .icon(icons::umbrella)
        .about("Press Cross to use it. The sky changes slowly.")
        .onConfirm(useWeather)
        .needs(needs<World::weatherNeeds>),
    Toggle("Keep this weather", keepsWeather).about("For the weather that you set here.").onChange(sendWeather),
    Action("Natural weather", useNaturalWeather).needs(needs<World::weatherNeeds>),
    Section("Time"),
    Info("Now", writeTime).icon(icons::clock).needs(needs<World::timeNeeds>),
    Action("One hour later", [] { World::addHours(1); }).needs(needs<World::timeNeeds>),
    Action("One hour earlier", [] { World::addHours(-1); }).needs(needs<World::timeNeeds>),
    Toggle("Stop the clock", clockStands).onChange([] { clockRaces = false; }).needs(needs<World::minuteNeeds>),
    Toggle("Fast clock", clockRaces)
        .about("The sky races by, a day in about a minute.")
        .onChange([] { clockStands = false; })
        .needs(needs<World::minuteNeeds>),
    Choice("Slow motion", moves::slowness, moves::slowNames)
        .about("For the whole game.")
        .needs(needs<menu::natives::timeScale>),
    timeOf(presets[0]),
    timeOf(presets[1]),
    timeOf(presets[2]),
    timeOf(presets[3]),
    timeOf(presets[4]),
    timeOf(presets[5]),
    Section("Streets"),
    Number("Traffic", trafficPercent, densityRange, "%")
        .icon(icons::car)
        .needs(needs<trafficDensityNeeds>)
        .about("Less than 100% gives the console less to do. It takes a moment until it shows."),
    Number("People", peoplePercent, densityRange, "%").icon(icons::people).needs(needs<peopleDensityNeeds>),
    Section("Snow"),
    Choice("Snowfall", snowfall, snowfallNames).needs(needs<snowfallNeeds>).about("In any weather and any season."),
    Toggle("Snow on the ground", snowyGround).needs(needs<snowyGroundNeeds>).about("Covers the ground around you."),
    Section("Doors and map"),
    Submenu("Doors, safes and map", secretsPage)
        .icon(icons::lock)
        .about("Locked doors, the codes of safes, and the whole map."),
};

} // namespace

void giveWeatherBack() {
    if (usedWeather != 0) {
        useNaturalWeather();
    }
}

const Feature worldFeature = {.settings = settings, .init = [] { usedWeather = 0; }, .frame = frame};

const Page worldPage = {.title = "World", .items = items};
