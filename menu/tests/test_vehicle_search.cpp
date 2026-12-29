#include "check.hpp"
#include "game.hpp"

#include "core/search.hpp"
#include "core/shortcuts.hpp"
#include "teleport/place_list.hpp"

#include "ol/ol.hpp"

#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace ol;

namespace {

/* How often each row is found under the heading of a list, and how often elsewhere. */
struct Found {
    int32_t inList = 0;
    int32_t elsewhere = 0;
};

Found timesFound(const char *text, const char *label, const std::string &list) {
    Found times;
    bool isInList = false;
    for (const Item &item : search(menuDefinition.firstPage, text).items) {
        if (item.kind() == ItemKind::Section) {
            isInList = std::string_view(item.label()).starts_with(list);
        } else if (std::string(item.label()) == label) {
            (isInList ? times.inList : times.elsewhere)++;
        }
    }
    return times;
}

const CatalogGroup *placeListNamed(const char *name) {
    for (const PlaceSection &section : placeSections) {
        for (const CatalogGroup &group : section.groups) {
            if (std::string(group.name) == name) {
                return &group;
            }
        }
    }
    return nullptr;
}

const char *partWith(const CatalogGroup &list, const char *name) {
    for (const CatalogGroup &part : placeParts) {
        for (const CatalogEntry &entry : part.entries) {
            if (&entry >= list.entries.begin() && &entry < list.entries.end() && std::string(entry.name) == name) {
                return part.name;
            }
        }
    }
    return "none";
}

} // namespace

/* Several lists have all vehicles, and only the one to spawn them knows the makes. */
TEST(findsVehiclesByTheirMake) {
    test::start();
    const std::string list = "Get a vehicle: ";
    for (const char *const car : {"'95 Cheetah", "Carbonizzare", "Itali RSX"}) {
        CHECK_EQUAL(timesFound("grotti", car, list).inList, 1);
        CHECK_EQUAL(timesFound("Grotti", car, list).elsewhere, 0);
    }
    CHECK_EQUAL(timesFound("grotti", "Banshee", list).inList, 0);
    CHECK_EQUAL(timesFound("grotti cheetah", "'95 Cheetah", list).inList, 1);
    CHECK_EQUAL(timesFound("ubermacht", "FCR 1000", list).inList, 1); /* without its dots */
    CHECK(std::string_view(search(menuDefinition.firstPage, "grotti").items[0].label()).starts_with(list)); /* above the rest */
}

/* Those with their own name count too. */
TEST(everyMakeFindsAllThatItMakes) {
    test::start();
    std::map<std::string, std::set<std::string>> made;
    for (const VehicleInfo &vehicle : allVehicles()) {
        if (vehicle.make[0] != '\0') {
            made[vehicle.make].insert(vehicle.englishName);
        }
    }
    CHECK(made.size() > 60);
    for (const auto &[make, names] : made) {
        std::set<std::string> found;
        const Page &page = search(menuDefinition.firstPage, make.c_str());
        for (const Item &item : page.items) {
            found.insert(item.label());
        }
        for (const std::string &name : names) {
            CHECK_EQUAL(found.contains(name) ? "" : make + ": " + name, "");
        }
    }
}

/* --- Vehicles on the map ----------------------------------------------------------------------- */

TEST(vehiclesOnTheMapAreInTheClassOfTheirModel) {
    const CatalogGroup *const standouts = placeListNamed("Standout Vehicles");
    const CatalogGroup *const parked = placeListNamed("Vehicle Spawns");
    CHECK(standouts != nullptr && parked != nullptr);
    if (standouts == nullptr || parked == nullptr) {
        return;
    }
    CHECK_EQUAL(standouts->entries.size(), 291);
    CHECK_EQUAL(parked->entries.size(), 399);
    constexpr struct {
        const char *name;
        const char *part;
    } cars[] = {
        {"Progen Seaspray Emerus", "Super Cars"},          {"Grotti Dolce Vita RSX #1", "Sports Cars"},
        {"Vapid Anarchist Dominator", "Muscle Cars"},      {"Vapid Murica Dominator", "Coupes and Compacts"}, /* an ASP */
        {"Vapid Peppermint Stanier", "Sedans"},            {"Pegassi Lustrous Toros", "SUVs"},
        {"Declasse Flamingo Bobcat", "Pickups"},           {"Vapid Wyman's '67 Dominator Buggy", "Off-Road"},
        {"Declasse Truther Burrito", "Vans"},              {"Maibatsu Donk Caddy", "Trucks and Service"},
        {"Hauners Ridgway", "Police and Military"},        {"Nagasaki Hung Carbos RS", "Motorcycles"},
        {"Tuff Immortal BMX", "Bicycles"},                 {"Seashark Hydroblast", "Boats"},
        {"Buckingham Love Fist Shamal", "Planes and Helicopters"},
        {"Declasse Pink Gin Tulip", "Others"}, /* there are a sedan and a muscle car, and nothing says which */
    };
    for (const auto &car : cars) {
        CHECK_EQUAL(std::string(partWith(*standouts, car.name)), std::string(car.part));
    }
    CHECK_EQUAL(std::string(partWith(*parked, "Decker Crake")), std::string("Planes and Helicopters"));
    CHECK_EQUAL(std::string(partWith(*parked, "Bombora S23")), std::string("Boats"));
    CHECK_EQUAL(std::string(partWith(*parked, "Endurex Aerobike")), std::string("Bicycles"));

    /* Few are left over, and no row says what the list says. */
    for (const CatalogGroup *const list : {standouts, parked}) {
        for (const CatalogGroup &part : placeParts) {
            if (part.entries.begin() >= list->entries.begin() && part.entries.begin() < list->entries.end()) {
                CHECK(std::string(part.name) != "Others" || part.entries.size() <= 7);
            }
        }
        for (const CatalogEntry &entry : list->entries) {
            CHECK(std::string_view(entry.name).find("Standout") == std::string_view::npos);
            CHECK(!std::string_view(entry.name).starts_with("Vehicle spawn"));
        }
    }
}

TEST(vehiclesOnTheMapAreFound) {
    test::start();
    CHECK_EQUAL(timesFound("seaspray emerus", "Progen Seaspray Emerus", "").inList, 1);
    CHECK_EQUAL(timesFound("standout", "Standout Vehicles (291)", "").inList, 1);
    CHECK_EQUAL(timesFound("vehicle spawns", "Vehicle Spawns (399)", "").inList, 1);
}

/* --- Wanted vehicles, and unique weapons --------------------------------------------------------- */

namespace {

/* As they were in 1.48.1. A mark or a saved place goes by the id. */
constexpr int32_t wantedIds[] = {
    2201, 3117, 3118, 3119, 3120, 3121, 3122, 3123, 3124, 3125, 3126, 3127, 3128, 3129, 3130, 3131, 3194, 3195, 3196,
    3197, 3198, 3199, 3200, 3201, 3202, 3203, 3204, 3205, 3206, 3207, 3208, 3209, 3210, 3211, 3225, 3226, 3337, 3338,
    3339, 3340, 3341, 3342, 3343, 3344, 3345, 3346, 3347, 3348, 3349, 3350, 3351, 4672, 4843,
};
constexpr int32_t uniqueWeaponIds[] = {
    3136, 3137, 3138, 3139, 3140, 3141, 3142, 3143, 3144, 3145, 3146, 3147, 3148, 3149, 3150, 3151, 3152, 3153, 3154,
    3155, 3156, 3157, 3158, 3159, 3160, 3161, 3162, 3163, 3164, 3165, 3167, 3168, 3169, 3193, 5118, 5119, 5120, 5121,
    5122, 5123, 5124, 5125, 5126, 5127, 5128, 5129, 5130, 5131, 5132, 5133, 5134, 5135, 5136, 5137, 5138, 5139, 5140,
    5141, 5142, 5143, 5144, 5145, 5146, 5147, 5149, 5150, 5151, 5152, 5153, 5154, 5155, 5156, 5157, 5158, 5159, 5160,
    5161, 5162, 5163, 5164, 5165, 5166, 5167, 5168, 5169, 5170, 5171, 5172, 5173, 5175, 5176, 5177, 5178, 5179, 5180,
    5181, 5182, 5183, 5184, 5185, 5186, 5187, 5188, 5189, 5190, 5191, 5192, 5193, 7404, 7405, 7406, 7962, 8002, 8003,
    8004, 8005, 8006, 9469, 9470, 9471, 9472, 9473, 9474, 9475, 9476, 9477, 9478, 9479, 9480, 9481, 9482, 9483, 9484,
    9485, 9486, 9487, 9488, 9489, 9490, 9491, 9492, 9493, 9494, 9495,
};

template <size_t size> void checkSameIds(const CatalogGroup *list, const int32_t (&before)[size]) {
    CHECK(list != nullptr);
    if (list == nullptr) {
        return;
    }
    std::multiset<int32_t> now;
    for (const CatalogEntry &entry : list->entries) {
        now.insert(static_cast<int32_t>(entry.id));
    }
    CHECK(now == std::multiset<int32_t>(std::begin(before), std::end(before)));
}

/* In lower case, and numbers by their value: "Bat #2" is before "Bat #10". */
std::string sortKey(const char *name) {
    std::string key;
    std::string digits;
    for (const char *at = name;; at++) {
        if (*at >= '0' && *at <= '9') {
            digits += *at;
            continue;
        }
        if (!digits.empty()) {
            key += '\x01' + std::string(8 - digits.size(), '0') + digits; /* before any letter */
            digits.clear();
        }
        if (*at == '\0') {
            return key;
        }
        key += *at >= 'A' && *at <= 'Z' ? static_cast<char>(*at | 0x20) : *at;
    }
}

} // namespace

TEST(wantedVehiclesAreSplitByWhoWantsThem) {
    const CatalogGroup *const wanted = placeListNamed("Wanted Vehicles");
    checkSameIds(wanted, wantedIds);
    if (wanted == nullptr) {
        return;
    }
    std::vector<std::pair<std::string, int32_t>> parts;
    for (const CatalogGroup &part : placeParts) {
        if (part.entries.begin() >= wanted->entries.begin() && part.entries.begin() < wanted->entries.end()) {
            parts.emplace_back(part.name, part.entries.size());
            for (int32_t i = 1; i < part.entries.size(); i++) {
                CHECK(sortKey(part.entries[i - 1].name) < sortKey(part.entries[i].name));
            }
        }
    }
    const std::vector<std::pair<std::string, int32_t>> expected = {
        {"Moses' Cars", 7}, {"Randy's Requests", 9}, {"Randy's Wish List", 18}, {"Wyman's Scans", 16}, {"Person Unknown", 3}};
    CHECK(parts == expected);
    CHECK_EQUAL(std::string(partWith(*wanted, "Karin '85 Futo")), std::string("Moses' Cars"));
    CHECK_EQUAL(std::string(partWith(*wanted, "Piccia Furia")), std::string("Randy's Requests"));
    CHECK_EQUAL(std::string(partWith(*wanted, "N1N Club")), std::string("Randy's Wish List"));
    CHECK_EQUAL(std::string(partWith(*wanted, "Riata, Carport")), std::string("Wyman's Scans"));
    CHECK_EQUAL(std::string(partWith(*wanted, "Rhino Tank, Mile Zero Air Station (approx.)")), std::string("Person Unknown"));
}

/* Their rows do not name the person any more. */
TEST(wantedVehiclesAreFoundByWhoWantsThem) {
    test::start();
    const std::string moses = "Places and collectibles: Moses' Cars"; /* the heading says whose they are */
    const std::string requests = "Places and collectibles: Randy's Requests";
    const std::string wishes = "Places and collectibles: Randy's Wish List";
    const std::string scans = "Places and collectibles: Wyman's Scans";
    CHECK_EQUAL(timesFound("moses", "Karin '85 Futo", moses).inList, 1);
    CHECK_EQUAL(timesFound("moses futo", "Karin '85 Futo", moses).inList, 1);
    CHECK_EQUAL(timesFound("moses car", "Western Nightblade", moses).inList, 1);
    CHECK_EQUAL(timesFound("randy", "Piccia Furia", requests).inList, 1);
    CHECK_EQUAL(timesFound("randy's wish list", "N1N Club", wishes).inList, 1);
    CHECK_EQUAL(timesFound("randy's wish list", "Piccia Furia", requests).inList, 0);
    CHECK_EQUAL(timesFound("wyman scan", "Riata, Carport", scans).inList, 1);
    CHECK_EQUAL(timesFound("moses", "Riata, Carport", scans).inList, 0);
}

TEST(uniqueWeaponsAreInOneListFromAToZ) {
    const CatalogGroup *const weapons = placeListNamed("Unique Weapons");
    checkSameIds(weapons, uniqueWeaponIds);
    if (weapons == nullptr) {
        return;
    }
    for (const CatalogGroup &part : placeParts) {
        CHECK(part.entries.begin() < weapons->entries.begin() || part.entries.begin() >= weapons->entries.end());
    }
    for (int32_t i = 1; i < weapons->entries.size(); i++) {
        const std::string before = weapons->entries[i - 1].name;
        CHECK_EQUAL(sortKey(before.c_str()) < sortKey(weapons->entries[i].name) ? "" : before, "");
    }
}

/* Saved when the weapons had parts and the wanted vehicles had none. */
TEST(aPlaceIsFoundWhenItsListGotPartsOrLostThem) {
    test::start();
    test::openMenu();
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("Places and collectibles"));
    const std::string list = "teleport/places_and_collectibles/";
    const auto opens = [](const std::string &path) {
        const OpenedRow row = openRow(RowPath(path.c_str()));
        return row && row.on.isSteady ? std::string(row.item->label()) : std::string();
    };
    const std::string weapons = list + "loot_and_weapons/unique_weapons/";
    CHECK_EQUAL(opens(weapons + "leonida_keys/n3136"), "Assassin Nipper .38");
    CHECK_EQUAL(opens(weapons + "all_of_them/n3136"), "Assassin Nipper .38");
    CHECK_EQUAL(opens(weapons + "n3136"), "Assassin Nipper .38");
    CHECK_EQUAL(opens(weapons + "leonida_keys/n99999"), "");
    CHECK_EQUAL(opens(list + "on_the_road/wanted_vehicles/n3346"), "Karin '85 Futo");
    CHECK_EQUAL(opens(list + "on_the_road/wanted_vehicles/wyman_s_scans/n3121"), "Riata, Carport");
}

/* A hotkey or a row of quick access from when the parts were regions. */
TEST(aPlaceThatWasSavedInAnotherPartIsStillFound) {
    test::start();
    const std::string list = "teleport/places_and_collectibles/";
    const auto opens = [](const std::string &path) {
        const OpenedRow row = openRow(RowPath(path.c_str()));
        return row && row.on.isSteady ? std::string(row.item->label()) : std::string();
    };
    test::openMenu();
    CHECK(test::choose("Teleport"));
    CHECK(test::choose("Places and collectibles"));
    std::string section;
    for (const PlaceSection &one : placeSections) {
        for (const CatalogGroup &group : one.groups) {
            section = std::string(group.name) == "Standout Vehicles" ? one.name : section;
        }
    }
    std::string id;
    for (const char letter : section) {
        const bool isPlain = (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z');
        id += isPlain ? static_cast<char>(letter | 0x20) : '_';
    }
    CHECK_EQUAL(opens(list + id + "/standout_vehicles/ambrosia/n3422"), "Benefactor Nightlight Schafer");
    CHECK_EQUAL(opens(list + id + "/standout_vehicles/super_cars/n3422"), "Benefactor Nightlight Schafer");
    CHECK_EQUAL(opens(list + id + "/standout_vehicles/others/n3422"), "Benefactor Nightlight Schafer");
    CHECK_EQUAL(opens(list + id + "/standout_vehicles/ambrosia/n5120"), ""); /* that is not a vehicle */
    CHECK_EQUAL(opens(list + id + "/standout_vehicles/ambrosia/n"), "");
}
