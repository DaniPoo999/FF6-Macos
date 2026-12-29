#pragma once
#include "ff6/advance_den_treasures.hpp"
#include "ff6/advance_learning.hpp"
#include "ff6/battle_formation.hpp"
#include "ff6/battle_state.hpp"
namespace ff6 {
struct AdvanceCredit;
// Called once at battle return, including scripted endings without rewards.
void credit_advance_battle(AdvanceProgress&, const AdvanceCredit&, const BattleState&,
                           const BattlePreparation&, std::uint16_t identity, bool victory);
struct BattleRewardItem {
    ItemId item = 255;
    std::uint8_t quantity = 0;
};
struct BattleRewardData {
    EsperData espers{};
    std::array<std::uint8_t, 64> terrain_dances = [] {
        std::array<std::uint8_t, 64> result{}; result.fill(255); return result;
    }();
    std::array<std::uint8_t, 512> magic_points{};
    std::array<std::array<std::uint8_t, 2>, item_count> item_magic{}; // rate, spell
    std::optional<AdvanceEspers> advance_espers{};
    std::vector<AdvanceDenReward> formation_rewards;
};
BattleRewardData load_battle_reward_data(const ContentPack&);
struct BattleLearnedSpell { std::uint8_t character = 0, spell = 0; };
struct BattleRewards {
    std::uint8_t magic_points = 0;
    bool announce_magic_points = false, learned_dance = false;
    bool dispelled_cursed_shield = false;
    // Ordinary victories publish this into the retained AI-variable owner.
    // Coliseum/scripted returns do not perform equipped-item learning.
    std::optional<std::uint8_t> cursed_shield_battles;
    std::vector<BattleLearnedSpell> learned_spells;
    std::vector<std::uint8_t> learned_lores; // Attack identities, in announcement order.
    std::uint32_t experience = 0, gil = 0;
    std::vector<BattleRewardItem> items;
    std::vector<std::uint8_t> levelled_characters;
    // First battle slot to unlock each technique family during this victory.
    std::optional<std::uint8_t> learned_bushido_by, learned_blitz_by;
};
// Ordinary victory commits vitals, inventory, AP learning and level bonuses together.
// Shared persistent return state. Scripted exits use this without EXP/gil/drop
// awards; victory applies the same state before calculating rewards.
// C2/4A07 learns every eligible original monster, including hidden slots.
void learn_battle_rages(LearnedAbilities&, const BattleFormation&);
void retain_battle_party(const BattleState& battle, const BattleParty& party,
                        Roster& roster, Inventory& inventory);
BattleRewards award_colosseum_victory(const BattleState&, const BattleParty&, Roster&,
                                       Inventory&, ItemId prize);
BattleRewards award_battle_victory(BattleState& battle, const BattleParty& party,
                                    const BattlePreparation& preparation,
                                    const MonsterStatsData& monsters, const PartyData& growth,
                                    const std::array<std::uint8_t, 256>& random,
                                    Roster& roster, Inventory& inventory, bool on_veldt = false,
                                    const BattleRewardData& learning = {},
                                    BattleFormationSelection selection = {512, 512},
                                    bool morph_available = false,
                                    std::uint8_t cursed_shield_battles = 0,
                                    AdvanceProgress* advance = nullptr);
} // namespace ff6
