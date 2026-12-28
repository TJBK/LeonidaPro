#include "check.hpp"

#include "core/picture_data.hpp"
#include "ol_loader/picture.hpp"

#include <cstring>
#include <utility>

using namespace ol;
using namespace ol::loader;

namespace {

/* One color in the whole block: mode 6, with the same color at both ends. The low bit of each value is set. */
std::array<uint8_t, bc7Size> plainBc7(const Color &color) {
    std::array<uint8_t, bc7Size> block = {};
    size_t place = 6;
    const auto put = [&](uint32_t value, int32_t bits) {
        for (int32_t i = 0; i < bits; i++, place++) {
            block[place / 8] |= static_cast<uint8_t>(((value >> static_cast<uint32_t>(i)) & 1U) << (place % 8));
        }
    };
    put(1, 1);
    for (const uint8_t value : color) {
        put(value >> 1U, 7);
        put(value >> 1U, 7);
    }
    put(3, 2);
    return block;
}

std::array<uint8_t, bc1Size> plainBc1(uint8_t low, uint8_t high) {
    return {low, high, 0, 0, 0, 0, 0, 0};
}

/* A picture whose blocks are all black but one. */
template <size_t size>
std::vector<uint8_t> pictureWith(const PictureData &picture, size_t place, const std::array<uint8_t, size> &block) {
    std::vector<uint8_t> bytes(sizeof picture + picture.size());
    std::memcpy(bytes.data(), &picture, sizeof picture);
    std::memcpy(&bytes[sizeof picture + (place * size)], block.data(), size);
    return bytes;
}

/* The block that is not black, as its column and row. */
std::pair<uint32_t, uint32_t> findBlock(const Image &image) {
    for (uint32_t i = 0; i < image.pixels.size(); i++) {
        if (image.pixels[i][0] != 0) {
            return {i % image.width / 4, i / image.width / 4};
        }
    }
    return {~0U, ~0U};
}

} // namespace

TEST(decodesABlockOfOneColor) {
    const PixelBlock pixels = decodeBc7(plainBc7({201, 101, 51, 255}));
    CHECK(pixels[0] == (Color{201, 101, 51, 255}));
    CHECK(pixels[15] == pixels[0]);
    CHECK(decodeBc7(std::array<uint8_t, bc7Size>{})[5] == Color{}); /* no known kind of block */
    CHECK(decodeBc1(plainBc1(0x00, 0xf8))[7] == (Color{255, 0, 0, 255}));
}

/* From red to blue, in the steps of the block's numbers. */
TEST(mixesTheColorsOfABlock) {
    const PixelBlock pixels = decodeBc1(std::array<uint8_t, bc1Size>{0x00, 0xf8, 0x1f, 0x00, 0b11100100, 0, 0, 0});
    CHECK(pixels[0] == (Color{255, 0, 0, 255}));
    CHECK(pixels[1] == (Color{0, 0, 255, 255}));
    CHECK(pixels[2] == (Color{170, 0, 85, 255}));
    CHECK(pixels[3] == (Color{85, 0, 170, 255}));
}

TEST(putsTheBlocksInTheirPlace) {
    const auto white = plainBc7({255, 255, 255, 255});
    const PictureData large = {512, 256, PictureData::Format::Bc7, PictureData::Tiles::Large};
    CHECK_EQUAL(large.size(), 0x20000U);
    CHECK(findBlock(*readPicture(pictureWith(large, 1, white))) == std::pair(0U, 1U));
    CHECK(findBlock(*readPicture(pictureWith(large, 4, white))) == std::pair(1U, 0U));
    CHECK(findBlock(*readPicture(pictureWith(large, 4096, white))) == std::pair(64U, 0U));
    const PictureData small = {256, 256, PictureData::Format::Bc7, PictureData::Tiles::Small};
    CHECK_EQUAL(small.size(), 0x10000U);
    CHECK(findBlock(*readPicture(pictureWith(small, 256, white))) == std::pair(16U, 0U));
    CHECK(findBlock(*readPicture(pictureWith(small, 1024, white))) == std::pair(0U, 16U));
    const PictureData half = {512, 256, PictureData::Format::Bc1, PictureData::Tiles::Large};
    CHECK_EQUAL(half.size(), 0x10000U);
}

TEST(refusesAPictureThatIsNotComplete) {
    const PictureData picture = {256, 256, PictureData::Format::Bc7, PictureData::Tiles::Small};
    std::vector<uint8_t> bytes = pictureWith(picture, 0, plainBc7({}));
    bytes.pop_back();
    CHECK(!readPicture(bytes).has_value());
    CHECK(!readPicture({}).has_value());
    bytes.push_back(0);
    bytes[8] = 1;
    CHECK(!readPicture(bytes).has_value());
}

TEST(writesAPng) {
    const std::string png = writePng({.width = 1, .height = 1, .pixels = {{1, 2, 3, 4}}});
    const std::string expected("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\1\0\0\0\1\x08\6\0\0\0\x1f\x15\xc4\x89", 33);
    CHECK_EQUAL(png.substr(0, expected.size()), expected);
    CHECK(png.ends_with(std::string("\0\0\0\0IEND\xae\x42\x60\x82", 12)));
}
