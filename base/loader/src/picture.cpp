#include "ol_loader/picture.hpp"

#include <algorithm>
#include <cstring>
#include <string_view>

#include "core/picture_data.hpp"

namespace ol::loader {

namespace {

/* Where a block is in its tile: which bit of its column or row each bit of its place is, from the lowest one on. A
 * small tile has the first of them. */
constexpr std::string_view bitsOfBc1 = "xyyxxyxyxyxyx";
constexpr std::string_view bitsOfBc7 = "yyxxyxyxyxyx";

uint32_t placeInTile(std::string_view bits, uint32_t tileBlocks, uint32_t x, uint32_t y) {
    uint32_t place = 0;
    for (uint32_t bit = 0; (1U << bit) < tileBlocks; bit++) {
        uint32_t &from = bits[bit] == 'x' ? x : y;
        place |= (from & 1U) << bit;
        from >>= 1U;
    }
    return place;
}

PixelBlock decode(const PictureData &picture, std::span<const uint8_t> block) {
    return picture.format == PictureData::Format::Bc1 ? decodeBc1(block.first<bc1Size>())
                                                      : decodeBc7(block.first<bc7Size>());
}

/* --- PNG ------------------------------------------------------------------------------------- */

void appendNumber(std::string &out, uint32_t number) {
    for (const uint32_t shift : {24U, 16U, 8U, 0U}) {
        out += static_cast<char>(number >> shift);
    }
}

uint32_t checksum(std::string_view bytes) {
    static const auto table = [] {
        std::array<uint32_t, 256> values = {};
        for (uint32_t i = 0; i < values.size(); i++) {
            uint32_t value = i;
            for (int32_t bit = 0; bit < 8; bit++) {
                value = (value >> 1U) ^ ((value & 1U) != 0 ? 0xedb88320U : 0U);
            }
            values[i] = value;
        }
        return values;
    }();
    uint32_t sum = 0xffffffffU;
    for (const char byte : bytes) {
        sum = table[(sum ^ static_cast<uint8_t>(byte)) & 0xffU] ^ (sum >> 8U);
    }
    return ~sum;
}

void appendChunk(std::string &out, std::string_view name, std::string_view data) {
    appendNumber(out, static_cast<uint32_t>(data.size()));
    const size_t start = out.size();
    out.append(name).append(data);
    appendNumber(out, checksum(std::string_view(out).substr(start)));
}

/* What PNG wants around its data, which can be in blocks that are not made smaller. */
std::string wrap(std::string_view data) {
    constexpr size_t longest = 0xffff;
    constexpr uint32_t prime = 65521;
    uint32_t low = 1;
    uint32_t high = 0;
    for (const char byte : data) {
        low = (low + static_cast<uint8_t>(byte)) % prime;
        high = (high + low) % prime;
    }
    std::string out = "\x78\x01";
    while (!data.empty()) {
        const auto length = static_cast<uint32_t>(std::min(data.size(), longest));
        out += static_cast<char>(length == data.size() ? 1 : 0);
        for (const uint32_t number : {length, ~length}) {
            out += static_cast<char>(number);
            out += static_cast<char>(number >> 8U);
        }
        out.append(data.substr(0, length));
        data.remove_prefix(length);
    }
    appendNumber(out, (high << 16U) | low);
    return out;
}

} // namespace

std::optional<Image> readPicture(std::span<const uint8_t> bytes) {
    PictureData picture = {};
    if (bytes.size() < sizeof picture) {
        return std::nullopt;
    }
    std::memcpy(&picture, bytes.data(), sizeof picture);
    const std::span<const uint8_t> data = bytes.subspan(sizeof picture);
    if (!picture.isKnown() || data.size() < picture.size()) {
        return std::nullopt;
    }
    Image image = {.width = picture.width, .height = picture.height};
    image.pixels.resize(size_t{image.width} * image.height);
    const std::string_view bits = picture.format == PictureData::Format::Bc1 ? bitsOfBc1 : bitsOfBc7;
    const uint32_t tileBlocks = picture.tileSize() / picture.blockSize();
    constexpr uint32_t side = PictureData::blockWidth;
    for (uint32_t top = 0; top < image.height; top += side) {
        for (uint32_t left = 0; left < image.width; left += side) {
            const uint32_t x = left / side;
            const uint32_t y = top / side;
            const uint32_t tile = ((y / picture.tileHeight()) * picture.tilesAcross()) + (x / picture.tileWidth());
            const uint32_t block =
                (tile * tileBlocks) + placeInTile(bits, tileBlocks, x % picture.tileWidth(), y % picture.tileHeight());
            const PixelBlock pixels = decode(picture, data.subspan(size_t{block} * picture.blockSize()));
            for (uint32_t row = 0; row < std::min(side, image.height - top); row++) {
                for (uint32_t column = 0; column < std::min(side, image.width - left); column++) {
                    image.pixels[(size_t{top + row} * image.width) + left + column] = pixels[(row * side) + column];
                }
            }
        }
    }
    return image;
}

std::string writePng(const Image &image) {
    constexpr std::string_view signature = "\x89PNG\r\n\x1a\n";
    constexpr std::string_view format("\x08\x06\x00\x00\x00", 5); /* 8 bits each for red, green, blue and opacity */
    std::string rows;
    rows.reserve((size_t{image.width} * 4 + 1) * image.height);
    for (size_t row = 0; row < image.height; row++) {
        rows += '\0'; /* the pixels are as they are */
        for (const Color &pixel : std::span(image.pixels).subspan(row * image.width, image.width)) {
            rows.append(pixel.begin(), pixel.end());
        }
    }
    std::string head;
    appendNumber(head, image.width);
    appendNumber(head, image.height);
    head.append(format);

    std::string out(signature);
    appendChunk(out, "IHDR", head);
    appendChunk(out, "IDAT", wrap(rows));
    appendChunk(out, "IEND", "");
    return out;
}

} // namespace ol::loader
