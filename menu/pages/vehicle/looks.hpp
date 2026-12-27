#pragma once

#include "ol/ol.hpp"

/* A ready-made version of a vehicle: its paint, wheels and other parts. */
struct VehicleLook {
    const char *name = "";
    ol::VehicleVariant variant;
};

/* All versions of one model. */
ol::List<const VehicleLook> looksOf(uint64_t model);

enum class VersionGroup : uint8_t { Special, Police, Military };

/* A version that is in the list of vehicles by its own name. */
struct NamedVersion {
    const char *name = "";
    uint64_t model = 0;
    ol::VehicleVariant variant;
    VersionGroup group = VersionGroup::Special;
};

ol::List<const NamedVersion> namedVersions();
