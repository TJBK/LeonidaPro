#pragma once

#include "ol/ol.hpp"

extern const ol::Page miscPage;

/* The overlay: the frame rate beside the minimap. */
extern const ol::Page overlayPage;
extern const ol::Feature overlayFeature;
/* Clean picture: takes away what the game puts over the picture. */
extern const ol::Page cleanPicturePage;
extern const ol::Feature cleanPictureFeature;

/* What it takes away now. The sliders for the same leave it alone meanwhile. */
bool isLensFlareGone();
bool isBloomGone();

/* Picture sliders: exposure, contrast and the other sliders of the photo editor, while you play. */
extern const ol::Page picturePage;
extern const ol::Feature pictureFeature;
void resetPicture();

/* Colours: ready looks, and more or less red, green and blue */
extern const ol::Page coloursPage;
extern const ol::Feature coloursFeature;
void resetColours();

/* HUD and map: whether the HUD stays, how the minimap looks, and the names of areas */
extern const ol::Page hudPage;
extern const ol::Feature hudFeature;
extern const ol::Feature areaNamesFeature;
void resetMinimap();

extern const ol::Feature frameLogFeature; /* how long the frames take, for the log */
