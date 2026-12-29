#include "common/picture_change.hpp"

using namespace ol;

const PictureChange *findPictureChange(uint32_t name) {
    struct Entry {
        uint32_t name;
        uint32_t padding;
        const PictureChange *change;
    };
    const uintptr_t table = menu::addresses::pictureChanges.get();
    const auto *const entries = reinterpret_cast<const Entry *>(memory::readPointer(table));
    int32_t low = 0;
    int32_t high = entries ? memory::read<uint16_t>(table + sizeof(uintptr_t)) : 0;
    while (low < high) {
        const int32_t middle = (low + high) / 2;
        const auto entry = memory::read<Entry>(reinterpret_cast<uintptr_t>(&entries[middle]));
        if (entry.name == name) {
            const auto place = reinterpret_cast<uintptr_t>(entry.change);
            return memory::isReadable(place, sizeof(PictureChange)) ? entry.change : nullptr;
        }
        if (entry.name < name) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return nullptr;
}

/* Returns its bit among those that are shown. The game does not add one twice. */
uint64_t ShownChange::show() const {
    using Add = uint64_t(uint32_t name, bool again, float strength);
    auto *const add = menu::addresses::pictureChangeAdd.function<Add>();
    return add ? add(name_, true, 1.0F) : 0;
}

void ShownChange::update(bool on) {
    if (on) {
        show();
    } else if (isShown_) {
        const uint64_t place = show(); /* it tells which one it is */
        const uintptr_t shown = menu::addresses::pictureChangesShown.get();
        memory::write<uint64_t>(shown, memory::read<uint64_t>(shown) & ~place);
    }
    isShown_ = on;
}

/* --- Borrowed ones --------------------------------------------------------------------------- */

BorrowedChange::Number *BorrowedChange::find() const {
    const PictureChange *const change = findPictureChange(name_);
    if (!change || size_ > most || change->count != size_) {
        return nullptr;
    }
    const auto place = reinterpret_cast<uintptr_t>(change->numbers);
    return memory::isReadable(place, sizeof(Number) * size_) ? change->numbers : nullptr;
}

void BorrowedChange::reset() {
    shown_ = ShownChange(name_);
    isKept_ = isLent_ = false;
    isNew_ = true;
}

void BorrowedChange::show(const Number *numbers, uint32_t count) {
    Number *const own = find();
    if (!own) {
        shown_.update(false);
        return;
    }
    if (own[0].id != numbers[0].id) {
        isKept_ = memory::readBytes(reinterpret_cast<uintptr_t>(own), kept_, sizeof(Number) * size_);
        if (!isKept_) {
            return;
        }
    }
    for (uint32_t i = 0; i < size_; i++) {
        memory::write<Number>(reinterpret_cast<uintptr_t>(&own[i]), numbers[i < count ? i : 0]);
    }
    shown_.update(true); /* after its numbers are ours, or one picture has those of the game */
    isLent_ = true;
    isNew_ = false;
}

void BorrowedChange::hide(const Number &normal) {
    if (!isLent_ && !isNew_) {
        return;
    }
    Number *const own = find();
    const bool isOurs = own && own[0].id == normal.id;
    if (isNew_ && isOurs) {
        shown_.take();
    }
    isLent_ = isNew_ = false;
    shown_.update(false);
    if (isOurs) {
        for (uint32_t i = 0; i < size_; i++) {
            memory::write<Number>(reinterpret_cast<uintptr_t>(&own[i]), isKept_ ? kept_[i] : normal);
        }
    }
    isKept_ = false;
}
