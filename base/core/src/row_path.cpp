#include "core/row_path.hpp"

#include "core/origin.hpp"
#include "core/row_id.hpp"
#include "ol/feature.hpp"

namespace ol {

namespace {

constexpr char listDivider = '|';

bool opensUnseen;

/* Takes the first name off a path. Returns false for one that is empty or too long. */
bool takeName(const char *&path, char (&name)[rowIdCapacity]) {
    TextWriter out(name);
    while (*path != '\0' && *path != pathDivider) {
        out.append(*path++);
    }
    if (*path == pathDivider) {
        path++;
    }
    return out.length() > 0 && !out.isFull();
}

} // namespace

RowPath RowPath::with(const char *name) const {
    RowPath longer;
    TextWriter out(longer.text);
    out.append(text);
    if (*this) {
        out.append(pathDivider);
    }
    out.append(name);
    return out.isFull() ? RowPath() : longer;
}

const char *RowPath::name() const {
    const char *last = text;
    for (const char *at = text; *at != '\0'; at++) {
        if (*at == pathDivider) {
            last = at + 1;
        }
    }
    return last;
}

RowPath RowPath::parent() const {
    RowPath shorter = *this;
    const auto length = static_cast<size_t>(name() - text);
    shorter.text[length > 0 ? length - 1 : 0] = '\0';
    return shorter;
}

/* The end of the text for a place behind the last one. */
size_t RowPaths::startOf(int32_t place) const {
    size_t at = 0;
    while (place > 0 && text_[at] != '\0') {
        place -= text_[at++] == listDivider ? 1 : 0;
    }
    return at;
}

int32_t RowPaths::size() const {
    int32_t dividers = 0;
    for (const char *at = text_; *at != '\0'; at++) {
        dividers += *at == listDivider ? 1 : 0;
    }
    return text_[0] == '\0' ? 0 : dividers + 1;
}

RowPath RowPaths::at(int32_t place) const {
    RowPath path;
    TextWriter out(path.text);
    for (size_t at = startOf(place); text_[at] != '\0' && text_[at] != listDivider; at++) {
        out.append(text_[at]);
    }
    return path;
}

int32_t RowPaths::find(const RowPath &path) const {
    const int32_t count = size();
    for (int32_t i = 0; i < count; i++) {
        if (at(i) == path) {
            return i;
        }
    }
    return none;
}

bool RowPaths::insert(int32_t place, const RowPath &path) {
    const size_t used = textLength(text_);
    const size_t added = textLength(path.text) + (used > 0 ? 1 : 0);
    if (!path || isFull() || used + added >= capacity_) {
        return false;
    }
    const bool isLast = place >= size();
    const size_t start = isLast ? used : startOf(place);
    __builtin_memmove(&text_[start + added], &text_[start], used - start + 1);
    size_t at = start;
    if (isLast && used > 0) {
        text_[at++] = listDivider;
    }
    for (const char *from = path.text; *from != '\0'; from++) {
        text_[at++] = *from;
    }
    if (!isLast) {
        text_[at] = listDivider;
    }
    return true;
}

void RowPaths::remove(int32_t place) {
    const int32_t count = size();
    if (place < 0 || place >= count) {
        return;
    }
    const size_t used = textLength(text_);
    const bool isLast = place == count - 1;
    size_t start = startOf(place);
    const size_t end = isLast ? used : startOf(place + 1);
    if (isLast && start > 0) {
        start--; /* the divider before it */
    }
    __builtin_memmove(&text_[start], &text_[end], used - end + 1);
}

bool RowPaths::replace(int32_t place, const RowPath &path) {
    const RowPath before = at(place);
    if (!path || !before || textLength(text_) - textLength(before.text) + textLength(path.text) >= capacity_) {
        return false;
    }
    remove(place);
    return insert(place, path);
}

void RowPaths::move(int32_t from, int32_t to) {
    const int32_t count = size();
    if (from == to || from < 0 || from >= count || to < 0 || to >= count) {
        return;
    }
    const RowPath path = at(from);
    remove(from);
    insert(to, path);
}

bool isOpeningUnseen() {
    return opensUnseen;
}

void openUnseen(const Page &page) {
    if (page.opened) {
        const bool before = opensUnseen;
        opensUnseen = true;
        page.opened(page);
        opensUnseen = before;
    }
}

FoundPage openPage(const char *path) {
    FoundPage found = {.page = &menuDefinition.firstPage};
    while (true) {
        const Page &page = *found.page;
        openUnseen(page);
        found.isSteady = found.isSteady && isSteady(page);
        found.isShared = found.isShared || page.keepsRows;
        if (*path == '\0') {
            return found;
        }
        char name[rowIdCapacity];
        const Item *const row = takeName(path, name) ? findRowById(page, name) : nullptr;
        if (!row || row->kind() != ItemKind::Submenu || !row->isAvailable() ||
            found.stepCount == FoundPage::mostSteps) {
            return {};
        }
        found.steps[found.stepCount++] = static_cast<int32_t>(row - page.items.begin());
        found.page = &openOriginOf(page, *row).item->page();
    }
}

namespace {

OpenedRow findRow(const RowPath &path) {
    OpenedRow found = {.on = openPage(path.parent().text)};
    if (path && found.on.page) {
        found.item = findRowById(*found.on.page, path.name());
    }
    return found;
}

/* Whether it is the number of an entry, "n123", which no other one in the lists next to it has: see Catalog::usesIds. */
bool isNumberOfEntry(const char *name) {
    if (*name++ != 'n' || *name == '\0') {
        return false;
    }
    while (*name >= '0' && *name <= '9') {
        name++;
    }
    return *name == '\0';
}

bool hasEntry(const Page &page, const char *id) {
    for (const Item &item : page.items) {
        if (item.fixedId() && sameText(item.fixedId(), id)) {
            return true;
        }
    }
    return false;
}

/* The path of an entry that is right in this list or in one of its parts, or an empty one. */
RowPath pathInList(const RowPath &list, const RowPath &path) {
    const FoundPage parts = list ? openPage(list.text) : FoundPage{};
    if (parts.page && parts.page->keepsRows && hasEntry(*parts.page, path.name())) {
        return list.with(path.name());
    }
    for (const Item &part : parts.page ? parts.page->items : List<const Item>{}) {
        if (part.kind() != ItemKind::Submenu || !part.page().keepsRows) {
            continue;
        }
        openUnseen(part.page());
        if (hasEntry(part.page(), path.name())) {
            char id[rowIdCapacity];
            TextWriter out(id);
            writeRowId(out, *parts.page, part);
            return list.with(id).with(path.name());
        }
    }
    return {};
}

/* Another version of the menu may have an entry in another part of its list, or a list that had parts has none now, or the
 * other way round. Returns its path there, or an empty one. */
RowPath pathInOtherPart(const RowPath &path) {
    if (!isNumberOfEntry(path.name())) {
        return {};
    }
    const RowPath inParts = pathInList(path.parent(), path);
    return inParts ? inParts : pathInList(path.parent().parent(), path);
}

} // namespace

OpenedRow openRow(const RowPath &path) {
    const OpenedRow found = findRow(path);
    if (found) {
        return found;
    }
    const RowPath other = pathInOtherPart(path);
    return other ? findRow(other) : found;
}

} // namespace ol
