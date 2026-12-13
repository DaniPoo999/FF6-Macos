#pragma once
#include "ff6/bytes.hpp"
#include <array>
#include <string_view>

namespace ff6 {
inline constexpr std::string_view advance_animations_resource = "mod_gba_animations_v1";
inline constexpr std::string_view advance_animations_hash =
    "01f5d24ede3f989abde2517ef177f9a9f3440e16fc695b0ff8aeb4bdac393885";

struct AdvanceAnimations {
    static constexpr std::size_t first_script = 650, first_frame = 2948;
    // Spell 54..56, then summon action 27..34. The first 14 bytes of each
    // row have the native animation definition layout.
    std::array<std::array<std::uint8_t, 15>, 11> definitions;
    // Indexed from first_script. Frame and tile group numbers are shared
    // with the native library. Extra frame offsets below start at zero.
    std::array<std::array<std::uint8_t, 6>, 25> graphics;
    std::array<std::uint16_t, 25> entries;
    std::vector<std::uint16_t> frame_offsets; // Includes the terminal offset.
    Bytes frame_data;
    // Script-local offsets, including branches into shared summon routines.
    // Unused offsets are holes in this separate animation program bank.
    Bytes programs;
    // Supplemental images, each 128 packed four-bit tiles followed by a
    // sixteen-color RGB555 palette. Stored in ascending cartridge order.
    std::array<Bytes, 4> summon_images;
};
Bytes extract_advance_animations(ByteView gba);
AdvanceAnimations decode_advance_animations(ByteView resource);
} // namespace ff6
