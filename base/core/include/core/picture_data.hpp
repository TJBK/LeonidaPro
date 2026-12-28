#pragma once

#include "ol/types.hpp"

namespace ol {

/* The start of the answer with a picture. What follows are the blocks of the game's texture, in tiles as the graphics
 * chip wants them. */
struct PictureData {
    enum class Format : uint8_t { Bc1 = 71, Bc7 = 98 };
    enum class Tiles : uint8_t { Small = 5, Large = 9 };

    static constexpr uint32_t blockWidth = 4; /* in pixels, and as high */

    uint32_t width;
    uint32_t height;
    Format format;
    Tiles tiles;

    [[nodiscard]] constexpr bool isKnown() const {
        constexpr uint32_t longest = 2048;
        const bool hasSize = width - 1 < longest && height - 1 < longest;
        return hasSize && (format == Format::Bc1 || format == Format::Bc7) &&
               (tiles == Tiles::Small || tiles == Tiles::Large);
    }

    [[nodiscard]] constexpr uint32_t blockSize() const { return format == Format::Bc1 ? 8 : 16; }
    [[nodiscard]] constexpr uint32_t tileSize() const { return tiles == Tiles::Small ? 0x1000 : 0x10000; }

    /* In blocks. */
    [[nodiscard]] constexpr uint32_t tileHeight() const { return tiles == Tiles::Small ? 16 : 64; }
    [[nodiscard]] constexpr uint32_t tileWidth() const { return tileSize() / blockSize() / tileHeight(); }

    [[nodiscard]] constexpr uint32_t tilesAcross() const { return roundUp(width, tileWidth() * blockWidth); }
    [[nodiscard]] constexpr uint32_t tilesDown() const { return roundUp(height, tileHeight() * blockWidth); }
    [[nodiscard]] constexpr uint32_t size() const { return tilesAcross() * tilesDown() * tileSize(); }

  private:
    static constexpr uint32_t roundUp(uint32_t length, uint32_t part) { return (length + part - 1) / part; }
};

} // namespace ol
