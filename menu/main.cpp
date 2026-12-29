#include "about/about.hpp"
#include "camera/camera.hpp"
#include "chaos/chaos.hpp"
#include "clothes/clothes.hpp"
#include "common/common.hpp"
#include "fitness/fitness.hpp"
#include "items/ground.hpp"
#include "items/items.hpp"
#include "misc/frame_rate.hpp"
#include "misc/misc.hpp"
#include "misc/resolution.hpp"
#include "money/money.hpp"
#include "people/hunting.hpp"
#include "people/people.hpp"
#include "player/player.hpp"
#include "radio/radio_options.hpp"
#include "radio/radio_page.hpp"
#include "settings/settings.hpp"
#include "teleport/teleport.hpp"
#include "teleport/unlock.hpp"
#include "vehicle/garage.hpp"
#include "vehicle/vehicle.hpp"
#include "weapons/drop.hpp"
#include "weapons/ranges.hpp"
#include "weapons/recoil.hpp"
#include "weapons/weapons.hpp"
#include "world/density.hpp"
#include "world/secrets.hpp"
#include "world/snow.hpp"
#include "world/world.hpp"
#include "player/moves.hpp"

#include "ol/ol.hpp"

/* The first page and the features in use. */

using namespace ol;

namespace {

const Feature *const switches[] = {&playerFeature, &weaponsFeature, &vehicleFeature, &worldFeature, &chaosFeature,
                                   &fitnessFeature, &movesFeature, &secretsFeature, &aimbotFeature, &recoilFeature,
                                   &snowFeature, &playerCameraFeature, &crashCameraFeature, &frameRateFeature,
                                   &peopleFeature};

void turnAllOff() {
    for (const Feature *const feature : switches) {
        turnOff(*feature);
    }
    stopFlying();
    moves::stop();
    stopAutoDrive();
    turnVehicleDevicesOff();
    hasConvoy = false;
    changeConvoy();
    stopExplosiveShots();
    resetCamera();
    turnOff(radioFeature);
    stopEveryCar();
    snowfall = 0;
    trafficPercent = densityRange.max;
    peoplePercent = densityRange.max;
    stopTeleportHelpers();
    stopUnlocking();
    showHelp("Everything is off.");
}

constexpr Item items[] = {
    Submenu("Player", playerPage).icon(icons::person),
    Submenu("Fitness and relationship", fitnessPage).icon(icons::heart),
    Submenu("Weapons", weaponsPage).icon(icons::gun),
    Submenu("Items", itemsPage).icon(icons::backpack),
    Submenu("Clothes and looks", clothesPage).icon(icons::hanger),
    Submenu("Vehicles", vehiclePage).icon(icons::car),
    Submenu("Teleport", teleportPage).icon(icons::pin),
    Submenu("Unlock collectibles", unlockPage)
        .icon(icons::lock)
        .about("The game marks them as found, and you stay where you are. Cannot be undone."),
    Submenu("Money", moneyPage).icon(icons::moneyBox),
    Submenu("People", peoplePage).icon(icons::people),
    Submenu("World", worldPage).icon(icons::umbrella),
    Submenu("Camera", cameraMenuPage).icon(icons::cctv),
    Submenu("Chaos", chaosPage).icon(icons::bomb),
    Submenu("Quick access", quickAccessPage)
        .icon(icons::star)
        .about("Your own page with rows from anywhere. Triangle on a row adds it."),
    Submenu("Quick wheel", quickWheelPage).icon(icons::joystick).about("Triangle on a row puts it on the wheel."),
    Submenu("Display and sound", miscPage).icon(icons::screen).about("60 FPS, resolution, the overlay and the radio."),
    Submenu("Settings", settingsPage).icon(icons::toolbox),
    Action("Turn everything off", turnAllOff).icon(icons::cross),
    Submenu("About", aboutPage).icon(icons::starWrench),
};

constexpr Page mainPage = {.title = "Main Menu", .items = items};

const Feature *const features[] = {
    &playerFeature, &weaponsFeature, &vehicleFeature, &teleportFeature,   &moneyFeature,
    &peopleFeature, &worldFeature,   &chaosFeature,   &quickWheelFeature, &overlayFeature,
    &quickAccessFeature, &hotkeysFeature, &pinsFeature,
    &fitnessFeature, &itemsFeature,  &ground::feature, &dropFeature, &rangesFeature, &movesFeature,   &secretsFeature,
    &unlockFeature, &garageFeature, &radioFeature, &aimbotFeature, &recoilFeature, &snowFeature,
    &cameraFeature, &playerCameraFeature, &crashCameraFeature, &shakeFeature, &frameRateFeature,
    &resolutionFeature, &densityFeature, &huntingFeature, &autoDriveFeature, &bodyShapeFeature, &frameLogFeature, &aboutFeature,
};

} // namespace

const MenuDefinition ol::menuDefinition = {.firstPage = mainPage, .features = features};
