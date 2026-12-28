#include "check.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "core/script_slot.hpp"
#include "ol/ol.hpp"

#include <cstring>
#include <string>

using namespace ol;

/* Taking part in one of the game's scripts. */

namespace {

constexpr int32_t slotCount = 0x1800 / 8;
constexpr int32_t right = 700; /* the variable that the game looks at */
uintptr_t variables[slotCount + 1];
alignas(8) uint8_t older[0x400];
alignas(8) uint8_t newer[0x400];
alignas(8) uint8_t ended[0x400];
const void *scripts[16];
const void *list = scripts;
uint8_t scriptClass;
uint8_t contextClass;
int32_t questions;

/* As in the game: from the variable to the context, to the script, to its number. */
void number(uint32_t *out) {
    questions++;
    *out = 0;
    if (const uintptr_t context = variables[right]; context != 0) {
        uintptr_t script = 0;
        std::memcpy(&script, reinterpret_cast<const uint8_t *>(context) + 8, sizeof script);
        std::memcpy(out, reinterpret_cast<const uint8_t *>(script) + 0x350, sizeof *out);
    }
}

void fill(uint8_t *script, uint32_t id, uint8_t state) {
    const void *const functions = &scriptClass;
    std::memcpy(script, &functions, sizeof functions);
    std::memcpy(script + 0x350, &id, sizeof id);
    script[0x34c] = state;
    std::memcpy(script + 0x380, &list, sizeof list);
}

void start() {
    test::start();
    resetScriptSlot();
    std::memset(variables, 0, sizeof variables);
    variables[slotCount - 1] = 5; /* one that is in use */
    questions = 0;
    fill(older, 52, 2);
    fill(newer, 258, 2);
    fill(ended, 11, 7);
    std::memset(scripts, 0, sizeof scripts);
    scripts[0] = newer;
    scripts[1] = ended;
    scripts[3] = older;
    test::put(addresses::objectNumber, number);
    test::put(addresses::scriptThreads, &list);
    test::put(addresses::scriptThreadClass, &scriptClass);
    test::put(addresses::scriptContextClass, &contextClass);
    threadEnd = [] { return reinterpret_cast<uintptr_t>(&variables[slotCount]); };
}

bool isClean() {
    for (int32_t i = 0; i < slotCount - 1; i++) {
        if (variables[i] != 0) {
            return false;
        }
    }
    return variables[slotCount - 1] == 5;
}

} // namespace

TEST(takesPartInTheOldestScript) {
    start();
    CHECK_EQUAL(runningScript(), 0U);
    {
        const ScriptScope script;
        CHECK(static_cast<bool>(script));
        CHECK_EQUAL(runningScript(), 52U);
        {
            const ScriptScope inner; /* leaves it to the outer one */
            CHECK(static_cast<bool>(inner));
        }
        CHECK_EQUAL(runningScript(), 52U);
    }
    CHECK_EQUAL(runningScript(), 0U);
    CHECK(isClean());
    questions = 0;
    {
        const ScriptScope again;
    }
    CHECK(questions < 3); /* it knows the place now */
    CHECK(isClean());
}

/* Or the game forgets the request again. */
TEST(modelsAreAskedForByAScript) {
    static uint32_t asked;
    static uint32_t released;
    start();
    asked = released = 0;
    test::put(natives::modelRequest, +[](NativeContext * /*context*/) { asked = runningScript(); });
    test::put(natives::modelRelease, +[](NativeContext * /*context*/) { released = runningScript(); });
    requestModel(5);
    releaseModel(5);
    CHECK_EQUAL(asked, 52U);
    CHECK_EQUAL(released, 52U);
    CHECK(isClean());
}

TEST(staysOutWithoutAScript) {
    start();
    std::memset(scripts, 0, sizeof scripts);
    scripts[0] = ended;
    {
        const ScriptScope script;
        CHECK(!script);
    }
    scripts[1] = older; /* a save is loaded now */
    {
        const ScriptScope script;
        CHECK(static_cast<bool>(script));
    }
    CHECK(isClean());
}

TEST(tellsThePlayerWithoutAScript) {
    using Explode = test::Recorded<natives::vehicleExplode>;
    using Crew = test::Recorded<natives::playerCrew>;
    start();
    Explode::use();
    Crew::use();
    std::memset(scripts, 0, sizeof scripts);
    Vehicle(Handle{5}).explode();
    CHECK_EQUAL(Explode::count, 0);
    CHECK(test::game.help.find("not ready") != std::string::npos);
    test::game.help.clear();
    test::game.clock += 60'000'000; /* the same text is not shown again while it is there */
    Person(Handle{6}).followPlayer();
    CHECK_EQUAL(Crew::count, 0);
    CHECK(test::game.help.find("not ready") != std::string::npos);

    scripts[0] = older;
    test::game.help.clear();
    Vehicle(Handle{5}).explode();
    CHECK_EQUAL(Explode::count, 1);
    CHECK(test::game.help.empty());
    CHECK(isClean());
}

TEST(givesUpWhenTheGameNeverAgrees) {
    start();
    test::put(
        addresses::objectNumber, +[](uint32_t *out) {
            questions++;
            *out = 0;
        });
    {
        const ScriptScope script;
        CHECK(!script);
    }
    CHECK(isClean());
    questions = 0;
    {
        const ScriptScope script;
        CHECK(!script);
    }
    CHECK(questions < 3); /* it does not look again */
    resetScriptSlot();
}

TEST(leavesARunningScriptAlone) {
    start();
    test::put(addresses::objectNumber, +[](uint32_t *out) { *out = 77; });
    {
        const ScriptScope script;
        CHECK(static_cast<bool>(script));
    }
    CHECK(isClean());
}
