#include "core/outfit_keeper.hpp"

#include "core/person_look.hpp"

namespace ol {

namespace {

struct Kept {
    Person person;
    Outfit original;
    Outfit edited;
};

constexpr int32_t mostKept = 32;

Kept kept[mostKept];
int32_t oldest;

Outfit wornBy(const Person &person) {
    const uintptr_t look = detail::lookOf(person);
    if (look == 0 || memory::read<uint32_t>(look + offsetof(detail::Look, outfitCount)) == 0) {
        return {};
    }
    const uintptr_t outfits = memory::readPointer(look + offsetof(detail::Look, outfits));
    const uintptr_t worn = outfits ? memory::readPointer(outfits) : 0;
    if (worn == 0) {
        return {};
    }
    const Outfit outfit = {
        .id = memory::read<uint64_t>(worn + offsetof(detail::WornOutfit, id)),
        .variant = memory::read<uint32_t>(worn + offsetof(detail::WornOutfit, variant)),
    };
    return outfit && outfit.isLoaded() ? outfit : Outfit();
}

Kept *keptFor(const Person &person) {
    for (Kept &entry : kept) {
        if (entry.original && entry.person == person) {
            return &entry;
        }
    }
    return nullptr;
}

void release(Kept &entry) {
    if (entry.original) {
        entry.original.release();
    }
    entry = {};
}

Kept &freeEntry() {
    for (Kept &entry : kept) {
        if (!entry.original) {
            return entry;
        }
    }
    const List<Kept> all = kept;
    Kept &entry = all[oldest];
    oldest = (oldest + 1) % mostKept;
    release(entry);
    return entry;
}

} // namespace

void keepOutfitOf(const Person &person, const Outfit &edited) {
    const Outfit worn = wornBy(person);
    if (Kept *const entry = keptFor(person)) {
        if (!worn || worn == entry->edited) {
            entry->edited = edited;
            return;
        }
        release(*entry); /* the game dressed them in the meantime */
    }
    if (worn) {
        worn.load();
        freeEntry() = {.person = person, .original = worn, .edited = edited};
    }
}

void releaseOutfitOf(const Person &person) {
    if (Kept *const entry = keptFor(person)) {
        release(*entry);
    }
}

void updateOutfits() {
    for (Kept &entry : kept) {
        if (entry.original && !entry.person) {
            release(entry);
        }
    }
}

/* The game has unloaded everything by itself. */
void resetOutfits() {
    for (Kept &entry : kept) {
        entry = {};
    }
    oldest = 0;
}

} // namespace ol
