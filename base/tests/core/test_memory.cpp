#include "check.hpp"
#include "game.hpp"

#include "ol/memory.hpp"

using namespace ol;

namespace {

struct Node {
    uint64_t unknown;
    const Node *next;
    float health;
};

uintptr_t addressOf(const auto &variable) {
    return reinterpret_cast<uintptr_t>(&variable);
}

} // namespace

TEST(readsAndWrites) {
    uint32_t number = 7;
    const Vec3 vector = {1.0F, 2.0F, 3.0F};
    test::startWithoutHud();
    CHECK_EQUAL(memory::read<uint32_t>(addressOf(number)), 7);
    CHECK(memory::write<float>(addressOf(number), 2.5F));
    CHECK_EQUAL(memory::read<float>(addressOf(number)), 2.5F);
    CHECK_EQUAL(memory::read<Vec3>(addressOf(vector)).z, 3.0F);
}

TEST(refusesBadAddresses) {
    static const uint8_t code[64] = {};
    const uintptr_t start = addressOf(code);
    test::startWithoutHud();
    CHECK_EQUAL(memory::read<uint64_t>(0), 0);
    CHECK(!memory::write<uint8_t>(0x20, 1));
    CHECK(!memory::isReadable(UINTPTR_MAX, 1));
    CHECK(!memory::isReadable(0x20000, SIZE_MAX));

    test::game.host.imageBase = start;
    test::put(addresses::codeEnd, code + 32);
    CHECK(!memory::isReadable(start, 1));
    CHECK(!memory::isReadable(start + 31, 4));
    CHECK(memory::isReadable(start + 32, 4));
}

TEST(followsPointers) {
    const Node last = {.unknown = 0, .next = nullptr, .health = 80.0F};
    const Node first = {.unknown = 0, .next = &last, .health = 0.0F};
    const Node *const start = &first;
    test::startWithoutHud();
    const uintptr_t health = memory::follow(addressOf(start), offsetof(Node, next), offsetof(Node, health));
    CHECK_EQUAL(memory::read<float>(health), 80.0F);
    CHECK_EQUAL(memory::follow(addressOf(start), offsetof(Node, next), offsetof(Node, next), 0), 0);
}

namespace {

/* The system: everything is there apart from what is taken away. */
struct System {
    uintptr_t gone = 0;     /* a page that is not there */
    uintptr_t readOnly = 0; /* a page */
    int32_t questions = 0;
    uint64_t time = 0; /* each takes */
    bool knowsNothing = false;
    bool saysYesToAll = false;
} pretended;

constexpr uintptr_t pageSize = 0x4000;

int32_t queryMemory(uintptr_t address, uintptr_t *start, uintptr_t *end, uint32_t *protection) {
    const uintptr_t page = address / pageSize * pageSize;
    pretended.questions++;
    test::game.clock += pretended.time;
    if (pretended.knowsNothing || (!pretended.saysYesToAll && (address < 0x20000 || page == pretended.gone))) {
        return -1;
    }
    *start = page;
    *end = page + pageSize;
    *protection = page == pretended.readOnly ? 0x11 : 0x33; /* with the bits for the graphics chip */
    return 0;
}

void startWithSystem(const System &system) {
    pretended = system;
    test::startWithoutHud();
    test::game.host.queryMemory = queryMemory;
    test::frame(); /* the features start */
}

alignas(pageSize) uint8_t threePages[3 * pageSize];

} // namespace

TEST(refusesMemoryThatIsGone) {
    const uintptr_t first = addressOf(threePages);
    const uintptr_t second = first + pageSize;
    startWithSystem({});
    CHECK(memory::write<uint32_t>(second, 7));
    pretended.gone = second;
    test::frame();
    CHECK(!memory::isReadable(second, 4));
    CHECK_EQUAL(memory::read<uint32_t>(second), 0);
    CHECK(!memory::write<uint32_t>(second, 8));
    CHECK(memory::isReadable(second - 4, 4));
    CHECK(!memory::isReadable(second - 4, 8));            /* it only starts on a page that is there */
    CHECK(!memory::isReadable(first, sizeof threePages)); /* and here the middle is missing */
    CHECK(memory::isReadable(second + pageSize, pageSize));
    uintptr_t pointer = second + 16;
    CHECK_EQUAL(memory::readPointer(addressOf(pointer)), 0);
    CHECK_EQUAL(memory::follow(addressOf(pointer), 8, 8), 0);

    pretended.gone = 0; /* the game uses it again */
    test::frame();
    CHECK_EQUAL(memory::read<uint32_t>(second), 7);
    pretended.readOnly = second;
    test::frame();
    CHECK_EQUAL(memory::read<uint32_t>(second), 7);
    CHECK(!memory::write<uint32_t>(second, 9));
    CHECK_EQUAL(memory::read<uint32_t>(second), 7);
}

/* On the console the system says that the pool is not there, and Jason's bag was gone. */
TEST(doesNotAskAboutTheGamesPool) {
    startWithSystem({});
    CHECK(!memory::isReadable(0x18000, 4));
    pretended.knowsNothing = true;
    CHECK(memory::isReadable(0x80422496728, 8));
    CHECK(!memory::isReadable(0x90000000000, 8));
    CHECK(!memory::isReadable(0x7ffffffff00, 8));
}

TEST(asksOncePerPageAndFrame) {
    startWithSystem({});
    test::frame();
    const int32_t before = pretended.questions;
    for (int32_t i = 0; i < 1000; i++) {
        (void)memory::read<uint8_t>(addressOf(threePages) + (static_cast<uintptr_t>(i) * 8));
    }
    CHECK(pretended.questions - before <= 1);
    test::frame();
    const int32_t next = pretended.questions;
    (void)memory::read<uint8_t>(addressOf(threePages));
    CHECK_EQUAL(pretended.questions, next + 1);
}

TEST(doesNotTrustASystemThatIsDifferent) {
    const auto goesOn = [] {
        const int32_t before = pretended.questions;
        const bool isAllowed = memory::isReadable(addressOf(threePages), 4) && memory::isReadable(0x18000, 4);
        return isAllowed && pretended.questions == before; /* only the range counts, as without the check */
    };
    startWithSystem({.knowsNothing = true});
    CHECK(goesOn());
    startWithSystem({.saysYesToAll = true});
    CHECK(goesOn());
    startWithSystem({.time = 50});
    CHECK(goesOn());
    startWithSystem({.time = 3});
    CHECK(!goesOn());
    startWithSystem({});
    CHECK(!goesOn());
}

TEST(knowsWhatTheVersionHas) {
    test::startWithoutHud();
    CHECK(addresses::playerPed.isKnown());
    CHECK(!OffsetId{}.isKnown());
    CHECK(!OffsetId{.index = offsetCount}.isKnown());
    CHECK(areKnown(nullptr));
    CHECK(areKnown(needs<addresses::playerPed, values::defPath>));

    test::remove(values::defPath);
    CHECK(!areKnown(needs<addresses::playerPed, values::defPath>));
    CHECK_EQUAL(values::defPath.get(), 0);
}
