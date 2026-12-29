#include "missions/wanted_cars.hpp"

#include "common/common.hpp"
#include "teleport/place_list.hpp"
#include "teleport/teleport.hpp"
#include "vehicle/vehicle.hpp"

using namespace ol;

namespace {

constexpr VehicleModel model(const char *name) {
    return static_cast<VehicleModel>(hashOf(name));
}

/* From the game's own table of looks: "mechanic order list", "export list" and "project cars". The Yosemite 1500 and
 * the Thrax have none, so they come with any look. Who wants what is from two guides, which agree. */
// clang-format off
// NOLINTBEGIN(modernize-use-designated-initializers): in the order of the fields
constexpr WantedCar forMoses[] = {
    {"Get the '95 Hellion", model("hellion"), {0x2ea816e5, VehicleVariant::whole}},
    {"Get the '77 Bandito", model("bandito"), {0x81c70484, VehicleVariant::whole}},
    {"Get the '82 Crawler", model("crawler"), {0x2f19afe0, VehicleVariant::whole}},
    {"Get the '74 Vamos", model("vamos"), {0xe0e0a91, VehicleVariant::whole}},
    {"Get the Yosemite 1500", model("yosemite1500"), {}},
    {"Get the '85 Futo", model("futo"), {0xc1558826, VehicleVariant::whole}},
    {"Get the Nightblade", model("nightblade2"), {0xe559a969, VehicleVariant::whole}},
};
/* Randy's have four stages of the same car. The first is taken to be the one that nobody worked on yet. */
constexpr WantedCar requests[] = {
    {"Get the Paragon", model("paragon"), {0x5f4f9bb8, VehicleVariant::whole}},
    {"Get the Banshee", model("banshee"), {0x218bb153, VehicleVariant::whole}},
    {"Get the Gauntlet Hellfire", model("gauntlet4"), {0xf8a91c46, VehicleVariant::whole}},
    {"Get the Zorrusso", model("zorrusso"), {0xb429a9f, VehicleVariant::whole}},
    {"Get the Coquette D10", model("coquette4"), {0xa40247ce, VehicleVariant::whole}},
    {"Get the '96 Infernus", model("infernus2"), {0xefb8f939, VehicleVariant::whole}},
    {"Get the Tempesta", model("tempesta"), {0x125851a7, VehicleVariant::whole}},
    {"Get the Vitello", model("vitello"), {0xebb192e6, VehicleVariant::whole}},
    {"Get the Furia", model("furia"), {0xb8281d14, VehicleVariant::whole}},
    {"Get the '64 Mamba GT", model("mambagt"), {0x862cda28, VehicleVariant::whole}},
    {"Get the Thrax", model("thrax"), {}},
};
constexpr WantedCar wishes[] = {
    {"Get the Baller ST-D", model("baller8"), {0x89eb0089, VehicleVariant::whole}},
    {"Get the Jubilee", model("jubilee"), {0x658f1a66, VehicleVariant::whole}},
    {"Get the Windsor Drop", model("windsor2"), {0x663d5986, VehicleVariant::whole}},
    {"Get the Carbonizzare", model("carbonizzare"), {0x5ca352a6, VehicleVariant::whole}},
    {"Get the Itali RSX", model("italirsx"), {0x1604d649, VehicleVariant::whole}},
    {"Get the Dubsta", model("dubsta"), {0x686a5100, VehicleVariant::whole}},
    {"Get the Jugular", model("jugular"), {0xfef2cb4c, VehicleVariant::whole}},
    {"Get the Toros", model("toros"), {0xc4d6d8ef, VehicleVariant::whole}},
    {"Get the Growler", model("growler"), {0xf951f55e, VehicleVariant::whole}},
    {"Get the Neon", model("neon"), {0x1f6c1989, VehicleVariant::whole}},
    {"Get the Cypher", model("cypher"), {0xaf6c436d, VehicleVariant::whole}},
};
constexpr WantedCar forWyman[] = {
    {"Get a '67 Transgressor to scan", model("transgressor"), {0xcad4df57, VehicleVariant::whole}},
    {"Get a '70 Riata to scan", model("riataclassic"), {0x459c52d, VehicleVariant::whole}},
    {"Get a '64 Mamba GT to scan", model("mambagt"), {0x9703cc21, VehicleVariant::whole}},
    {"Get a Reynolds Kit Car to scan", model("wymankitcar"), {0x59445280, VehicleVariant::whole}},
};
// NOLINTEND(modernize-use-designated-initializers)
// clang-format on

constexpr CarBuyer buyers[] = {
    {"Moses", forMoses},
    {"Randy's requests", requests},
    {"Randy's wish list", wishes},
    {"Wyman", forWyman},
};

/* --- Getting them ------------------------------------------------------------------------------ */

void get(const Item &item) {
    const WantedCar &car = item.context<WantedCar>();
    spawnVehicle(car.model, {}, car.look);
}

template <int32_t size> struct Rows {
    Item items[size];
};

template <int32_t size> constexpr Rows<size> rowsOf(const WantedCar (&cars)[size]) {
    Rows<size> rows;
    for (int32_t i = 0; i < size; i++) {
        rows.items[i] = Action(cars[i].name, get).with(&cars[i]).needs(needs<vehicleNeeds>);
    }
    return rows;
}

constexpr Rows rowsForMoses = rowsOf(forMoses);
constexpr Rows rowsForRequests = rowsOf(requests);
constexpr Rows rowsForWishes = rowsOf(wishes);
constexpr Rows rowsForWyman = rowsOf(forWyman);

constexpr Page mosesPage = {.title = "Cars for Moses", .items = rowsForMoses.items};
constexpr Page requestsPage = {.title = "Cars for Randy", .items = rowsForRequests.items};
constexpr Page wishesPage = {.title = "Randy's wish list", .items = rowsForWishes.items};
constexpr Page wymanPage = {.title = "Cars for Wyman", .items = rowsForWyman.items};

/* --- Where they are ---------------------------------------------------------------------------- */

/* One list of the places at a time, as only one page is open. */
constexpr int32_t mostPlaces = 24;
Item placeRows[mostPlaces];

void go(const Item &item) {
    goToPlace(item.context<CatalogEntry>().id);
}

void openSpots(const Page &page);

constexpr Page spotsPage(const char *title) {
    return {.title = title, .opened = openSpots};
}

/* The titles are the names of the parts in the list of places. */
Page spotPages[] = {spotsPage("Moses' Cars"), spotsPage("Randy's Requests"), spotsPage("Randy's Wish List"),
                    spotsPage("Wyman's Scans")};

void openSpots(const Page &page) {
    Page &shown = spotPages[&page - spotPages];
    int32_t used = 0;
    for (const CatalogGroup &part : placeParts) {
        if (!sameText(part.name, shown.title)) {
            continue;
        }
        for (const CatalogEntry &entry : part.entries) {
            if (used < mostPlaces) {
                placeRows[used++] =
                    Action(entry.name, go).icon(icons::pin).with(&entry).needs(needs<Player::teleportNeeds>);
            }
        }
    }
    shown.items = {placeRows, used};
}

/* --- The page ---------------------------------------------------------------------------------- */

template <uint64_t place> void goTo() {
    goToPlace(place);
}

constexpr uint64_t mosesShop = 4931; /* in the list of places: his Sultan, next to the shop */
constexpr uint64_t randysShowroom = 3331;
constexpr uint64_t wymansYard = 1117;

constexpr Item items[] = {
    Section("Get the car they want"),
    Submenu("Cars for Moses", mosesPage).icon(icons::carKey).about("The seven he orders. Each one stands in one place in the world."),
    Submenu("Cars for Randy", requestsPage)
        .icon(icons::carSport)
        .about("The eleven he asks for himself. Each one stands in one place, the Mamba GT and the Thrax only after he calls."),
    Submenu("Cars on Randy's wish list", wishesPage)
        .icon(icons::carSport)
        .about("The eleven that you may find anywhere."),
    Submenu("Cars for Wyman to scan", wymanPage)
        .icon(icons::car)
        .about("He wants scans of these four. Get out and scan it with the phone."),
    Section("Go to them first, then get the car there"),
    Action("Go to Moses' shop", goTo<mosesShop>).icon(icons::pin).needs(needs<Player::teleportNeeds>),
    Action("Go to Randy's showroom", goTo<randysShowroom>).icon(icons::pin).needs(needs<Player::teleportNeeds>),
    Action("Go to Wyman's yard", goTo<wymansYard>).icon(icons::pin).needs(needs<Player::teleportNeeds>),
    Section("Where the game has them"),
    Submenu("Spots of Moses' cars", spotPages[0]).icon(icons::pin),
    Submenu("Spots of Randy's requests", spotPages[1]).icon(icons::pin),
    Submenu("Spots of Randy's wish list", spotPages[2]).icon(icons::pin),
    Submenu("Spots of Wyman's scans", spotPages[3]).icon(icons::pin),
};

} // namespace

const List<const CarBuyer> carBuyers = buyers;

const Page wantedCarsPage = {.title = "Cars people want", .items = items};
