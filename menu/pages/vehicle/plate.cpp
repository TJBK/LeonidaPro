#include "vehicle/plate.hpp"

using namespace ol;

namespace {

constexpr int32_t characters = 8;

/* The pieces that a vehicle is drawn with. */
constexpr uintptr_t groupCount = 0x844;
constexpr uintptr_t groupList = 0x848;
constexpr uintptr_t groupFlags = 0x9b;
constexpr uint8_t hasPlate = 2;
constexpr uintptr_t pieceCount = 0x14;
constexpr uintptr_t pieceList = 0x18;
constexpr int32_t plateKind = 9;

/* In a piece that is a plate. */
constexpr uintptr_t shownGlyphs = 0x1e8;
constexpr uintptr_t plateFont = 0x1d0;

/* Which picture each character has: the digits, the letters, and after them nothing but the space. */
struct Font {
    uint8_t firstDigit;
    uint8_t firstLetter;
    uint8_t space;
    uint8_t end; /* of the letters */

    [[nodiscard]] bool isPlausible() const {
        return firstDigit + 10 <= firstLetter && firstLetter + 26 <= end && end <= space;
    }

    [[nodiscard]] bool has(uint8_t glyph) const {
        return glyph == space || (glyph >= firstDigit && glyph < firstDigit + 10) ||
               (glyph >= firstLetter && glyph < firstLetter + 26);
    }

    [[nodiscard]] uint8_t glyphOf(char character) const {
        if (character >= '0' && character <= '9') {
            return static_cast<uint8_t>(firstDigit + (character - '0'));
        }
        if (character >= 'A' && character <= 'Z') {
            return static_cast<uint8_t>(firstLetter + (character - 'A'));
        }
        return space;
    }
};

/* The game keeps them as two numbers, with the first character on top. */
struct Glyphs {
    uint32_t halves[2];
};

/* The eight characters of a plate, with spaces around a shorter text. */
struct PlateText {
    char letters[characters];
};

PlateText plateTextOf(const char *text) {
    const auto length = static_cast<int32_t>(textLength(text));
    const int32_t before = length < characters ? (characters - length) / 2 : 0;
    PlateText plate = {};
    for (int32_t i = 0; i < characters; i++) {
        const int32_t at = i - before;
        plate.letters[i] = at >= 0 && at < length ? text[at] : ' ';
    }
    return plate;
}

bool isOnPlates(char letter) {
    return (letter >= '0' && letter <= '9') || (letter >= 'A' && letter <= 'Z');
}

/* A null pointer for a plain plate without a font. */
bool readFont(uintptr_t piece, Font &out) {
    const uintptr_t font = memory::readPointer(piece + plateFont);
    const uintptr_t data = font ? memory::readPointer(font + 0x10) : 0;
    if (!data || memory::read<uint16_t>(data + 0x18) == 0) {
        return false;
    }
    out = memory::read<Font>(data + 0x54);
    return out.isPlausible();
}

/* Only where a text of this font is already. */
bool writePiece(uintptr_t piece, const PlateText &text) {
    const uintptr_t kind = memory::readPointer(piece);
    Font font = {};
    if (!kind || memory::read<int32_t>(kind - 0x14) != plateKind || !readFont(piece, font)) {
        return false;
    }
    const auto now = memory::read<Glyphs>(piece + shownGlyphs);
    Glyphs glyphs = {};
    for (int32_t i = 0; i < characters; i++) {
        const uint32_t shift = 24U - (8U * static_cast<uint32_t>(i % 4));
        if (!font.has(static_cast<uint8_t>(now.halves[i / 4] >> shift))) {
            return false;
        }
        glyphs.halves[i / 4] |= static_cast<uint32_t>(font.glyphOf(text.letters[i])) << shift;
    }
    return memory::write<Glyphs>(piece + shownGlyphs, glyphs);
}

uintptr_t drawingOf(const Vehicle &vehicle) {
    constexpr uintptr_t flagBits = 0xf;
    auto *const find = menu::addresses::vehicleDrawing.function<uintptr_t(uint32_t number)>();
    const uintptr_t object = vehicle.object();
    const uintptr_t data = find && object ? find(numberOf(object)) : 0;
    const uintptr_t owner = data ? memory::read<uintptr_t>(data + 8) & ~flagBits : 0;
    return owner ? memory::readPointer(owner + 0x28) : 0;
}

bool writeDrawing(uintptr_t drawing, const PlateText &text) {
    constexpr uint32_t most = 256;
    const auto groups = memory::read<uint32_t>(drawing + groupCount);
    const uintptr_t list = groups <= most ? memory::readPointer(drawing + groupList) : 0;
    bool isWritten = false;
    for (uint32_t i = 0; list && i < groups; i++) {
        const uintptr_t group = memory::readPointer(list + (i * sizeof(uintptr_t)));
        if (!group || (memory::read<uint8_t>(group + groupFlags) & hasPlate) == 0) {
            continue;
        }
        const auto pieces = memory::read<uint32_t>(group + pieceCount);
        for (uint32_t j = 0; j < pieces && pieces <= most; j++) {
            const uintptr_t piece = memory::readPointer(group + pieceList + (j * sizeof(uintptr_t)));
            isWritten = (piece && writePiece(piece, text)) || isWritten;
        }
    }
    return isWritten;
}

/* What the game writes on the plate when it draws the vehicle anew, such as after a change of its parts. */
void keepText(const Vehicle &vehicle, const PlateText &text) {
    auto *const lookOf = addresses::vehicleLook.function<uintptr_t(uint32_t number)>();
    const uintptr_t object = vehicle.object();
    if (!object || !lookOf || !menu::values::lookPlateText.isKnown()) {
        return;
    }
    const uintptr_t look = lookOf(numberOf(object));
    const uintptr_t place = look ? look + menu::values::lookPlateText.get() : 0;
    const auto now = place ? memory::read<PlateText>(place) : PlateText{};
    for (const char letter : now.letters) {
        if (!isOnPlates(letter) && letter != ' ') {
            return; /* no text of a plate */
        }
    }
    memory::write<PlateText>(place, text);
}

/* Only what a plate can show. A letter that it does not have becomes a space. */
void fitToPlate(char (&out)[characters + 1], const char *text) {
    int32_t used = 0;
    for (; *text != '\0' && used < characters; text++) {
        const char letter = *text >= 'a' && *text <= 'z' ? static_cast<char>(*text - 'a' + 'A') : *text;
        const bool isInsideLetter = (static_cast<uint8_t>(letter) & 0xC0U) == 0x80U;
        if (!isInsideLetter) {
            out[used++] = isOnPlates(letter) ? letter : ' ';
        }
    }
    out[used] = '\0';
}

/* --- The page ---------------------------------------------------------------------------------- */

char ownText[characters + 1];
int32_t choice;
constexpr const char *texts[] = {
    "HELLO",  "BOSS",     "KING",    "QUEEN",    "TURBO",    "DRIFT",    "TOO FAST",
    "SLOW",   "LATE",     "LUCKY 7", "NUMBER 1", "SUNSHINE", "BEACH",    "HOLIDAY",
    "4 SALE", "NOT MINE", "OOPS",    "BYE BYE",  "NO PLATE", "00000000", nullptr,
};

void useText(const char *text) {
    const Vehicle vehicle = Player::current().lastVehicle();
    if (!vehicle) {
        showHelp("You have not used a vehicle yet, or it is gone.");
    } else if (!writePlate(vehicle, text)) {
        showHelp("This vehicle has no license plate that shows a text.");
    }
}

void typeOwn() {
    const bool isOpen = typeText("License plate, 8 letters", ownText, [](const char *text) {
        fitToPlate(ownText, text);
        useText(ownText);
    });
    if (!isOpen) {
        showHelp("The keyboard cannot open now.");
    }
}

void useLast() {
    if (ownText[0] == '\0') {
        showHelp("You have not written one yet.");
    } else {
        useText(ownText);
    }
}

void useRandom() {
    if (const Vehicle vehicle = Player::current().lastVehicle()) {
        menu::natives::vehicleRandomPlate.call(vehicle);
    } else {
        showHelp("You have not used a vehicle yet, or it is gone.");
    }
}

constexpr Setting settings[] = {{"own_plate", ownText}};

constexpr auto plateNeeds = listOf<menu::addresses::vehicleDrawing, addresses::entityObject>;

constexpr Item items[] = {
    Action("Write my own", typeOwn)
        .needs(needs<plateNeeds, typingNeeds>)
        .about("Up to 8 letters from A to Z and digits. It stays while the vehicle is there. The garage does not keep it."),
    Action("My last text again", useLast)
        .needs(needs<plateNeeds>)
        .about("What you wrote last, for another vehicle or after a restart."),
    Choice("A ready one", choice, texts)
        .onConfirm([] { useText(texts[choice]); })
        .needs(needs<plateNeeds>)
        .about("Press Cross to put it on."),
    Action("One like the game makes", useRandom).needs(needs<menu::natives::vehicleRandomPlate>),
};

} // namespace

bool writePlate(const Vehicle &vehicle, const char *text) {
    const uintptr_t drawing = drawingOf(vehicle);
    const PlateText plate = plateTextOf(text);
    if (!drawing || !writeDrawing(drawing, plate)) {
        return false;
    }
    keepText(vehicle, plate);
    return true;
}

const Feature plateFeature = {.settings = settings};

const Page platePage = {.title = "License plate", .items = items};
