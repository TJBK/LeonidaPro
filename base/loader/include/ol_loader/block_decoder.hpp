#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace ol::loader {

using Color = std::array<uint8_t, 4>;     /* red, green, blue, opacity */
using PixelBlock = std::array<Color, 16>; /* 4 by 4, row by row */

/* The two formats in which the game keeps its pictures. Each block of them is on its own. */
constexpr size_t bc1Size = 8;
constexpr size_t bc7Size = 16;

PixelBlock decodeBc1(std::span<const uint8_t, bc1Size> block);
PixelBlock decodeBc7(std::span<const uint8_t, bc7Size> block);

} // namespace ol::loader
