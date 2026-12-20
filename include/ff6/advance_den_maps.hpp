#pragma once
#include "ff6/bytes.hpp"
#include <array>
#include <string_view>

namespace ff6 {
inline constexpr std::string_view advance_den_maps_resource = "mod_gba_den_maps_v2";
inline constexpr std::string_view advance_den_maps_hash =
    "32c5e6f6000c2a9840649186bb96f6fc115cb75edb45ef3af2a03ab85751d276";

// The Den and Shrine share the extension of the field layout table.
// Empty layer data denotes the normal explicit zero-layout clear.
struct AdvanceDenMap {
    std::array<std::uint8_t, 33> properties;
    std::array<std::uint8_t, 3> composition; // Effective style after field initialization.
    bool background3_below_actors = false;
    std::array<Bytes, 3> layouts;
};
constexpr bool is_advance_extra_map(std::uint16_t identity) {
    return (identity >= 415 && identity <= 430) || identity == 229 || identity == 230;
}
Bytes extract_advance_den_maps(ByteView gba);
AdvanceDenMap decode_advance_den_map(ByteView resource, std::uint16_t identity);
} // namespace ff6
