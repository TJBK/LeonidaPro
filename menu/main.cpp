#include "about/about.hpp"
#include "camera/camera.hpp"
#include "chaos/chaos.hpp"
#include "clothes/clothes.hpp"
#include "common/common.hpp"
#include "common/second_press.hpp"
#include "fitness/fitness.hpp"
#include "items/ground.hpp"
#include "items/items.hpp"
#include "misc/frame_rate.hpp"
#include "misc/minimap_shape.hpp"
#include "misc/misc.hpp"
#include "misc/resolution.hpp"
#include "misc/screen_effects.hpp"
#include "missions/missions.hpp"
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
#include "vehicle/handling.hpp"
#include "vehicle/plate.hpp"
#include "vehicle/stance.hpp"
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
#include "player/powers.hpp"
#include "vehicle/ufo.hpp"

#include "ol/ol.hpp"

/* The first page and the features in use. */

using namespace ol;

namespace {

/* Their switches change the game. */
const Feature *const switches[] = {&playerFeature, &weaponsFeature, &vehicleFeature, &worldFeature,
                                   &fitnessFeature, &movesFeature, &secretsFeature, &aimbotFeature,
                                   &recoilFeature, &snowFeature, &peopleFeature, &radioFeature,
                                   &handlingFeature};

/* These only change how it looks, so they come back after a load. */
const Feature *const viewSwitches[] = {&playerCameraFeature, &crashCameraFeature, &frameRateFeature,
                                       &cleanPictureFeature, &hudFeature, &areaNamesFeature};

/* Only the variables, so this also works before play has begun. */
void turnSwitchesOff() {
    for (const Feature *const feature : switches) {
        turnOff(*feature);
    }
    stopExplosiveShots(); /* a choice and no switch */
    forgetBodies();       /* numbers that would be written over those of the save */
}

void turnAllOff() {
    turnSwitchesOff();
    for (const Feature *const feature : viewSwitches) {
        turnOff(*feature);
    }
    resetPicture(); /* these three have numbers and choices */
    resetColours();
    resetMinimap();
    stopChaos();
    stopScreenEffect();
    giveWeatherBack();
    stopFlying();
    moves::stop();
    powers::stop();
    stopUfo();
    stopAutoDrive();
    stopHandling();
    turnVehicleDevicesOff();
    hasConvoy = false;
    changeConvoy();
    resetCamera();
    returnTies();
    stopEveryCar();
    snowfall = 0;
    trafficPercent = densityRange.max;
    peoplePercent = densityRange.max;
    stopTeleportHelpers();
    stopWayToMission();
    stopUnlocking();
}

constexpr Item items[] = {
    Submenu("Player", playerPage).icon(icons::person),
    Submenu("Fitness and relationship", fitnessPage).icon(icons::heart),
    Submenu("Clothes and looks", clothesPage).icon(icons::hanger),
    Submenu("Money", moneyPage).icon(icons::moneyBox),
    Submenu("Weapons", weaponsPage).icon(icons::gun),
    Submenu("Items", itemsPage).icon(icons::backpack),
    Submenu("Vehicles", vehiclePage).icon(icons::car),
    Submenu("Teleport", teleportPage).icon(icons::pin),
    Submenu("Unlock collectibles", unlockPage)
        .icon(icons::lock)
        .about("The game marks them as found, and you stay where you are. Cannot be undone."),
    Submenu("Missions", missionsPage)
        .icon(icons::trophy)
        .about("Which are open, done or locked, and the way to their start."),
    Submenu("People", peoplePage).icon(icons::people),
    Submenu("World", worldPage).icon(icons::umbrella),
    Submenu("Chaos", chaosPage).icon(icons::bomb),
    Submenu("Camera", cameraMenuPage).icon(icons::cctv),
    Submenu("Display and sound", miscPage).icon(icons::screen).about("60 FPS, resolution, the picture, the HUD and minimap, the overlay and the radio."),
    Submenu("Quick access", quickAccessPage)
        .icon(icons::star)
        .about("Your own page with rows from anywhere. Triangle on a row adds it."),
    Submenu("Settings", settingsPage).icon(icons::toolbox),
    Action("Turn everything off",
           [] {
               turnAllOff();
               showHelp("Everything is off.");
           })
        .icon(icons::cross),
    Submenu("About", aboutPage).icon(icons::starWrench),
};

constexpr Page mainPage = {.title = "Main Menu", .items = items};

/* For who wants to be sure that an option that crashes the game does not come back and crash it again. */
constexpr Setting startSettings[] = {{"start_all_off", startsAllOff, false}};

constexpr Events startEvents = {.playEnded = SecondPress::forgetAll};

const Feature startFeature = {.settings = startSettings, .init = [] {
                                  if (startsAllOff) {
                                      turnSwitchesOff();
                                  }
                              },
                              .events = &startEvents};

const Feature *const features[] = {
    &startFeature, /* the first, so that no other feature sees a switch on */
    &playerFeature, &weaponsFeature, &vehicleFeature, &teleportFeature,   &moneyFeature,
    &peopleFeature, &worldFeature,   &chaosFeature,   &quickWheelFeature, &overlayFeature,
    &quickAccessFeature, &hotkeysFeature, &pinsFeature,
    &powersFeature, &ufoFeature, &fitnessFeature, &itemsFeature,  &ground::feature, &dropFeature, &rangesFeature, &movesFeature,   &secretsFeature,
    &unlockFeature, &garageFeature, &radioFeature, &aimbotFeature, &recoilFeature, &snowFeature,
    &cameraFeature, &playerCameraFeature, &crashCameraFeature, &shakeFeature, &frameRateFeature,
    &resolutionFeature, &densityFeature, &huntingFeature, &autoDriveFeature, &bodyShapeFeature, &streetClothesFeature, &frameLogFeature, &missionsFeature,
    &cleanPictureFeature, &pictureFeature, &coloursFeature, &hudFeature, &minimapShapeFeature, &areaNamesFeature, &screenEffectsFeature,
    &handlingFeature, &stanceFeature, &plateFeature, &aboutFeature,
};

} // namespace

const MenuDefinition ol::menuDefinition = {.firstPage = mainPage, .features = features, .turnOff = [] {
    turnAllOff();
    radioVolume = radioVolumeRange.initial; /* a control of the game, which the next version adds again */
}};
