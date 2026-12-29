#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace ol::loader {

using Checksum = std::array<uint8_t, 32>;

/* SHA-256. */
Checksum checksumOf(std::span<const uint8_t> data);

/* From a line of sha256sum, which must be about this file. */
std::optional<Checksum> readChecksum(std::string_view text, std::string_view file);

} // namespace ol::loader
