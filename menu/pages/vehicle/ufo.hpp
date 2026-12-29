#pragma once

#include "vehicle/shell.hpp"

#include "ol/ol.hpp"

/* A saucer to fly: a helicopter that nobody sees, with the saucer around it, which the menu moves itself. The saucer
 * around it is from OpenLeonidaMenu (MIT). */

/* Brings it and puts the player in, or puts it around the helicopter they are in. */
void callUfo();

/* It is a helicopter again, on the ground when that is near. */
void leaveUfo();

/* The same without a word, also while it is still on its way. */
void stopUfo();

extern const ol::Feature ufoFeature;

/* To get one and leave it, how high it sits, and the light on it. */
extern const ol::Page ufoPage;

inline constexpr auto ufoNeeds =
    ol::listOf<Shell::needs, ol::Player::enterNeeds, ol::Entity::moveNeeds, ol::natives::entityFreeze,
               ol::natives::entitySetVelocity, ol::natives::entityHeight, ol::natives::vehicleStartEngine,
               ol::natives::vehicleKeepEngine, ol::addresses::cameraForward>;
