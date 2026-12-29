#pragma once

#include "ol/ol.hpp"

#include "radio/radio_abi.hpp"

/* How loud the game plays one of its kinds of sound, such as all helicopters:
 *
 *     SoundVolume helicopters("vehicles_helis");
 *     helicopters.set(0.0F);
 *
 * From OpenLeonidaMenu (MIT). */
class SoundVolume {
  public:
    explicit constexpr SoundVolume(const char *kind) : kind_(ol::textKeyOf(kind)) {}

    /* From 0 to 1. */
    void set(float volume);

    /* As loud as the game wants it again. */
    void reset();

    static constexpr auto needs = ol::listOf<menu::addresses::soundCategories, menu::addresses::soundControlAdd,
                                             menu::addresses::soundControlRemove>;

  private:
    bool add();

    uint32_t kind_;
    menu::detail::SoundControl *control_ = nullptr;
    float applied_ = 1.0F;
    bool hasFailed_ = false;
};
