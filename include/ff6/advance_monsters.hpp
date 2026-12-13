#pragma once
#include "ff6/battle_stats.hpp"

namespace ff6 {
inline constexpr std::string_view advance_monsters_resource = "mod_gba_monsters_v1";
inline constexpr std::string_view advance_monsters_hash =
    "fcadcfea7a592e8c59bb4f8d2a4dcd96698d7ea3159dfe93abe2ed698fab1888";

// All 39 physical records, including unlisted variants of Bestiary entries.
// Full Advance names stay separate from the fixed ten-glyph SNES field.
struct AdvanceMonsters {
    static constexpr std::size_t first = 384;
    std::array<MonsterStatsRecord, 39> records;
    std::array<std::string, 39> names;
    const MonsterStatsRecord& at(std::size_t identity) const {
        return records.at(identity - first);
    }
    const std::string& name(std::size_t identity) const {
        return names.at(identity - first);
    }
};
Bytes extract_advance_monsters(ByteView gba);
AdvanceMonsters decode_advance_monsters(ByteView resource);
} // namespace ff6
