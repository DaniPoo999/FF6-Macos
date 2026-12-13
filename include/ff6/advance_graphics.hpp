#pragma once
#include "ff6/battle_monster_graphics.hpp"

namespace ff6 {
inline constexpr std::string_view advance_graphics_resource = "mod_gba_graphics_v1";
inline constexpr std::string_view advance_graphics_hash =
    "afe615fa80af144552d1464ff72f99d8e98b359627b6d8ab4a5945a1b416c70f";

struct AdvanceGraphics {
    // Additional graphic slots after the 416 native monster and Esper slots.
    // These are static images, not animation scripts.
    std::array<MonsterGraphic, 4> summons;
    std::array<MonsterGraphic, 39> monsters;
    // Graphics 76 and 415 used by secondary summon actions. They differ
    // from the native records at the same indexes.
    std::array<MonsterGraphic, 2> other_summons;
};
Bytes extract_advance_graphics(ByteView gba);
AdvanceGraphics decode_advance_graphics(ByteView resource);
} // namespace ff6
