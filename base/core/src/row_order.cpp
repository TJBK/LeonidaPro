#include "core/row_order.hpp"

namespace ol {

namespace {

constexpr Item pinnedHeading = Section("Pinned");
constexpr Item othersHeading = Section("Other rows");

} // namespace

/* The second heading is only there when the others do not start with one of their own. */
RowOrder::RowOrder(const Page &page, const PinnedRows &pinned) : page_(page), pinned_(pinned) {
    if (pinned.count == 0) {
        return;
    }
    int32_t firstOther = 0;
    while (pinned.contains(firstOther)) {
        firstOther++;
    }
    const bool hasOthers = page.items.contains(firstOther);
    headings_ = hasOthers && page.items[firstOther].kind() != ItemKind::Section ? 2 : 1;
}

int32_t RowOrder::rowAt(int32_t place) const {
    if (headings_ == 0) {
        return place;
    }
    if (place == 0) {
        return heading;
    }
    if (place <= pinned_.count) {
        return pinned_.rows[place - 1];
    }
    int32_t others = place - pinned_.count - headings_;
    if (others < 0) {
        return heading;
    }
    for (int32_t row = 0; row < page_.items.size(); row++) {
        if (!pinned_.contains(row) && others-- == 0) {
            return row;
        }
    }
    return heading;
}

int32_t RowOrder::placeOf(int32_t row) const {
    int32_t pinnedBefore = 0;
    for (int32_t i = 0; i < pinned_.count; i++) {
        if (pinned_.rows[i] == row) {
            return i + 1;
        }
        pinnedBefore += pinned_.rows[i] < row ? 1 : 0;
    }
    return row + headings_ + pinned_.count - pinnedBefore;
}

const Item &RowOrder::itemAt(int32_t place) const {
    const int32_t row = rowAt(place);
    if (row != heading) {
        return page_.items[row];
    }
    return place == 0 ? pinnedHeading : othersHeading;
}

int32_t RowOrder::positionOf(int32_t place) const {
    int32_t position = 0;
    for (int32_t i = 0; i <= place && i < size(); i++) {
        position += isHeading(i) ? 0 : 1;
    }
    return position;
}

} // namespace ol
