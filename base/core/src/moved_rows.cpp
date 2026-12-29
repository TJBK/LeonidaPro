#include "core/moved_rows.hpp"

#include "core/row_id.hpp"
#include "core/shortcuts.hpp"
#include "ol/feature.hpp"
#include "ol/hash.hpp"

namespace ol {

namespace {

/* Pages that can be looked at without opening them. */
constexpr bool hasRowsAtOnce(const Page &page) {
    return hasSameRows(page) && page.items.size() > 0;
}

RowPath pathOn(const RowPath &way, const Page &page, const Item &item) {
    char id[rowIdCapacity];
    TextWriter out(id);
    writeRowId(out, page, item);
    return way.with(id);
}

/* What a row has to be like to be the one. */
class Wanted {
  public:
    explicit Wanted(const char *name, bool isPage) : name_(name), isPage_(isPage) {}
    explicit Wanted(uint32_t label) : label_(label) {}

    /* Rows that nobody can add are not meant. */
    [[nodiscard]] bool isLike(const Item &item) const {
        if (isPage_ ? item.kind() != ItemKind::Submenu : !isKindToAdd(item)) {
            return false;
        }
        if (!name_) {
            return textKeyOf(item.label()) == label_;
        }
        char id[rowIdCapacity];
        TextWriter out(id);
        writePlainRowId(out, item);
        return sameText(id, name_);
    }

  private:
    const char *name_ = nullptr;
    bool isPage_ = false;
    uint32_t label_ = 0;
};

/* Goes to every page once. It also goes to those that do not work in this version of the game, as their rows did not
 * move. */
class MovedRowFinder {
  public:
    explicit MovedRowFinder(const Wanted &wanted) : wanted_(wanted) { visit(menuDefinition.firstPage, {}, 0); }

    [[nodiscard]] int32_t rows() const { return rows_; }

    /* Or empty, unless exactly one row is like that. */
    [[nodiscard]] RowPath onlyOne() const { return rows_ == 1 ? path_ : RowPath(); }

  private:
    static constexpr int32_t mostPages = 400;

    // NOLINTNEXTLINE(misc-no-recursion): it goes to each page once, and never deeper than mostSteps
    void visit(const Page &page, const RowPath &way, int32_t depth) {
        if (!hasRowsAtOnce(page) || !isNew(page)) {
            return;
        }
        for (const Item &item : page.items) {
            if (wanted_.isLike(item)) {
                rows_++;
                path_ = pathOn(way, page, item);
            }
        }
        if (depth == FoundPage::mostSteps) {
            return;
        }
        for (const Item &item : page.items) {
            if (item.kind() == ItemKind::Submenu) {
                visit(item.page(), pathOn(way, page, item), depth + 1);
            }
        }
    }

    bool isNew(const Page &page) {
        for (int32_t i = 0; i < seenCount_; i++) {
            if (seen_[i] == &page) {
                return false;
            }
        }
        if (seenCount_ == mostPages) {
            return false;
        }
        seen_[seenCount_++] = &page;
        return true;
    }

    static inline const Page *seen_[mostPages];
    int32_t seenCount_ = 0;
    Wanted wanted_;
    int32_t rows_ = 0;
    RowPath path_;
};

/* The first name of a path, without it afterwards. */
RowPath takeFirst(RowPath &path) {
    RowPath first;
    size_t length = 0;
    while (path.text[length] != '\0' && path.text[length] != pathDivider) {
        length++;
    }
    __builtin_memcpy(first.text, path.text, length);
    const bool hasMore = path.text[length] == pathDivider;
    path = RowPath(RowPath(path).text + length + (hasMore ? 1 : 0));
    return first;
}

/* As far as it can be told without opening a page. */
bool isThere(RowPath path) {
    const Page *page = &menuDefinition.firstPage;
    while (path) {
        if (!hasRowsAtOnce(*page)) {
            return true;
        }
        const Item *const row = findRowById(*page, takeFirst(path).text);
        if (!row || (path && row->kind() != ItemKind::Submenu)) {
            return false;
        }
        page = path ? &row->page() : page;
    }
    return true;
}

RowPath joined(RowPath path, RowPath rest) {
    while (path && rest) {
        path = path.with(takeFirst(rest).text);
    }
    return path;
}

} // namespace

RowPath currentPathOf(const RowPath &saved) {
    if (!saved || isThere(saved)) {
        return saved;
    }
    const MovedRowFinder row(Wanted(saved.name(), false));
    if (row.rows() > 0) {
        const RowPath path = row.onlyOne();
        return path ? path : saved;
    }
    /* A row of a list that is filled when it is opened: one of the pages on the way may have moved. */
    for (RowPath page = saved.parent(); page; page = page.parent()) {
        const RowPath rest(saved.text + textLength(page.text) + 1);
        const RowPath path = joined(MovedRowFinder(Wanted(page.name(), true)).onlyOne(), rest);
        if (path && isThere(path)) {
            return path;
        }
    }
    return saved;
}

RowPath pathOfKey(const RowKey &saved) {
    if (!saved) {
        return {};
    }
    const FoundRow row = findRow(menuDefinition.firstPage, saved);
    return row ? pathOf(row) : MovedRowFinder(Wanted(saved.row)).onlyOne();
}

} // namespace ol
