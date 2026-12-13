#pragma once
#include "ff6/advance_magic.hpp"
#include "ff6/advance_progress.hpp"

namespace ff6 {
// Only learnable, enabled actions enter the turn menu. All positions are
// shared across actors, including Gogo's union of the participating party.
struct AdvanceSpellMenu {
    AdvanceMagic effects;
    std::array<std::uint8_t, 3> categories;
    explicit AdvanceSpellMenu(const ContentPack& pack);
    BattleSpellList party_list(const BattleCommandData&, const LearnedAbilities&,
                               const std::array<std::optional<std::uint8_t>, 4>& actors,
                               const AdvanceProgress&, std::uint8_t order, GameTime time) const;
    BattleSpellList actor_list(const BattleCommandData&, const BattleSpellList& party,
                               const Roster&, const AdvanceProgress&, std::uint8_t actor,
                               std::uint8_t slot, std::uint8_t relic_effects) const;
};
} // namespace ff6
