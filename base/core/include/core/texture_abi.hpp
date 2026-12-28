#pragma once
#include "ol/types.hpp"
namespace ol::detail {
struct TextureRequest {
    uint64_t reserved;
    uint32_t count;
    uint32_t reserved2;
    uint32_t stride;
    uint32_t reserved3[5];
    uint64_t texture;
};

static_assert(offsetof(TextureRequest, texture) == 0x28, "texture requests must match the game");

/* A texture that the game has loaded. */
struct GameTexture {
    uint8_t start[0x18];
    uint64_t data;
    uint8_t names[0x18];
    uint16_t width;
    uint16_t height;
    uint16_t depth;
    uint8_t reserved;
    uint8_t format;
    uint8_t tiles;
};

static_assert(offsetof(GameTexture, data) == 0x18, "textures must match the game");
static_assert(offsetof(GameTexture, width) == 0x38, "textures must match the game");
static_assert(offsetof(GameTexture, format) == 0x3f, "textures must match the game");
static_assert(offsetof(GameTexture, tiles) == 0x40, "textures must match the game");
} // namespace ol::detail
