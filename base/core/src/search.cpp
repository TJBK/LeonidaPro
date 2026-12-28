#include "core/search.hpp"

#include "core/keyboard.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

constexpr int32_t mostRowsFound = 100; /* with the headings */
constexpr int32_t mostPages = 1000;

const Page *start; /* where the last search started */
char searched[(longestTyped * 3) + 1];
char title[sizeof searched + 8];

/* The pages with an `opened` function on the way to a row, from the outside in. They have to be opened again before the
 * row is used, as others fill the same rows. */
struct OpenedPages {
    static constexpr int32_t most = 4;

    const Page *pages[most] = {};

    /* Returns false when there is no room for one more. */
    bool add(const Page &page) {
        for (const Page *&place : pages) {
            if (!place) {
                place = &page;
                return true;
            }
        }
        return false;
    }

    void openAll() const {
        for (const Page *page : pages) {
            if (page) {
                page->opened(*page);
            }
        }
    }
};

Item found[mostRowsFound];
char labels[mostRowsFound][96];         /* the pages may write others over theirs */
OpenedPages openedFor[mostRowsFound];
const Page *foundOn[mostRowsFound]; /* the page of each row, or nullptr */
int16_t foundAt[mostRowsFound];     /* and its place there, or -1 for a heading */

Texture pictureOf(const Item &item) {
    const Page *const page = foundOn[&item - found];
    return page && page->picture ? page->picture(item) : Texture{};
}

Page results = {.title = title, .picture = pictureOf};

/* Takes one letter off a UTF-8 text, in lower case and without its accent. */
char nextLetter(const char *&text) {
    constexpr uint8_t accentedLetters = 0xC3; /* the first byte of those in European languages */
    constexpr char withoutAccents[] = "aaaaaaaceeeeiiiidnooooo ouuuuyty";
    const char letter = *text++;
    if (static_cast<uint8_t>(letter) == accentedLetters && *text != '\0') {
        return withoutAccents[static_cast<uint8_t>(*text++) & 0x1FU];
    }
    return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
}

/* Whether a text starts with a word, which ends at a space. */
bool startsWithWord(const char *text, const char *word) {
    while (*word != '\0' && *word != ' ') {
        if (*text == '\0' || nextLetter(text) != nextLetter(word)) {
            return false;
        }
    }
    return true;
}

bool hasWord(const char *text, const char *word) {
    for (; *text != '\0'; nextLetter(text)) {
        if (startsWithWord(text, word)) {
            return true;
        }
    }
    return false;
}

bool hasAllWords(const char *text, const char *words) {
    while (*words != '\0') {
        if (*words != ' ' && !hasWord(text, words)) {
            return false;
        }
        while (*words != '\0' && *words != ' ') {
            words++;
        }
        while (*words == ' ') {
            words++;
        }
    }
    return true;
}

/* Goes through a page and the ones below it. */
class Finder {
  public:
    void visitAll(const Page &first) {
        OpenedPages opened;
        if (first.opened && first.keepsRows) {
            opened.add(first);
        }
        visit(first, opened);
    }

    [[nodiscard]] int32_t rows() const { return rows_; }

  private:
    void visit(const Page &page, const OpenedPages &opened) {
        if (seenCount_ == mostPages || isSeen(page)) {
            return;
        }
        seen_[seenCount_++] = &page;
        addRowsOf(page, opened);
        for (const Item &item : page.items) {
            if (item.kind() == ItemKind::Submenu && item.isAvailable()) {
                visitBelow(item.page(), opened);
            }
        }
    }

    /* A page that has to be opened first may need more than its rows to work. */
    void visitBelow(const Page &page, OpenedPages opened) {
        if (page.opened && (!page.keepsRows || !opened.add(page))) {
            return;
        }
        if (page.opened) {
            page.opened(page);
        }
        visit(page, opened);
    }

    void addRowsOf(const Page &page, const OpenedPages &opened) {
        bool hasHeading = &page == start;
        for (int32_t row = 0; row < page.items.size(); row++) {
            const Item &item = page.items[row];
            if (item.kind() == ItemKind::Section || !hasAllWords(item.label(), searched)) {
                continue;
            }
            if (rows_ + 2 > mostRowsFound) {
                return;
            }
            if (!hasHeading) {
                add(Section(page.title), page, -1, opened);
                hasHeading = true;
            }
            add(item, page, row, opened);
        }
    }

    void add(const Item &item, const Page &page, int32_t row, const OpenedPages &opened) {
        found[rows_] = item.named(TextWriter(labels[rows_]).append(item.label()).text());
        openedFor[rows_] = opened;
        foundAt[rows_] = static_cast<int16_t>(row);
        foundOn[rows_++] = &page;
    }

    [[nodiscard]] bool isSeen(const Page &page) const {
        for (int32_t i = 0; i < seenCount_; i++) {
            if (seen_[i] == &page) {
                return true;
            }
        }
        return false;
    }

    static inline const Page *seen_[mostPages];
    int32_t seenCount_ = 0;
    int32_t rows_ = 0;
};

} // namespace

PageRow originOf(const Page &page, const Item &item) {
    const int64_t row = &page == &results ? &item - found : -1;
    if (row < 0 || !foundOn[row] || !foundOn[row]->items.contains(foundAt[row])) {
        return {.page = &page, .item = &item};
    }
    return {.page = foundOn[row], .item = &foundOn[row]->items[foundAt[row]]};
}

PageRow openOrigin(const Page &page, const Item &item) {
    if (&page == &results && foundOn[&item - found]) {
        openedFor[&item - found].openAll();
    }
    return originOf(page, item);
}

const char *lastSearch() {
    return searched;
}

const Page &search(const Page &page, const char *text) {
    if (&page != &results) {
        start = &page;
    } else if (start->opened) {
        start->opened(*start); /* its rows may have changed since */
    }
    TextWriter(searched).append(text);
    TextWriter(title).append("Search: ", searched);
    Finder finder;
    finder.visitAll(*start);
    if (finder.rows() == 0) {
        found[0] = Info("Nothing found", nullptr);
        foundOn[0] = nullptr;
        results.items = {found, 1};
    } else {
        results.items = {found, finder.rows()};
    }
    return results;
}

} // namespace ol
