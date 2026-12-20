#pragma once
#include "ff6/battle_monster_graphics.hpp"
#include <optional>

namespace ff6 {
inline constexpr std::string_view advance_graphics_resource = "mod_gba_graphics_v2";
inline constexpr std::string_view advance_graphics_hash =
    "65e93cc802c5ccc0a490a9779521648d40467cbf9d1b2a481e06f8b22ba02126";

struct AdvanceGraphics {
    // Additional graphic slots after the 416 native monster and Esper slots.
    // These are static images, not animation scripts.
    std::array<MonsterGraphic, 4> summons;
    std::array<MonsterGraphic, 39> monsters;
    // A rematch keeps its own enemy ID, stats, placement and script.
    // Only its artwork is shared. These slots have no embedded tiles.
    std::array<std::optional<std::uint16_t>, 39> shared_monsters{};
    // Graphics 76 and 415 used by secondary summon actions. They differ
    // from the native records at the same indexes.
    std::array<MonsterGraphic, 2> other_summons;
};
Bytes extract_advance_graphics(ByteView gba);
AdvanceGraphics decode_advance_graphics(ByteView resource);
// Resolve shared records through the active SNES artwork selection.
AdvanceGraphics load_advance_graphics(const ContentPack& pack);
} // namespace ff6
