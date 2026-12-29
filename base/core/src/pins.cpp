#include "core/pins.hpp"

#include "core/row_id.hpp"
#include "ol/shortcuts.hpp"

namespace ol {

namespace {

constexpr int32_t mostPins = 64;
char saved[4096];
RowPaths paths(saved, mostPins);

constexpr Setting settings[] = {{"pinned_rows", saved}};

} // namespace

const Feature pinsFeature = {.settings = settings};

RowPaths &pinnedPaths() {
    return paths;
}

PinnedRows pinnedRowsOf(const RowPath &path, const Page &page) {
    PinnedRows found;
    const int32_t size = paths.size();
    for (int32_t i = 0; i < size && found.count < PinnedRows::most; i++) {
        const RowPath row = paths.at(i);
        const Item *const item = row.parent() == path ? findRowById(page, row.name()) : nullptr;
        if (item) {
            found.rows[found.count++] = static_cast<int16_t>(item - page.items.begin());
        }
    }
    return found;
}

} // namespace ol
