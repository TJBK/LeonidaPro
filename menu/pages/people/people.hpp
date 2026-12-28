#pragma once

#include "ol/ol.hpp"

extern const ol::Page peoplePage;
extern const ol::Feature peopleFeature;

/* Bodyguards who drive behind the player in their own vehicles. */
extern bool hasConvoy;
void changeConvoy();
void updateConvoy(ol::List<const ol::Person> guards);

inline constexpr auto convoyNeeds =
    ol::listOf<ol::vehicleNeeds, ol::Person::enterNeeds, ol::Person::followNeeds, ol::Entity::removeNeeds,
               ol::Entity::invincibleNeeds, ol::Entity::velocityNeeds, ol::Vehicle::seatNeeds, ol::natives::entityMove,
               ol::natives::entitySetHeading, menu::natives::pedLeaveVehicle, menu::natives::pedFollowVehicle,
               menu::natives::pedDriverSkill>;
