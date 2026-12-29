# Rows at hand

`shortcuts.hpp`, `quick_wheel.hpp`

**Triangle** on a row opens the page "Add to", where the player puts it somewhere else too, and takes it off again:

| | What it is | Feature | Page |
|---|---|---|---|
| Quick access | One page with rows from anywhere, which work there as in their own place | `quickAccessFeature` | `quickAccessPage` |
| Hotkey | **R3 + R1** held, and one more button, while the menu is closed | `hotkeysFeature` | `hotkeysPage` |
| [Quick wheel](quick-wheel.md) | Up to eight rows in a ring | `quickWheelFeature` | `quickWheelPage` |
| Pin to top | The row comes first on its own page | `pinsFeature` | |

A menu has those whose features it lists. "Add to" leaves out the others:

```cpp
constexpr Item items[] = {
    Submenu("Quick access", quickAccessPage),
    Submenu("Hotkeys", hotkeysPage),
    Submenu("Quick wheel", quickWheelPage),
};

const Page firstPage = {.title = "Main Menu", .items = items};

const Feature *const features[] = {&quickAccessFeature, &hotkeysFeature, &quickWheelFeature, &pinsFeature};
```

## What can be added

| Row | Quick access, pins | Hotkey, wheel |
|---|---|---|
| `Toggle`, `Action`, `Choice`, `Submenu`, or any row with `onConfirm` | yes | yes |
| `Number`, `Decimal` | yes | no |
| `Info` and headings | no | no |

The page needs the same rows each time. One without `opened` has them. One with it says so:

- `.hasFixedRows = true` when `opened` only looks up values
- `.keepsRows = true` when it fills the page, such as from a catalog

Without either, as for people nearby, the player is told that its rows cannot be added.

## How a row is found again

By the names of the rows that lead to it, such as `self_menu/god_mode`. They come from the labels, and `Item::id` gives a
row one that its label does not change.

When another version of the menu moved a row to another page, or gave a page on the way another name, the row is looked
for on all pages with fixed rows. It counts when exactly one row there has its name, and the settings keep the new place
from then on. A row whose own label changed, or whose name two rows have, is gone until the player adds it again.

## Starting with some rows

Call these from the `init` of a feature of yours:

```cpp
void init() {
    constexpr const char *rows[] = {"self_menu/god_mode", "self_menu/full_heal"};
    startQuickAccessWith(rows); /* only the first time, so that rows the player took off stay away */
    offerHotkey(buttons::padUp, "self_menu/god_mode"); /* only when the button is free */
}
```

## Which buttons go first

A new menu has nothing added, and then R3 and R1 do nothing. While both are held together with a button that has a
hotkey, neither the menu nor the wheel opens, so a hotkey may use the same direction button as they do. The game and
your features do not see that button then. All other buttons do what they always do.

Hotkeys wait while the menu, the wheel or the keyboard is open, while the game loads or shows a scene, and in the pause
menu.
