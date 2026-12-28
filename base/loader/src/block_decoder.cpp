#include "ol_loader/block_decoder.hpp"

#include <algorithm>
#include <bit>
#include <utility>

namespace ol::loader {

namespace {

constexpr int32_t pixelCount = 16;

/* Which part of a block each pixel belongs to, for blocks of two and of three parts. */
constexpr std::array<const char *, 64> inTwo = {
    "0011001100110011", "0001000100010001", "0111011101110111", "0001001100110111", "0000000100010011",
    "0011011101111111", "0001001101111111", "0000000100110111", "0000000000010011", "0011011111111111",
    "0000000101111111", "0000000000010111", "0001011111111111", "0000000011111111", "0000111111111111",
    "0000000000001111", "0000100011101111", "0111000100000000", "0000000010001110", "0111001100010000",
    "0011000100000000", "0000100011001110", "0000000010001100", "0111001100110001", "0011000100010000",
    "0000100010001100", "0110011001100110", "0011011001101100", "0001011111101000", "0000111111110000",
    "0111000110001110", "0011100110011100", "0101010101010101", "0000111100001111", "0101101001011010",
    "0011001111001100", "0011110000111100", "0101010110101010", "0110100101101001", "0101101010100101",
    "0111001111001110", "0001001111001000", "0011001001001100", "0011101111011100", "0110100110010110",
    "0011110011000011", "0110011010011001", "0000011001100000", "0100111001000000", "0010011100100000",
    "0000001001110010", "0000010011100100", "0110110010010011", "0011011011001001", "0110001110011100",
    "0011100111000110", "0110110011001001", "0110001100111001", "0111111010000001", "0001100011100111",
    "0000111100110011", "0011001111110000", "0010001011101110", "0100010001110111",
};
constexpr std::array<const char *, 64> inThree = {
    "0011001102212222", "0001001122112221", "0000200122112211", "0222002200110111", "0000000011221122",
    "0011001100220022", "0022002211111111", "0011001122112211", "0000000011112222", "0000111111112222",
    "0000111122222222", "0012001200120012", "0112011201120112", "0122012201220122", "0011011211221222",
    "0011200122002220", "0001001101121122", "0111001120012200", "0000112211221122", "0022002200221111",
    "0111011102220222", "0001000122212221", "0000001101220122", "0000110022102210", "0122012200110000",
    "0012001211222222", "0110122112210110", "0000011012211221", "0022110211020022", "0110011020022222",
    "0011012201220011", "0000200022112221", "0000000211221222", "0222002200120011", "0011001200220222",
    "0120012001200120", "0000111122220000", "0120120120120120", "0120201212010120", "0011220011220011",
    "0011112222000011", "0101010122222222", "0000000021212121", "0022112200221122", "0022001100220011",
    "0220122102201221", "0101222222220101", "0000212121212121", "0101010101012222", "0222011102220111",
    "0002111200021112", "0000211221122112", "0222011101110222", "0002111211120002", "0110011001102222",
    "0000000021122112", "0110011022222222", "0022001100110022", "0022112211220022", "0000000000002112",
    "0002000100020001", "0222122202221222", "0101222222222222", "0111201122012220",
};

/* The pixel of the second and third part whose number has a bit less. In the first part it is always pixel 0. */
constexpr std::array<uint8_t, 64> firstOfTwo = {
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2,  8, 2,  2, 8,
    8,  15, 2,  8,  2,  2,  8,  8,  2,  2,  15, 15, 6,  8,  2,  8,  15, 15, 2, 8,  2, 2,
    2,  15, 15, 6,  6,  2,  6,  8,  15, 15, 2,  2,  15, 15, 15, 15, 15, 2,  2, 15,
};
constexpr std::array<uint8_t, 64> secondOfThree = {
    3, 3,  15, 15, 8, 3,  15, 15, 8,  8, 6,  6, 6,  5,  3,  3,  3, 3,  8, 15, 3, 3, 6, 10, 5, 8,  8, 6,  8,  5,  15, 15,
    8, 15, 3,  5,  6, 10, 8,  15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5,  5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3,  3,
};
constexpr std::array<uint8_t, 64> thirdOfThree = {
    15, 8, 8, 3,  15, 15, 3,  8,  15, 15, 15, 15, 15, 15, 15, 8,  15, 8,  15, 3,  15, 8,
    15, 8, 3, 15, 6,  10, 15, 15, 10, 8,  15, 3,  15, 10, 10, 8,  9,  10, 6,  15, 8,  15,
    3,  6, 6, 8,  15, 3,  15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3,  15, 15, 8,
};

/* How far a pixel is from the first color of its part to the second, in 64 steps. */
constexpr std::array<uint8_t, 4> weights2 = {0, 21, 43, 64};
constexpr std::array<uint8_t, 8> weights3 = {0, 9, 18, 27, 37, 46, 55, 64};
constexpr std::array<uint8_t, 16> weights4 = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

/* What a BC7 block has, in bits, for each of its eight modes. */
struct Mode {
    int32_t parts;
    int32_t partition;
    int32_t rotation;
    int32_t swap;    /* which numbers are for the colors, and which for the opacity */
    int32_t color;   /* of a red, green or blue value */
    int32_t opacity; /* 0 when it has none */
    int32_t lowBits; /* one more bit: 1 for each color, 2 for both colors of a part */
    int32_t index;
    int32_t secondIndex; /* 0 when it has only one number for each pixel */
};

constexpr int32_t ownLowBit = 1;
constexpr int32_t sharedLowBit = 2;

constexpr std::array<Mode, 8> modes = {{
    {.parts = 3,
     .partition = 4,
     .rotation = 0,
     .swap = 0,
     .color = 4,
     .opacity = 0,
     .lowBits = 1,
     .index = 3,
     .secondIndex = 0},
    {.parts = 2,
     .partition = 6,
     .rotation = 0,
     .swap = 0,
     .color = 6,
     .opacity = 0,
     .lowBits = 2,
     .index = 3,
     .secondIndex = 0},
    {.parts = 3,
     .partition = 6,
     .rotation = 0,
     .swap = 0,
     .color = 5,
     .opacity = 0,
     .lowBits = 0,
     .index = 2,
     .secondIndex = 0},
    {.parts = 2,
     .partition = 6,
     .rotation = 0,
     .swap = 0,
     .color = 7,
     .opacity = 0,
     .lowBits = 1,
     .index = 2,
     .secondIndex = 0},
    {.parts = 1,
     .partition = 0,
     .rotation = 2,
     .swap = 1,
     .color = 5,
     .opacity = 6,
     .lowBits = 0,
     .index = 2,
     .secondIndex = 3},
    {.parts = 1,
     .partition = 0,
     .rotation = 2,
     .swap = 0,
     .color = 7,
     .opacity = 8,
     .lowBits = 0,
     .index = 2,
     .secondIndex = 2},
    {.parts = 1,
     .partition = 0,
     .rotation = 0,
     .swap = 0,
     .color = 7,
     .opacity = 7,
     .lowBits = 1,
     .index = 4,
     .secondIndex = 0},
    {.parts = 2,
     .partition = 6,
     .rotation = 0,
     .swap = 0,
     .color = 5,
     .opacity = 5,
     .lowBits = 1,
     .index = 2,
     .secondIndex = 0},
}};

/* Reads a block from its lowest bit on. */
class BitReader {
  public:
    explicit BitReader(std::span<const uint8_t> bytes) : bytes_(bytes) {}

    uint32_t read(int32_t bits) {
        uint32_t value = 0;
        for (int32_t i = 0; i < bits; i++, place_++) {
            value |= ((bytes_[place_ / 8] >> (place_ % 8)) & 1U) << static_cast<uint32_t>(i);
        }
        return value;
    }

  private:
    std::span<const uint8_t> bytes_;
    size_t place_ = 0;
};

/* A value of a few bits, stretched to the whole range of 8 bits. */
uint8_t widen(uint32_t value, int32_t bits) {
    const uint32_t high = value << static_cast<uint32_t>(8 - bits);
    return static_cast<uint8_t>(high | (high >> static_cast<uint32_t>(bits)));
}

uint8_t weightOf(uint32_t index, int32_t bits) {
    switch (bits) {
    case 2:
        return weights2[index];
    case 3:
        return weights3[index];
    default:
        return weights4[index];
    }
}

uint8_t mix(uint8_t from, uint8_t to, uint32_t weight) {
    return static_cast<uint8_t>((((64 - weight) * from) + (weight * to) + 32) >> 6U);
}

int32_t partOf(const Mode &mode, uint32_t partition, int32_t pixel) {
    if (mode.parts == 1) {
        return 0;
    }
    return (mode.parts == 2 ? inTwo[partition] : inThree[partition])[pixel] - '0';
}

bool hasShortIndex(const Mode &mode, uint32_t partition, int32_t pixel) {
    if (pixel == 0) {
        return true;
    }
    if (mode.parts == 2) {
        return pixel == firstOfTwo[partition];
    }
    return mode.parts == 3 && (pixel == secondOfThree[partition] || pixel == thirdOfThree[partition]);
}

/* The two colors of each part. */
using Ends = std::array<std::array<Color, 2>, 3>;

Ends readEnds(BitReader &bits, const Mode &mode) {
    std::array<std::array<std::array<uint32_t, 4>, 2>, 3> raw = {};
    for (size_t channel = 0; channel < 4; channel++) {
        for (int32_t part = 0; part < mode.parts; part++) {
            for (auto &end : raw[part]) {
                end[channel] = bits.read(channel < 3 ? mode.color : mode.opacity);
            }
        }
    }
    const int32_t more = mode.lowBits != 0 ? 1 : 0;
    Ends ends = {};
    for (int32_t part = 0; part < mode.parts; part++) {
        uint32_t low = 0;
        for (size_t end = 0; end < 2; end++) {
            if (mode.lowBits == ownLowBit || (mode.lowBits == sharedLowBit && end == 0)) {
                low = bits.read(1);
            }
            for (size_t channel = 0; channel < 4; channel++) {
                const int32_t size = channel < 3 ? mode.color : mode.opacity;
                const uint32_t value = (raw[part][end][channel] << static_cast<uint32_t>(more)) | low;
                ends[part][end][channel] = size == 0 ? 255 : widen(value, size + more);
            }
        }
    }
    return ends;
}

Color colorOf565(uint32_t value) {
    return {widen(value >> 11U, 5), widen((value >> 5U) & 0x3fU, 6), widen(value & 0x1fU, 5), 255};
}

} // namespace

PixelBlock decodeBc1(std::span<const uint8_t, bc1Size> block) {
    BitReader bits(block);
    const uint32_t first = bits.read(16);
    const uint32_t second = bits.read(16);
    std::array<Color, 4> colors = {colorOf565(first), colorOf565(second)};
    for (size_t channel = 0; channel < 3; channel++) {
        const uint32_t from = colors[0][channel];
        const uint32_t to = colors[1][channel];
        const bool hasFour = first > second; /* or else the last one is see-through */
        colors[2][channel] = static_cast<uint8_t>(hasFour ? ((2 * from) + to) / 3 : (from + to) / 2);
        colors[3][channel] = static_cast<uint8_t>(hasFour ? (from + (2 * to)) / 3 : 0);
    }
    colors[2][3] = 255;
    colors[3][3] = first > second ? 255 : 0;
    PixelBlock pixels = {};
    for (Color &pixel : pixels) {
        pixel = colors[bits.read(2)];
    }
    return pixels;
}

PixelBlock decodeBc7(std::span<const uint8_t, bc7Size> block) {
    PixelBlock pixels = {};
    const auto number = static_cast<size_t>(std::countr_zero(block[0]));
    if (number >= modes.size()) {
        return pixels;
    }
    const Mode &mode = modes[number];
    BitReader bits(block);
    bits.read(static_cast<int32_t>(number) + 1);
    const uint32_t partition = bits.read(mode.partition);
    const uint32_t rotation = bits.read(mode.rotation);
    const bool isSwapped = bits.read(mode.swap) != 0;
    const Ends ends = readEnds(bits, mode);

    std::array<uint8_t, pixelCount> colorWeights = {};
    for (int32_t i = 0; i < pixelCount; i++) {
        const int32_t size = mode.index - (hasShortIndex(mode, partition, i) ? 1 : 0);
        colorWeights[i] = weightOf(bits.read(size), mode.index);
    }
    std::array<uint8_t, pixelCount> opacityWeights = colorWeights;
    if (mode.secondIndex != 0) {
        for (int32_t i = 0; i < pixelCount; i++) {
            opacityWeights[i] = weightOf(bits.read(mode.secondIndex - (i == 0 ? 1 : 0)), mode.secondIndex);
        }
    }
    if (isSwapped) {
        std::swap(colorWeights, opacityWeights);
    }
    for (int32_t i = 0; i < pixelCount; i++) {
        const auto &[from, to] = ends[partOf(mode, partition, i)];
        for (size_t channel = 0; channel < 4; channel++) {
            pixels[i][channel] = mix(from[channel], to[channel], channel < 3 ? colorWeights[i] : opacityWeights[i]);
        }
        if (rotation != 0) {
            std::swap(pixels[i][3], pixels[i][rotation - 1]);
        }
    }
    return pixels;
}

} // namespace ol::loader
