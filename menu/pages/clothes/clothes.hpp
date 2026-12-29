#pragma once

#include "ol/ol.hpp"

/* Clothes, hair, make-up and tattoos for the player, piece by piece. */
extern const ol::Page clothesPage;

/* The fat and muscle of the player, which the game wears like clothes. */
extern const ol::Page bodyShapePage;
extern const ol::Feature bodyShapeFeature;

/* Hats, glasses, masks, ties and more that only people in the street have. */
extern ol::Page streetClothesPage;
extern const ol::Feature streetClothesFeature;

/* Takes off the ties that the menu borrowed for the player. */
void returnTies();

/* Who the player is: 0 for Lucia, 1 for Jason, or -1 for anybody else. */
int32_t storyPersonNow();

/* The rows of one list of clothes at a time, as they take a lot of memory. */
namespace clothesRows {

inline constexpr int32_t labelSize = 128; /* a letter may take 3 bytes, as in Japanese */

extern const ol::Page *owner; /* the first page of those that use them now */
extern ol::ClothesPiece pieces[ol::mostClothesInSlot];
extern ol::Item rows[ol::mostClothesInSlot];
extern char labels[ol::mostClothesInSlot][labelSize];

} // namespace clothesRows
