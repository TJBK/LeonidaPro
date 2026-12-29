#include "check.hpp"
#include "hidden_game.hpp"

#include "ol_loader/strays.hpp"
#include "ol_loader/system_memory.hpp"

#include <filesystem>
#include <fstream>

#include <unistd.h>

using namespace ol::loader;

/* The data of the game is not looked through here. */
std::vector<Mapping> ol::loader::mappingsOf(pid_t /*id*/) { return {}; }

namespace {

bool canBe(uint64_t address, const std::string &before, const std::string &at) {
    const auto bytes = [](const std::string &text) { return std::span(reinterpret_cast<const uint8_t *>(text.data()), text.size()); };
    return canBeHandedOut(address, bytes(before), bytes(at));
}

} // namespace

TEST(nobodyHandsOutTheMiddleOfAText) {
    using namespace std::string_literals;
    CHECK(!canBe(0x200220000, "crate: V", "ice City")); /* seen on a console */
    CHECK(!canBe(0x200220000, "ice City", "\0Yellow "s));
    CHECK(!canBe(0x20028ca44, "\0\0\0\0\0\0\0\0"s, "\0\0\0\0\0\0\0\0"s)); /* the middle of a number */
}

TEST(theStartOfAThingCanBeHandedOut) {
    using namespace std::string_literals;
    CHECK(canBe(0x200220003, "a text.\0"s, "Another "));
    CHECK(canBe(0x200220010, "\xcc\xcc\xcc\xcc\xcc\xcc\xcc\xcc"s, "UH\x89\xe5""AWAV"s)); /* a function */
    CHECK(canBe(0x200220010, "\0\0\0\0\0\0\0\0"s, "\0\0\0\0\0\0\0\0"s));
    CHECK(canBe(0x200220003, "", ""));
}

TEST(remembersWhatLookedLikeTheMenuBefore) {
    HiddenGame hidden{newest()};
    fakeProcess.start = 1000;
    const std::string folder = "/tmp/strays-" + std::to_string(getpid());
    std::filesystem::create_directory(folder);
    const Stray strays[] = {{.place = 0x900, .value = 0x880000010}, {.place = 0x100, .value = 0x880000020}};
    constexpr uint64_t region = 0x880000000;
    CHECK(readStraysBefore(folder, hidden.game(), region).empty());
    CHECK(writeStraysBefore(folder, hidden.game(), region, strays));
    CHECK((readStraysBefore(folder, hidden.game(), region) == std::vector<uint64_t>{0x100, 0x900}));
    CHECK(readStraysBefore(folder, hidden.game(), region + 0x4000).empty());

    fakeProcess.start = 2000; /* another run of the game */
    CHECK(readStraysBefore(folder, hidden.game(), region).empty());
    fakeProcess.start = 1000;
    std::fstream(folder + "/loader.strays", std::ios::in | std::ios::out | std::ios::binary).seekp(56).put('x'); /* damaged */
    CHECK(readStraysBefore(folder, hidden.game(), region).empty());
    CHECK(!findStrays(hidden.game(), region, 0x1000)); /* not a byte could be looked at */
    std::filesystem::remove_all(folder);
}
