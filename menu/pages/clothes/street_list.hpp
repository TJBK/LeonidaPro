#pragma once

#include "ol/ol.hpp"

/* What only people in the street have, and no shop. The game always knows these pieces, so they work like its other clothes. */

struct StreetPiece {
    uint32_t id;
    uint32_t like = 0;   /* clothes from a shop whose name fits, or 0 */
    uint32_t colour = 0; /* clothes from a shop with the same pattern, whose colour fits too, or 0 */
};

struct StreetKind {
    const char *name;
    const char *one; /* for pieces without a name */
    ol::ClothesSlot slot;
    ol::List<const StreetPiece> women;
    ol::List<const StreetPiece> men;
};

inline constexpr int32_t streetKindCount = 24;
ol::List<const StreetKind> streetKinds();
