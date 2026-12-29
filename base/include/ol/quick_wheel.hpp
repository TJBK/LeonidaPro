#pragma once

#include "ol/feature.hpp"

/*
 * The quick wheel: up to eight rows of the menu around the middle of the screen, to use one without opening the menu.
 * The player fills it with Triangle on a row (see shortcuts.hpp), holds R3 and a direction button to see it, points
 * with the right stick and lets go of the button. Circle closes it without using anything. To have it in a menu, list
 * the feature and link the page:
 *
 *     const Feature *const features[] = {&quickWheelFeature, ...};
 *     Submenu("Quick wheel", quickWheelPage),
 *
 * A row does there what Cross does with it in the menu. Rows that only show something and plain numbers cannot go on
 * it.
 */

namespace ol {

extern const Feature quickWheelFeature;
extern const Page quickWheelPage;

/* Whether it is on the screen. The game goes on, without the right stick. */
bool isQuickWheelOpen();

} // namespace ol
