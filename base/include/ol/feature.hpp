#pragma once

#include "ol/events.hpp"
#include "ol/menu.hpp"
#include "ol/settings.hpp"

namespace ol {

/*
 * Something the menu does besides showing its pages. Every hook is optional and runs on the game's
 * script thread, where natives can be called, unless it says otherwise. Keep them short: the game waits
 * for them.
 */
struct Feature {
    List<const Setting> settings;

    void (*init)() = nullptr;       /* once, after the settings are loaded */
    void (*background)() = nullptr; /* every frame, also in loading screens, before `frame` */
    void (*frame)() = nullptr;      /* every frame while the player is in control */
    const Events *events = nullptr; /* when something happens, such as a death: see events.hpp */

    /* These run on the game's render thread, where gfx.hpp works and natives cannot be called. */
    void (*render)() = nullptr;  /* each time the game draws its HUD */
    void (*hudGone)() = nullptr; /* the HUD went, with every object that was opened or made in it */

    /* The menu makes room for another version while the HUD stays. Take what `render` made out of it. */
    void (*leaveHud)() = nullptr;

    /* The same, on the script thread, after everything was turned off: whether there is still something to undo, such as a
     * sound or a borrowed outfit. The other version waits for that. */
    bool (*isBusy)() = nullptr;
};

/* What the menu is made of. */
struct MenuDefinition {
    const Page &firstPage;
    List<const Feature *const> features;
    void (*turnOff)() = nullptr; /* ends all that the player started, before another version of the menu comes */
};

/* Provided by menu/main.cpp. */
extern const MenuDefinition menuDefinition;

} // namespace ol
