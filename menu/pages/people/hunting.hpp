#pragma once

#include "ol/ol.hpp"

/* The animals of Bret Vogel's 15 decks at Killtelligence Provisions. */

enum class Hunt : uint8_t {
    Small,  /* a small game rifle, or little is left to sell */
    Medium,
    Large,
    Pickup, /* large, and Bret fetches it once it was photographed */
};

struct DeckAnimal {
    const char *name;
    uint64_t model;
    uint32_t outfit; /* what makes it the one Bret wants, such as a black fur. 0 when there is only one. */
    Hunt hunt;
};

struct Deck {
    const char *name;
    ol::List<const DeckAnimal> animals;
};

extern const ol::List<const Deck> decks;

/* Whether it stands still for the player, so that nothing else should change what it notices. */
bool isHuntingAnimal(const ol::Person &person);

extern const ol::Page huntingPage;
extern const ol::Feature huntingFeature;
