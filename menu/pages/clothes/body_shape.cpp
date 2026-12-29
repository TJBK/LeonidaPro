#include "clothes/clothes.hpp"

#include "common/fixed_list.hpp"

using namespace ol;

/* The game builds a body from pieces that it wears like clothes: one for the fat of the belly, for example, out of a
 * row from thin to fat. So this changes them in the same way as the wardrobe does. */

namespace {

struct Part {
    const char *name;
    ClothesSlot slot;
};

constexpr Part parts[] = {
    {"Body fat", ClothesSlot{0x2f4a4518}},      {"Muscle", ClothesSlot{0x0fb7213c}},
    {"Chest fat", ClothesSlot{0xa0247e2d}},     {"Chest muscle", ClothesSlot{0xf40f8855}},
    {"Belly fat", ClothesSlot{0x79e3b7fc}},     {"Belly muscle", ClothesSlot{0x8b6ed8a8}},
    {"Back fat", ClothesSlot{0x472d14af}},      {"Back muscle", ClothesSlot{0xfabd7980}},
    {"Shoulder fat", ClothesSlot{0xbd8b3095}},  {"Shoulder muscle", ClothesSlot{0x4267dd15}},
    {"Upper arm fat", ClothesSlot{0x6a110f78}}, {"Upper arm muscle", ClothesSlot{0x89082bae}},
    {"Forearm fat", ClothesSlot{0x06ace83b}},   {"Forearm muscle", ClothesSlot{0x209f6d73}},
    {"Butt fat", ClothesSlot{0x767601ee}},      {"Butt muscle", ClothesSlot{0x127bfc6a}},
    {"Thigh fat", ClothesSlot{0x5cd3731a}},     {"Thigh muscle", ClothesSlot{0x90dcc65a}},
    {"Calf fat", ClothesSlot{0xb9cb66e9}},      {"Calf muscle", ClothesSlot{0x3d021a99}},
    {"Neck fat", ClothesSlot{0x455c2057}},      {"Neck muscle", ClothesSlot{0x0d1e1e17}},
};

/* --- The pieces of each part ----------------------------------------------------------------------- */

struct Piece {
    uint32_t id;
    uint32_t place; /* in the game's table, which has them in order */
};

using Row = FixedList<Piece, 32>;

Row rows[count(parts)];
int32_t values[count(parts)]; /* 0 is the normal body */
IntRange ranges[count(parts)];

/* A row of this size goes both ways: what adds comes first, then what takes away, then the normal one. In the others
 * the normal one is the last too. */
constexpr int32_t bothWays = 21;
constexpr int32_t mostEachWay = 10;

uint32_t pieceAt(int32_t part, int32_t value) {
    const Row &row = rows[part];
    const int32_t place = value > 0 ? value - 1 : value < 0 ? mostEachWay - 1 - value : row.size() - 1;
    return place >= 0 && place < row.size() ? row[place].id : 0;
}

void sortIn(Row &row, const Piece &piece) {
    int32_t index = row.size();
    while (index > 0 && row[index - 1].place > piece.place) {
        index--;
    }
    row.insert(index, piece);
}

/* Goes through the game's table of everything that can be worn. */
void readRows() {
    constexpr uint32_t mostGroups = 0x10000;
    constexpr uintptr_t pieceSize = 0x58;
    constexpr uintptr_t pieceSlot = 0x18;
    constexpr uint8_t isFree = 0x80;
    struct Group {
        uint8_t states[16];
        uint32_t entries[16][3]; /* id, place, unknown */
    };
    for (Row &row : rows) {
        row.clear();
    }
    const uintptr_t table = addresses::outfitPieces.get();
    const uintptr_t pieces = memory::readPointer(table + 0x10);
    const auto groupCount = memory::read<uint32_t>(table + 0x18);
    const uintptr_t groups = memory::readPointer(table + 0x20);
    if (pieces == 0 || groups == 0 || groupCount > mostGroups) {
        return;
    }
    for (uint32_t i = 0; i < groupCount; i++) {
        const auto group = memory::read<Group>(groups + (i * sizeof(Group)));
        for (int32_t k = 0; k < count(group.states); k++) {
            if ((group.states[k] & isFree) != 0) {
                continue;
            }
            const Piece piece = {.id = group.entries[k][0], .place = group.entries[k][1]};
            const auto slot = memory::read<ClothesSlot>(pieces + (piece.place * pieceSize) + pieceSlot);
            for (int32_t part = 0; part < count(parts); part++) {
                if (parts[part].slot == slot) {
                    sortIn(rows[part], piece);
                }
            }
        }
    }
}

/* What the player has now, from an outfit draft: the game copies the body into it too. */
void readValues() {
    constexpr uint32_t noDraft = 0xffff;
    constexpr uintptr_t draftSize = 0x80;
    constexpr uint32_t mostPieces = 255;
    const auto draft = natives::outfitDraftCreate.call<uint32_t>(0, 0);
    if ((draft & noDraft) == noDraft) {
        return;
    }
    if (natives::outfitDraftCopy.call<bool>(Player::current(), draft)) {
        const uintptr_t data = addresses::outfitDrafts.get() + ((draft & noDraft) * draftSize);
        const auto worn = memory::read<uint32_t>(data + 0x4c);
        const uintptr_t list = memory::readPointer(data + 0x50);
        for (uint32_t i = 0; list != 0 && worn <= mostPieces && i < worn; i++) {
            const auto id = memory::read<uint32_t>(list + (i * sizeof(uint64_t)));
            for (int32_t part = 0; part < count(parts); part++) {
                for (int32_t value = ranges[part].min; value <= ranges[part].max; value++) {
                    if (id != 0 && pieceAt(part, value) == id) {
                        values[part] = value;
                    }
                }
            }
        }
    }
    natives::outfitDraftFree.call(draft);
}

void open(const Page & /*page*/) {
    for (int32_t &value : values) {
        value = 0;
    }
    for (IntRange &range : ranges) {
        range = {};
    }
    if (!areKnown(needs<Clothes::needs>) || !Player::current()) {
        return;
    }
    readRows();
    for (int32_t part = 0; part < count(parts); part++) {
        const int32_t size = rows[part].size();
        if (size == bothWays) {
            ranges[part] = {.min = -mostEachWay, .max = mostEachWay};
        } else if (size > 1) {
            ranges[part] = {.min = 0, .max = size - 1};
        }
    }
    readValues();
}

/* --- Changing it ----------------------------------------------------------------------------------- */

bool putOn(List<const ClothesPiece> pieces) {
    if (Clothes::isChanging()) {
        showHelp("Still changing the last one.");
        return false;
    }
    if (pieces.size() == 0 || !Player::current().clothes().change(pieces, {})) {
        showHelp("The game refused it.");
        return false;
    }
    return true;
}

void apply(const Item &item) {
    const auto part = static_cast<int32_t>(item.number().value - values);
    const ClothesPiece piece = {.id = pieceAt(part, values[part]), .slot = parts[part].slot};
    putOn({&piece, piece ? 1 : 0});
}

void makeNormal() {
    FixedList<ClothesPiece, count(parts)> normal;
    for (int32_t part = 0; part < count(parts); part++) {
        if (const uint32_t id = pieceAt(part, 0)) {
            normal.add({.id = id, .slot = parts[part].slot});
        }
    }
    if (putOn(normal)) {
        for (int32_t &value : values) {
            value = 0;
        }
    }
}

constexpr Item row(int32_t part) {
    return Number(parts[part].name, values[part], ranges[part])
        .about("0 is normal. Press Cross to use it.")
        .onConfirm(apply)
        .needs(needs<Clothes::needs>);
}

constexpr Item items[] = {
    Action("Normal body", makeNormal).icon(icons::person).needs(needs<Clothes::needs>),
    Section("Whole body"), row(0), row(1),
    Section("Chest, belly and back"), row(2), row(3), row(4), row(5), row(6), row(7),
    Section("Shoulders and arms"), row(8), row(9), row(10), row(11), row(12), row(13),
    Section("Legs"), row(14), row(15), row(16), row(17), row(18), row(19),
    Section("Neck"), row(20), row(21),
};
static_assert(count(items) == count(parts) + 6, "one row for each part");

} // namespace

const Page bodyShapePage = {.title = "Body shape", .items = items, .opened = open};
