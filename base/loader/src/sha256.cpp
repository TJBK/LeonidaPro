#include "ol_loader/sha256.hpp"

#include <algorithm>
#include <bit>

namespace ol::loader {

namespace {

constexpr std::array<uint32_t, 64> roundConstants = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

constexpr size_t blockSize = 64;
using State = std::array<uint32_t, 8>;

void addBlock(State &state, const uint8_t *block) {
    std::array<uint32_t, 64> words;
    for (size_t i = 0; i < 16; i++) {
        const uint8_t *const bytes = block + (i * 4);
        words[i] = (uint32_t{bytes[0]} << 24U) | (uint32_t{bytes[1]} << 16U) | (uint32_t{bytes[2]} << 8U) | bytes[3];
    }
    for (size_t i = 16; i < words.size(); i++) {
        const uint32_t early = words[i - 15];
        const uint32_t late = words[i - 2];
        words[i] = words[i - 16] + (std::rotr(early, 7) ^ std::rotr(early, 18) ^ (early >> 3U)) + words[i - 7] +
                   (std::rotr(late, 17) ^ std::rotr(late, 19) ^ (late >> 10U));
    }
    auto [a, b, c, d, e, f, g, h] = state;
    for (size_t i = 0; i < words.size(); i++) {
        const uint32_t first = h + (std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25)) + ((e & f) ^ (~e & g)) +
                               roundConstants[i] + words[i];
        const uint32_t second = (std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + first;
        d = c;
        c = b;
        b = a;
        a = first + second;
    }
    const State added = {a, b, c, d, e, f, g, h};
    for (size_t i = 0; i < state.size(); i++) {
        state[i] += added[i];
    }
}

int32_t digitOf(char letter) {
    return letter >= '0' && letter <= '9' ? letter - '0' : letter >= 'a' && letter <= 'f' ? letter - 'a' + 10 : -1;
}

} // namespace

Checksum checksumOf(std::span<const uint8_t> data) {
    State state = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    const size_t rest = data.size() % blockSize;
    const size_t whole = data.size() - rest;
    for (size_t at = 0; at < whole; at += blockSize) {
        addBlock(state, data.data() + at);
    }
    std::array<uint8_t, 2 * blockSize> end = {}; /* what is left, a mark, and the number of bits in the last 8 bytes */
    std::ranges::copy(data.last(rest), end.begin());
    end[rest] = 0x80;
    const size_t size = rest + 9 > blockSize ? 2 * blockSize : blockSize;
    const uint64_t bits = uint64_t{data.size()} * 8;
    for (size_t i = 0; i < 8; i++) {
        end[size - 1 - i] = static_cast<uint8_t>(bits >> (8 * i));
    }
    for (size_t at = 0; at < size; at += blockSize) {
        addBlock(state, end.data() + at);
    }
    Checksum sum;
    for (size_t i = 0; i < sum.size(); i++) {
        sum[i] = static_cast<uint8_t>(state[i / 4] >> (24 - (8 * (i % 4))));
    }
    return sum;
}

std::optional<Checksum> readChecksum(std::string_view text, std::string_view file) {
    Checksum sum;
    constexpr size_t digits = 2 * sum.size();
    if (text.size() < digits + 2 || text[digits] != ' ' || (text[digits + 1] != ' ' && text[digits + 1] != '*')) {
        return std::nullopt;
    }
    for (size_t i = 0; i < sum.size(); i++) {
        const int32_t high = digitOf(text[2 * i]);
        const int32_t low = digitOf(text[(2 * i) + 1]);
        if (high < 0 || low < 0) {
            return std::nullopt;
        }
        sum[i] = static_cast<uint8_t>((high * 16) + low);
    }
    std::string_view name = text.substr(digits + 2);
    name = name.substr(0, name.find_first_of("\r\n"));
    return name == file ? std::optional(sum) : std::nullopt;
}

} // namespace ol::loader
