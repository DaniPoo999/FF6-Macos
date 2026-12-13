#pragma once
#include "ff6/advance_magic.hpp"

namespace ff6 {
// Prepared commands use spell IDs 54..56 or summon action IDs 27..34,
// including any variant already selected at submission. The MP charge
// remains that of the original selection, even for an alternate action.
BattleAttackResult resolve_advance_magic(BattleState& state, std::uint8_t attacker,
                                         BattleQueuedCommand command, const AdvanceMagic& advance,
                                         const BattleMagicData& data);
} // namespace ff6
