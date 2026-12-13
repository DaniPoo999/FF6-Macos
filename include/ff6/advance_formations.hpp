#pragma once
#include "ff6/battle_party.hpp"

namespace ff6 {
inline constexpr std::string_view advance_formations_resource = "mod_gba_formations_v1";
inline constexpr std::string_view advance_formations_hash =
    "43942a7a20cbfd473f86ae721a7e513312e5429ef5a602ccc1bedd4e6358896a";

// Extension-only identities. Do not select these in ordinary SNES battles,
// including the original versions of encounters revisited in the Shrine.
struct AdvanceFormations {
    static constexpr std::size_t first = 576, first_enemy = 384;
    static constexpr std::size_t first_event_group = 160, first_random_group = 240;
    std::array<BattleFormation, 69> formations;
    std::array<std::array<std::uint16_t, 2>, 57> event_groups;
    std::array<std::array<std::uint16_t, 4>, 11> random_groups;
    // Both AI offsets refer to this resource's scripts, not the SNES bank.
    std::array<BattleAiProgram, 39> ai;
    Bytes scripts;

    const BattleFormation& at(std::size_t id) const {
        return formations.at(id - first);
    }
    const BattleAiProgram& ai_at(std::size_t enemy) const {
        return ai.at(enemy - first_enemy);
    }
    const auto& event_group(std::size_t id) const {
        return event_groups.at(id - first_event_group);
    }
    const auto& random_group(std::size_t id) const {
        return random_groups.at(id - first_random_group);
    }
};
Bytes extract_advance_formations(ByteView gba);
AdvanceFormations decode_advance_formations(ByteView resource);
} // namespace ff6
