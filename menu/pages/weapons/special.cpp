#include "weapons/special.hpp"

using namespace ol;

namespace {

WeaponVariant room[mostWeaponVariants];
List<const WeaponVariant> variants;
CatalogEntry entries[mostWeaponVariants];
CatalogGroup groups[weaponKinds];

const WeaponVariant *variantOf(const CatalogEntry &entry) {
    for (const WeaponVariant &variant : variants) {
        if (variant.id == entry.id) {
            return &variant;
        }
    }
    return nullptr;
}

const char *gameNameOf(const CatalogEntry &entry) {
    const WeaponVariant *const variant = variantOf(entry);
    return variant != nullptr ? nameOf(*variant) : nullptr;
}

void choose(const CatalogEntry &entry) {
    const WeaponVariant *const variant = variantOf(entry);
    if (variant == nullptr) {
        return;
    }
    const Inventory inventory = Player::current().inventory();
    if (inventory.hasWeapon(variant->weapon)) {
        showHelp("You carry a weapon of this type already, and the game keeps only one. Drop that one first.");
        return;
    }
    if (!inventory.giveWeapon(*variant)) {
        showHelp("The game refused it. There may be no room for it.");
        return;
    }
    Scheduler::later({.seconds = 0.5F}, [weapon = variant->weapon] {
        const Inventory now = Player::current().inventory();
        if (now.hasWeapon(weapon)) {
            now.equip(weapon);
        } else {
            showHelp("The game did not add it.");
        }
    });
}

} // namespace

void openSpecialWeapons(Page &page) {
    static Catalog catalog;
    variants = weaponVariants(room);
    int32_t used = 0;
    int32_t groupCount = 0;
    for (int32_t kind = 0; kind < weaponKinds; kind++) {
        const int32_t first = used;
        for (const WeaponVariant &variant : variants) {
            const WeaponInfo *const info = infoOf(variant.weapon);
            if (info != nullptr && info->kind == static_cast<WeaponKind>(kind)) {
                entries[used++] = {.name = info->englishName, .id = variant.id, .picture = info->picture};
            }
        }
        if (used > first) {
            groups[groupCount++] = {.name = nameOf(static_cast<WeaponKind>(kind)),
                                    .icon = icons::gun,
                                    .entries = {&entries[first], used - first}};
        }
    }
    catalog = {.groups = {groups, groupCount},
               .choose = choose,
               .needs = needs<weaponVariantNeeds, Inventory::weaponNeeds>,
               .gameNameOf = gameNameOf};
    catalog.open(page);
}
