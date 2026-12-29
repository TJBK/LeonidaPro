#pragma once

#include "core/hotkey_rule.hpp"
#include "core/nav.hpp"
#include "core/origin.hpp"
#include "ol/input.hpp"
#include "ol/shortcuts.hpp"

/* What the core does with the rows that the player added somewhere. Without the features, none of it does anything. */

namespace ol {

bool isInMenu(const Feature &feature);

/* Finds the rows again that another version of the menu had in another place, and saves where they are now. Call it once
 * all features are ready. */
void followMovedRows();

/* Forgets what is not in the settings. */
void resetShortcuts();

/* --- Rows in another place ------------------------------------------------------------------- */

/* A copy of a row to show in another place. It has the same value, as that belongs to a feature. */
struct RowCopy {
    RowPath path;
    char label[64] = {};
    Item item = Info("", nullptr);
    Texture picture;
    const Page *looksUp = nullptr; /* a page that has to be opened for the row's value */
    PageRow own = {};              /* without an item when its page has to be opened each time */
    bool isThere = false;

    /* Finds the row, or only its value when it is the same as before. This may open other pages. */
    void update(const RowPath &from);
};

/* Whether one press is enough to use it, unlike a slider. */
bool isUsedAtOnce(const Item &item);

/* The same, or a slider. Other rows only show something. */
bool isKindToAdd(const Item &item);

enum class UsedRow : uint8_t { Gone, Unavailable, Nothing, Acted, Changed, Opens };

struct RowUse {
    UsedRow result = UsedRow::Gone;
    const Item *item = nullptr; /* as long as no other page is opened */
    FoundPage page;             /* for a row that opens one, with the steps to it */
};

/* Does what Cross does with the row. */
RowUse useRowAt(const RowPath &path);

/* --- Quick access ---------------------------------------------------------------------------- */

RowPaths &quickAccessPaths();
PageRow openQuickAccessRow(const Item &item);
RowPath quickAccessPathOf(const Item &item);

/* --- Hotkeys --------------------------------------------------------------------------------- */

struct HotkeyButton {
    uint32_t button;
    const char *label;
};

extern const List<const HotkeyButton> hotkeyButtons;

RowPath hotkeyPath(int32_t index);

/* An empty path takes the row off. A row has one button at most, so it leaves the one it had. */
void setHotkey(int32_t index, const RowPath &path);
int32_t findHotkey(const RowPath &path); /* or -1 */

/* Nothing in a menu without them, and before the player gave one a row. */
HotkeyRule hotkeyRule();

/* The row whose hotkey went down in this frame, or empty. */
RowPath pressedHotkey(const Input &input);

void followMovedHotkeys();

/* Uses it, and tells the player what came of it. Returns the steps to a page to open the menu at, or none. */
RowUse useHotkey(const RowPath &path);

/* The page where the player picks a button for a row. */
extern Page hotkeyPickPage;
void pickHotkeyFor(const RowPath &path);

/* --- Adding a row ---------------------------------------------------------------------------- */

/* The button for it, or 0 for a menu without any of the features. */
uint32_t addRowButton();

/* Whether the row under the cursor can be added to something. */
bool canAddRow(const Navigation &navigation);

/* Shows the page for the row under the cursor, or says why it cannot. */
void showAddTo(Navigation &navigation);

/* What a row wants the menu to do next. It takes effect after the row was used. */
void requestPage(const Page &page);
void requestBack();
void followRequests(Navigation &navigation);

} // namespace ol
