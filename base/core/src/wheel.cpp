#include "core/wheel.hpp"

#include "core/keyboard.hpp"
#include "core/moved_rows.hpp"
#include "core/nav.hpp"
#include "core/notice.hpp"
#include "core/shortcuts.hpp"
#include "core/wheel_view.hpp"
#include "ol/angle.hpp"
#include "ol/game.hpp"
#include "ol/player.hpp"

namespace ol {

namespace {

/* Together with R3. The other hand is then free to point. */
constexpr uint32_t wheelButtons[] = {buttons::padLeft, buttons::padDown, buttons::padUp, buttons::padRight};
constexpr const char *buttonNames[] = {
    "R3 + D-pad Left", "R3 + D-pad Down", "R3 + D-pad Up", "R3 + D-pad Right", nullptr,
};
static_assert(count(buttonNames) == count(wheelButtons) + 1, "every button needs a name");

constexpr int32_t none = -1;

constexpr int32_t wrap(int32_t index, int32_t size) {
    return ((index % size) + size) % size;
}

/* --- What is on it --------------------------------------------------------------------------- */

int32_t buttonChoice; /* index into wheelButtons */
char saved[mostSlices * (RowPath::capacity + 1)];
RowPaths paths(saved, mostSlices);
uint32_t oldSaved[mostSlices * 2]; /* a RowKey for each row, as older versions saved them */

/* One more than there are slices, for a row that takes the place of another. */
class SliceRows {
  public:
    /* In the order of the places on the wheel. Those behind them are free. */
    [[nodiscard]] RowCopy &operator[](int32_t place) { return rows_[order_[place]]; }

    void swap(int32_t a, int32_t b) {
        const int32_t before = order_[a];
        order_[a] = order_[b];
        order_[b] = before;
    }

    /* Those behind it move up. */
    void remove(int32_t place) {
        for (int32_t i = place; i < mostSlices; i++) {
            swap(i, i + 1);
        }
    }

  private:
    RowCopy rows_[mostSlices + 1];
    int32_t order_[mostSlices + 1] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
};

SliceRows rows;
int32_t placeOfSlice[mostSlices]; /* they differ when the menu no longer has one of the rows */

/* A row that is gone only gets a slice while the player arranges them, to take it off. */
void showSlices(bool withGone) {
    int32_t size = 0;
    for (int32_t place = 0; place < paths.size(); place++) {
        if (withGone || rows[place].isThere) {
            wheelView.slices[size].store(&rows[place].item);
            placeOfSlice[size++] = place;
        }
    }
    wheelView.size.store(size);
}

void updateRows() {
    for (int32_t place = 0; place < paths.size(); place++) {
        rows[place].update(paths.at(place));
    }
}

const char *nextNameOf(const Item::ChoiceValue &choice) {
    const int32_t size = choice.names.size();
    return size > 0 ? choice.names[(*choice.index + 1) % size] : "";
}

/* --- Pointing -------------------------------------------------------------------------------- */

int32_t sliceAt(const Stick &stick) {
    const int32_t size = wheelView.size.load();
    const float share = fullTurn / static_cast<float>(size);
    const float clockwise = -headingOf(static_cast<float>(stick.x), -static_cast<float>(stick.y));
    return static_cast<int32_t>(withinTurn(clockwise + (share * 0.5F)) / share) % size;
}

/* Whether a stick is moved at least this far, of 128. */
bool isTilted(const Stick &stick, int32_t least) {
    return (stick.x * stick.x) + (stick.y * stick.y) >= least * least;
}

int32_t chosenSlice = none;

/* A slice stays chosen when the stick is let go of. */
void point(const Stick &stick) {
    constexpr int32_t pointing = 64;
    if (isTilted(stick, pointing)) {
        chosenSlice = sliceAt(stick);
    }
}

/* --- Opening, using and closing -------------------------------------------------------------- */

constexpr uint32_t closeButtons = buttons::circle | buttons::options;

bool isUsed; /* whether the menu has the feature */
bool canOpen;
uint32_t withheld;   /* buttons that nobody else sees before they are let go of */
int32_t stickFrames; /* that the right stick may still stay with us after closing */
uint64_t lastUpdate; /* microseconds */
uint64_t changedAt;
FoundPage openedPage;

uint32_t combo() {
    return buttons::r3 | wheelButtons[buttonChoice];
}

/* Whether nothing else happens on these buttons. */
bool isComboFree(const WheelConditions &conditions) {
    return (conditions.claimed & wheelButtons[buttonChoice]) == 0;
}

/* In this frame, the last of these buttons went down. */
bool isCompleted(const Input &input, uint32_t combo) {
    return combo != 0 && (input.held & combo) == combo && input.isPressed(combo);
}

bool isPlayerAlive() {
    return !natives::entityHealth.isKnown() || Player::current().isAlive();
}

/* The scripts stand still in the pause menu. */
bool wasPaused() {
    constexpr uint64_t longestFrame = 300'000; /* microseconds */
    const uint64_t now = clockMicroseconds();
    const bool paused = now - lastUpdate > longestFrame;
    lastUpdate = now;
    return paused;
}

void open() {
    chosenSlice = none;
    wheelView.mode.store(WheelMode::Open);
}

void close() {
    constexpr int32_t mostStickFrames = 30;
    stickFrames = mostStickFrames;
    wheelView.mode.store(WheelMode::Closed);
}

void useRow(const RowCopy &row, WheelFrame &frame) {
    const RowUse use = useRowAt(row.path);
    frame.used = use.result != UsedRow::Gone && use.result != UsedRow::Unavailable;
    if (use.result == UsedRow::Opens) {
        openedPage = use.page;
        frame.steps = {openedPage.steps, openedPage.stepCount};
    } else if (use.result == UsedRow::Changed) {
        wheelView.changed.store(&row.item);
        changedAt = clockMicroseconds();
    }
}

/* Nothing else on the screen tells what a value is now, so it stays there for a moment. */
void endChanged() {
    constexpr uint64_t duration = 1'500'000; /* microseconds */
    if (isWheelShown() || clockMicroseconds() - changedAt > duration) {
        wheelView.changed.store(nullptr);
    }
}

/* What the features and the menu get. */
Input withoutOurs(Input input, uint32_t taken) {
    const uint32_t ours = withheld | taken;
    withheld = ours & input.held;
    input.held &= ~ours;
    input.pressed &= ~ours;
    input.released &= ~ours;
    if (wheelTakesRightStick()) {
        input.rightStick = {};
    }
    return input;
}

void explainEmptyWheel() {
    showHelp("The quick wheel is empty. In the menu, press ~INPUT_SCRIPT_RUP~ on a row to put it there.");
}

/* --- Arranging ------------------------------------------------------------------------------- */

/* All that the menu knows, as it waits behind the wheel. */
constexpr uint32_t arrangeButtons =
    navigationButtons | buttons::square | buttons::triangle | buttons::l1 | buttons::r1 | buttons::r3;

WheelMode mode() {
    return wheelView.mode.load();
}

bool isArranging() {
    return mode() == WheelMode::Arranging || mode() == WheelMode::Replacing;
}

void swapPlaces(int32_t a, int32_t b) {
    const int32_t first = a < b ? a : b;
    const int32_t last = a < b ? b : a;
    paths.move(last, first);
    paths.move(first + 1, last);
    rows.swap(a, b);
}

/* The new row waits behind the others. */
void replaceChosen() {
    const RowPath added = rows[mostSlices].path;
    paths.remove(chosenSlice);
    paths.insert(chosenSlice, added);
    rows.swap(chosenSlice, mostSlices);
    showSlices(true);
    wheelView.mode.store(WheelMode::Arranging);
}

void takeOffChosen() {
    paths.remove(chosenSlice);
    rows.remove(chosenSlice);
    showSlices(true);
    chosenSlice = clamp(chosenSlice, 0, paths.size() - 1);
}

void moveChosen(int32_t step) {
    const int32_t next = wrap(chosenSlice + step, paths.size());
    if (next != chosenSlice) {
        swapPlaces(chosenSlice, next);
        chosenSlice = next;
        showSlices(true);
    }
}

/* How far a pair of buttons moves something in this frame. */
int32_t stepOf(const Input &input, uint32_t back, uint32_t forward) {
    return (input.isPressed(forward) ? 1 : 0) - (input.isPressed(back) ? 1 : 0);
}

/* Returns false when the player is done. */
bool arrange(const Input &input) {
    point(input.rightStick);
    if (const int32_t step = stepOf(input, buttons::padUp, buttons::padDown); step != 0) {
        chosenSlice = chosenSlice == none ? 0 : wrap(chosenSlice + step, paths.size());
    }
    if (input.isPressed(buttons::circle)) {
        return false;
    }
    if (mode() == WheelMode::Replacing) {
        if (input.isPressed(buttons::cross) && chosenSlice != none) {
            replaceChosen();
        }
        return true;
    }
    if (input.isPressed(buttons::cross)) {
        return false;
    }
    if (chosenSlice != none) {
        moveChosen(stepOf(input, buttons::padLeft, buttons::padRight));
        if (input.isPressed(buttons::square)) {
            takeOffChosen();
        }
    }
    return paths.size() > 0;
}

/* --- The page -------------------------------------------------------------------------------- */

constexpr Item items[] = {
    Choice("Hold to open", buttonChoice, buttonNames).about("Skips the buttons that open the menu"),
    Info("These buttons are", [](TextWriter &out) { out.append(canOpen ? "Free" : "Taken, choose others"); }),
    Info("Rows on it", [](TextWriter &out) { out.append(paths.size(), " of ", mostSlices); }),
    Action("Arrange the wheel", [] { arrangeWheel({}); }).about("Move its rows, or take them off"),
};

constexpr Setting settings[] = {
    {"quick_wheel_rows", saved},
    {"quick_wheel", oldSaved},
    {"quick_wheel_button", buttonChoice, buttonNames, 0},
};

/* The menu goes first when both have the same buttons. */
int32_t choiceBefore;

void avoidOpenCombo(uint32_t openCombo) {
    const int32_t size = count(wheelButtons);
    const bool isByPlayer = buttonChoice != choiceBefore;
    if (combo() == openCombo) {
        const bool goesBack = isByPlayer && buttonChoice == wrap(choiceBefore - 1, size);
        buttonChoice = wrap(buttonChoice + (goesBack ? -1 : 1), size);
        if (!isByPlayer) {
            char text[96];
            showNotice(TextWriter(text).append("The quick wheel is on ", buttonNames[buttonChoice], " now").text());
        }
    }
    choiceBefore = buttonChoice;
}

} // namespace

const Feature quickWheelFeature = {
    .settings = settings,
    .render = renderWheel,
    .hudGone = forgetWheelObjects,
    .leaveHud = takeWheelOutOfHud,
};

const Page quickWheelPage = {.title = "Quick wheel", .items = items};

namespace {

/* What letting go does with a row. */
void writeUse(TextWriter &out, const Item &item) {
    if (!item.isAvailable()) {
        out.append(item.isSupported() ? "Paused right now" : "Does not work in this version of the game");
    } else if (item.confirmFunction() || item.kind() == ItemKind::Action) {
        out.append("Let go to use it");
    } else if (item.kind() == ItemKind::Toggle) {
        out.append("Let go to switch it ", item.toggle() ? "off" : "on");
    } else if (item.kind() == ItemKind::Choice) {
        out.append("Let go for ", nextNameOf(item.choice()));
    } else {
        out.append("Let go to open");
    }
}

} // namespace

void writeWheelNotes(TextWriter &first, TextWriter &second, WheelMode mode, const Item *chosen) {
    const Item *const added = wheelView.added.load();
    if (mode == WheelMode::Replacing && added) {
        first.append(chosen ? "Cross: put here" : "Full: choose a place for");
        second.append(added->label());
    } else if (!chosen) {
        first.append("Point with the right stick");
    } else if (mode == WheelMode::Arranging) {
        first.append("Left / Right: move it");
        second.append("Square: take off, Cross: done");
    } else {
        writeUse(first, *chosen);
    }
}

bool isQuickWheelOpen() {
    return mode() == WheelMode::Open;
}

void resetWheel() {
    isUsed = isInMenu(quickWheelFeature);
    choiceBefore = buttonChoice;
    canOpen = false;
    withheld = 0;
    lastUpdate = clockMicroseconds();
    close();
    wheelView.changed.store(nullptr);
    endNotice();
    stickFrames = 0;
}

WheelFrame updateWheel(const Input &controller, const WheelConditions &conditions) {
    WheelFrame frame = {.input = controller};
    if (!isUsed) {
        return frame;
    }
    avoidOpenCombo(conditions.openCombo);
    const bool isHotkey = conditions.hotkeys.isActive(controller.held);
    const bool opensMenu = !isHotkey && isCompleted(controller, conditions.openCombo);
    const bool canShow = !wasPaused() && conditions.canShow && !isTyping() && !opensMenu;
    uint32_t taken = 0;
    stickFrames = stickFrames > 0 && isTilted(controller.rightStick, 40) ? stickFrames - 1 : 0;
    canOpen = isComboFree(conditions);
    if (isArranging()) {
        taken = arrangeButtons;
        if (!canShow || !conditions.isMenuOpen || !arrange(controller)) {
            close();
        }
    } else if (isWheelShown()) {
        taken = combo() | closeButtons;
        point(controller.rightStick);
        const bool isLetGo = !controller.isHeld(wheelButtons[buttonChoice]);
        const bool isEnded =
            !canShow || conditions.isMenuOpen || controller.isPressed(closeButtons) || !isPlayerAlive();
        if (isEnded || isLetGo) {
            close();
        }
        if (isLetGo && !isEnded && chosenSlice != none) {
            useRow(rows[placeOfSlice[chosenSlice]], frame);
        }
    } else if (canShow && canOpen && !conditions.isMenuOpen && !isHotkey && isCompleted(controller, combo()) &&
               isPlayerAlive()) {
        taken = combo() | closeButtons;
        updateRows();
        showSlices(false);
        if (wheelView.size.load() == 0) {
            explainEmptyWheel();
        } else {
            open();
        }
    }
    wheelView.chosen.store(chosenSlice);
    endChanged();
    if (opensMenu) {
        withheld = 0; /* the menu needs them */
    } else {
        frame.input = withoutOurs(controller, taken);
    }
    return frame;
}

uint32_t wheelCombo() {
    return isUsed && canOpen ? combo() : 0;
}

uint32_t wheelButtonsToHide() {
    if (isArranging()) {
        return arrangeButtons;
    }
    return isWheelShown() ? combo() | buttons::circle : 0;
}

bool wheelTakesRightStick() {
    return isWheelShown() || stickFrames > 0;
}

/* One that cannot be told stays for the next version. */
void takeOldWheelRows() {
    for (int32_t i = 0; i < count(oldSaved); i += 2) {
        const RowPath path = pathOfKey({.page = oldSaved[i], .row = oldSaved[i + 1]});
        if (path && (paths.find(path) != none || paths.add(path))) {
            oldSaved[i] = 0;
            oldSaved[i + 1] = 0;
        }
    }
}

RowPaths &wheelPaths() {
    return paths;
}

bool isWheelShown() {
    return mode() != WheelMode::Closed;
}

bool isArrangingWheel() {
    return isArranging();
}

void arrangeWheel(const RowPath &path) {
    if (path && paths.find(path) == none && !paths.isFull()) {
        paths.add(path);
    }
    if (paths.size() == 0) {
        showNotice("The wheel is empty: Triangle on any row adds it");
        return;
    }
    updateRows();
    showSlices(true);
    chosenSlice = path ? paths.find(path) : 0;
    const bool isFull = chosenSlice == none;
    if (isFull) {
        rows[mostSlices].update(path);
        wheelView.added.store(&rows[mostSlices].item);
    }
    wheelView.chosen.store(chosenSlice);
    wheelView.mode.store(isFull ? WheelMode::Replacing : WheelMode::Arranging);
}

} // namespace ol
