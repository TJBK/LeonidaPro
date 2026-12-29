#pragma once

#include "ol/ol.hpp"

/* The cars that Moses, Randy and Wyman ask for. */

struct WantedCar {
    const char *name; /* with a verb, as the lists of vehicles have the bare name */
    ol::VehicleModel model;
    ol::VehicleVariant look; /* the one that the game has for whoever wants it */
};

struct CarBuyer {
    const char *name;
    ol::List<const WantedCar> cars;
};

extern const ol::List<const CarBuyer> carBuyers;

extern const ol::Page wantedCarsPage;
