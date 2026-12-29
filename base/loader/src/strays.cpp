#include "ol_loader/strays.hpp"

#include <algorithm>
#include <cstring>

#include <sys/mman.h>

#include "ol_loader/files.hpp"
#include "ol_loader/log.hpp"
#include "ol_loader/system_memory.hpp"
#include "ol_loader/verify.hpp"

namespace ol::loader {

namespace {

constexpr uint64_t expectedMagic = 0x3152545353415f4c; /* "L_ASSTR1" */
constexpr size_t most = 0x10000;                       /* places in the file */

/* The start of the file. The places follow. */
struct Head {
    uint64_t magic;
    uint64_t start; /* of the process */
    uint64_t region;
    uint64_t count;
    uint64_t sum;
    int32_t process;
    int32_t unused;
};

std::string pathIn(const std::string &folder) {
    return folder + "/loader.strays";
}

uint64_t sumOf(std::span<const uint64_t> places) {
    uint64_t sum = 0xcbf29ce484222325;
    for (const uint64_t place : places) {
        sum = (sum ^ place) * 0x100000001b3;
        sum ^= sum >> 32U;
    }
    return sum;
}

bool isText(uint8_t byte) {
    return byte >= 0x20 && byte < 0x7f;
}

} // namespace

std::optional<std::vector<Stray>> findStrays(const Game &game, uint64_t region, uint64_t size) {
    constexpr size_t partSize = size_t{1} << 20U;
    std::vector<uint64_t> words(partSize / sizeof(uint64_t));
    std::vector<Stray> found;
    uint64_t looked = 0;
    for (const Mapping &mapping : mappingsOf(game.process.id())) {
        if (!isInImage(game.base, mapping.start) || (mapping.protection & PROT_WRITE) == 0) {
            continue;
        }
        for (uint64_t at = mapping.start; at < mapping.end; at += partSize) {
            const size_t part = std::min<uint64_t>(partSize, mapping.end - at);
            if (!game.process.readBytes(at, {reinterpret_cast<uint8_t *>(words.data()), part})) {
                log("strays: the data of the game at ", Hex{at}, " cannot be read");
                return std::nullopt;
            }
            looked += part;
            for (size_t i = 0; i < part / sizeof(uint64_t); i++) {
                if (words[i] >= region && words[i] - region < size) {
                    found.push_back({.place = at + (i * sizeof(uint64_t)), .value = words[i]});
                }
            }
        }
    }
    log("strays: ", static_cast<int64_t>(found.size()), " numbers in ", Hex{looked}, " bytes of the game's data look like the menu's memory");
    return looked != 0 ? std::optional(found) : std::nullopt;
}

bool writeStraysBefore(const std::string &folder, const Game &game, uint64_t region, std::span<const Stray> strays) {
    std::vector<uint64_t> places;
    for (const Stray &stray : strays.first(std::min(strays.size(), most))) {
        places.push_back(stray.place);
    }
    Head head = {.magic = expectedMagic, .start = game.process.startedAt().value_or(0), .region = region,
                 .count = places.size(), .sum = sumOf(places), .process = game.process.id(), .unused = 0};
    std::string text(reinterpret_cast<const char *>(&head), sizeof head);
    text.append(reinterpret_cast<const char *>(places.data()), places.size() * sizeof(uint64_t));
    return replaceFile(pathIn(folder), text);
}

std::vector<uint64_t> readStraysBefore(const std::string &folder, const Game &game, uint64_t region) {
    const std::optional<std::string> text = readFile(pathIn(folder).c_str());
    Head head = {};
    if (!text || text->size() < sizeof head) {
        return {};
    }
    std::memcpy(&head, text->data(), sizeof head);
    if (head.magic != expectedMagic || head.process != game.process.id() || head.start != game.process.startedAt().value_or(0) ||
        head.region != region || head.count > most || text->size() != sizeof head + (head.count * sizeof(uint64_t))) {
        return {};
    }
    std::vector<uint64_t> places(head.count);
    if (!places.empty()) {
        std::memcpy(places.data(), text->data() + sizeof head, places.size() * sizeof(uint64_t));
    }
    if (head.sum != sumOf(places)) {
        return {};
    }
    std::ranges::sort(places);
    return places;
}

bool canBeHandedOut(uint64_t address, std::span<const uint8_t> before, std::span<const uint8_t> at) {
    constexpr size_t letters = 3; /* code rarely has as many in a row */
    if (at.empty() || before.size() < letters) {
        return true;
    }
    const bool followsText = std::ranges::all_of(before.last(letters), isText);
    if (followsText && (isText(at[0]) || at[0] == 0)) {
        return false;
    }
    const bool startsText = before.back() == 0 && isText(at[0]);
    return startsText || address % sizeof(uint64_t) == 0;
}

} // namespace ol::loader
