#pragma once
#include "ff6/battle_magitek.hpp"
#include "ff6/esper.hpp"
#include <functional>

namespace ff6 {
inline constexpr std::string_view advance_magic_resource = "mod_gba_magic_v1";
inline constexpr std::string_view advance_magic_hash =
    "954db1cf7b11c30981e221a1daf553b600f2af6f414e26b030ef02b1e08a680e";

using AdvanceMagicOrder = std::array<std::uint8_t, 57>;
// As in BattleCommandData::magic_order, maps spell ID to display position.
AdvanceMagicOrder advance_magic_order(const std::array<std::uint8_t, 54>& native_order,
                                      const std::array<std::uint8_t, 3>& categories);

// Each array is zero-based within the extension. Teaching IDs below 54 refer
// to native spells. IDs 54..56 refer to spells[0..2], never SNES summons.
// Only the first four summon rows have ownership, AP and level-up records.
struct AdvanceMagic {
    static constexpr std::size_t first_esper = 27, first_spell = 54;
    std::array<Esper, 4> espers;
    std::array<BattleMagicEffect, 3> spells;
    std::array<BattleMagicEffect, 8> summons;
    struct Variant {
        std::uint8_t owner, threshold, action;
    };
    std::array<Variant, 4> variants;
    // At command submission only. Returns a local action, retaining the
    // original equipped Esper for MP, learning and one-use accounting.
    std::size_t choose_summon(std::size_t owner, const std::function<std::uint8_t()>& draw) const;
};

// The Builder validates the complete US source first. This projection pins
// just the selected data rows. The reader also supports synthetic fixtures.
Bytes extract_advance_magic(ByteView gba);
AdvanceMagic decode_advance_magic(ByteView resource);
// Lookup after submission, where a summon can be any of its rolled actions.
// Reject mismatched command/ID pairs and all native bank lookups.
const BattleMagicEffect& advance_magic_effect(const AdvanceMagic& data, const BattleQueuedCommand& cast);
} // namespace ff6
