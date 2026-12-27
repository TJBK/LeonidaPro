#pragma once

#include "core/owned_item.hpp"
#include "core/request.hpp"
#include "ol/inventory.hpp"
#include "ol/memory.hpp"
#include "ol/weapon_part.hpp"

/* Changes to what somebody has, where the place of each item matters. */

namespace ol {

/* Scripts mark each change with a class, of which the game only looks at the id. */
struct ChangeClass {
    uint64_t unknown[2];
    uint64_t id;
};

inline constexpr ChangeClass additionClass = {.unknown = {}, .id = 0xd21b3990df027728};
inline constexpr ChangeClass removalClass = {.unknown = {}, .id = 0x5c1d1191fbc36cf7};

struct Addition {
    const ChangeClass *type = &additionClass;
    uint32_t reason = customised;
    uint32_t unknown1[6] = {};
    uint32_t item = 0;
    int32_t amount = 1;
    ScriptId parent = {};
    WeaponSlot slot = WeaponSlot::None;
    uint32_t unknown2[2] = {};
    uintptr_t unknown3 = 0;
};

struct Removal {
    const ChangeClass *type = &removalClass;
    uint32_t reason = customised;
    uint32_t unknown[2] = {};
    uint32_t item = 0;
    ScriptId id = {};
    int64_t amount = 1;
};

static_assert(offsetof(Addition, item) == 0x24, "changes must match the game");
static_assert(offsetof(Addition, slot) == 0x3c, "changes must match the game");
static_assert(sizeof(Addition) == 0x50, "changes must match the game");
static_assert(offsetof(Removal, id) == 0x18, "changes must match the game");
static_assert(sizeof(Removal) == 0x30, "changes must match the game");

/* Several changes that the game makes together, or not at all. */
class InventoryChange {
  public:
    explicit InventoryChange(const Entity &owner) {
        if (const InventoryData *all = Inventory(owner).data(); all && areKnown(needs<Gun::partNeeds>)) {
            number_ = natives::inventoryChangeBegin.call<int32_t>(all->owner, customised, -1);
        }
    }

    /* Puts a new item in a slot of one that is there. */
    void add(uint32_t item, const OwnedItem &holder, WeaponSlot slot) {
        static Addition change;
        if (number_ >= 0) {
            change = {.item = item, .parent = scriptIdOf(holder), .slot = slot};
            natives::inventoryChangeAdd.call(number_, &change);
            isEmpty_ = false;
        }
    }

    void remove(const OwnedItem &item) {
        static Removal change;
        if (number_ >= 0) {
            change = {.item = itemOf(item), .id = scriptIdOf(item)};
            natives::inventoryChangeAdd.call(number_, &change);
            isEmpty_ = false;
        }
    }

    /* Returns false when the game refuses. */
    [[nodiscard]] bool commit() const {
        if (number_ < 0) {
            return false;
        }
        const auto request = natives::inventoryChangeCommit.call<uint32_t>(number_);
        return isEmpty_ || isAccepted(request);
    }

  private:
    bool isEmpty_ = true;
    int32_t number_ = -1;
};

} // namespace ol
