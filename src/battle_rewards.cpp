#include "ff6/battle_rewards.hpp"
#include "ff6/advance_credit.hpp"
#include "ff6/advance.hpp"
#include "ff6/advance_items.hpp"
#include "ff6/advance_magic.hpp"
#include "ff6/battle_dance.hpp"
#include <algorithm>
#include <stdexcept>
#include "rom-materials/battle_reward_experience_cap.macros.inc"
#include "rom-materials/battle_reward_gil_cap.macros.inc"
#include "rom-materials/battle_reward_level_cap.macros.inc"
#include "rom-materials/battle_reward_drop_threshold.macros.inc"
#include "rom-materials/battle_character_vital_caps.macros.inc"
namespace ff6 {
BattleRewardData load_battle_reward_data(const ContentPack& pack) {
    BattleRewardData data;
    data.espers = load_espers(pack);
    if (has_advance_feature(pack, AdvanceFeature::adventures)) {
        data.advance_espers = decode_advance_magic(pack.get(advance_magic_resource)).espers;
        data.formation_rewards = decode_advance_den_rewards(pack.get(advance_den_rewards_resource));
    }
    data.terrain_dances = load_battle_dance(pack).terrain_dances;
    const auto ap = pack.get("data_dfb400_battle_magic_points");
    const auto items = load_item_properties(pack);
    if (ap.size() != 512 || (items.size() != native_item_count * 30 && items.size() != item_count * 30))
        throw std::invalid_argument("Invalid victory learning tables");
    std::copy(ap.begin(), ap.end(), data.magic_points.begin());
    for (std::size_t i = 0; i < items.size() / 30; ++i)
        data.item_magic[i] = {items[i * 30 + 3], items[i * 30 + 4]};
    return data;
}
namespace {
bool has_defeat_status(const BattleState& battle, unsigned slot) {
    constexpr auto statuses = status_mask(BattleStatus::dead) | status_mask(BattleStatus::petrify) |
                              status_mask(BattleStatus::zombie);
    return (battle.status.targets[slot + 4].active & statuses) != 0;
}

// C2/61B6 checks each level crossed in battle. The field's catch-up routine
// stops at the first higher level, but natural magic can be out of order.
void learn_battle_level(LearnedAbilities& learned, const PartyData& growth,
                        const Character& character, std::uint8_t slot, BattleRewards& rewards) {
    if (!character.properties || *character.properties >= 64)
        throw std::invalid_argument("Invalid victory character properties");
    const auto actor = *character.properties;
    if (actor == 0 || actor == 6) {
        auto& progress = learned.magic[actor];
        for (const auto spell : growth.natural_magic[actor == 0 ? 0 : 1]) {
            if (spell.spell >= progress.size() || spell.level > FF6_ROM_VALUE_BATTLE_REWARD_LEVEL_CAP_0)
                throw std::invalid_argument("Invalid natural spell entry");
            if (spell.level == character.level && progress[spell.spell] != 255)
                progress[spell.spell] = 128; // Same pending mastery marker as AP learning.
        }
    } else if (actor == 2 || actor == 5) {
        const auto& levels = actor == 2 ? growth.bushido_levels : growth.blitz_levels;
        auto& known = actor == 2 ? learned.bushido : learned.blitz;
        auto& announcement = actor == 2 ? rewards.learned_bushido_by : rewards.learned_blitz_by;
        const auto it = std::ranges::find(levels, character.level);
        if (it == levels.end()) return;
        const auto bit = static_cast<std::uint8_t>(1U << (it - levels.begin()));
        if (!(known & bit) && !announcement) announcement = slot;
        known |= bit;
    }
}
}

void credit_advance_battle(AdvanceProgress& progress, const AdvanceCredit& credit,
                           const BattleState& battle, const BattlePreparation& preparation,
                           std::uint16_t identity, bool victory) {
    // US Advance 08095EFC runs the common victory hook even in the Coliseum.
    // 0808ED12 handles two scripted encounters on the immediate/escape path.
    // Defeat, Leap and ordinary escape never award a partial list of kills.
    if (!victory && battle.end_event != 2 && battle.end_event != 8) return;
    if (victory && battle.end_event) return;
    // The port constructs each scrolling tier as its own formation. Advance
    // retains the initial encounter identity until the last victory.
    if (battle.entry.final_scrolling) identity = credit.final_formation;
    const auto rules = victory ? std::span<const AdvanceCredit::Rule>(credit.victory)
                               : std::span<const AdvanceCredit::Rule>(credit.special);
    const auto rule = std::ranges::find(rules, identity, &AdvanceCredit::Rule::formation);
    if (!victory && rule == rules.end()) return;
    if (victory && identity == credit.final_formation)
        for (const auto id : credit.prior_tiers) progress.record_defeat(id);
    // 080F4B90 tests the status byte or a forced slot, then the monster ID.
    // Neither current sprite visibility nor Veldt enrollment is a kill.
    for (unsigned slot = 0; slot < preparation.monsters.slots.size(); ++slot) {
        const bool forced = rule != rules.end() && (rule->forced_slots & (0x20U >> slot));
        if (!forced && !has_defeat_status(battle, slot)) continue;
        // 080F4CEC restores the first ID even when a formation change
        // emptied its slot. The retained status still decides eligibility.
        if (slot == 0 && rule != rules.end() && rule->first_monster)
            progress.record_defeat(*rule->first_monster);
        else if (const auto& monster = preparation.monsters.slots[slot])
            progress.record_defeat(monster->identity);
    }
}

void learn_battle_rages(LearnedAbilities& abilities, const BattleFormation& formation) {
    for (const auto& monster : formation.monsters)
        if (monster.monster && *monster.monster < 256) {
            const auto id = *monster.monster;
            abilities.rages[id / 8U] |= 1U << (id % 8U);
        }
}
namespace {
Roster returning_roster(const BattleState& battle, const BattleParty& party, Roster next_roster) {
    // EndBattle calls SaveMorphCounter before rewards or a scripted return.
    // A still-active transformation retains only its unused fraction.
    next_roster.morph_gauge = battle.morph.owner
        ? static_cast<std::uint8_t>((unsigned{battle.morph.saved_gauge} *
                                    (battle.morph.counter >> 8U)) >> 8U)
        : battle.morph.saved_gauge;
    for (unsigned i = 0; i < 4; ++i) {
        if (!party.slots[i].roster_index) continue;
        const auto identity = *party.slots[i].roster_index;
        auto& persistent = next_roster.characters.at(identity);
        if (battle.recruited_characters[i]) {
            next_roster.recruited |= 1U << 11U;
            auto& member = next_roster.membership.at(identity);
            member.enabled = true;
            member.party = next_roster.active_party;
            member.position = static_cast<std::uint8_t>(i);
            // C2/1EA9 preserves the row/visibility bits above membership.
        }
        // UpdateSRAM C2/494C calls RemoveChar for the retained removal mask.
        // Clear membership, including row/position, but keep recruitment,
        // equipment and vitals so the character remains available later.
        if (battle.removed_from_party[i])
            next_roster.membership.at(identity) = {};
        if (battle.shadow_departure == i) {
            // C2/48A6: mercenary departure clears availability and the equipped
            // Esper, but retains equipment, vitals and prior learning.
            next_roster.recruited &= ~(1U << 3U);
            persistent.esper.reset();
        }
        if (battle.inventory.hands[i])
            for (unsigned hand = 0; hand < 2; ++hand) {
                const auto& held = (*battle.inventory.hands[i])[hand];
                persistent.equipment[hand] = held.item ? held.item->identity : ItemId{255};
            }
        const auto& stats = battle.stats[i];
        if (const auto& refreshed = battle.equipment_characters[i]) {
            persistent.hp.boost = refreshed->hp.boost;
            persistent.mp.boost = refreshed->mp.boost;
        }
        // UpdateSRAM preserves only the two documented persistent status bytes.
        persistent.hp.current = stats.hp.current;
        if (stats.mp.maximum) persistent.mp.current = stats.mp.current;
        persistent.status = wrap8(battle.status.targets[i].active);
        persistent.persistent_effects = wrap8(battle.status.targets[i].active >> 24U) & 0xc0U;
    }
    if (battle.end_event == 4) {
        // C2/48E0 removes Gau's entire membership byte and availability bit;
        // the learned set and introduction flag survive his absence.
        for (unsigned slot = 0; slot < 4; ++slot)
            if (party.slots[slot].actor == 11 && party.slots[slot].roster_index)
                next_roster.membership[*party.slots[slot].roster_index] = {};
        next_roster.recruited &= ~(1U << 11U);
    }
    return next_roster;
}

Inventory returning_inventory(const BattleState& battle, const Inventory& field,
                              const std::vector<BattleRewardItem>& drops) {
    if (field.slots.size() != battle.inventory.items.size())
        throw std::invalid_argument("Battle and field inventory capacities disagree");
    // C2/4903 returns interrupted Item and Throw reservations in actor order
    // through C2/62C7. Project from combat each time, including on escape.
    auto bag = battle.inventory;
    auto outstanding = battle.selections.items;
    for (const auto& pending : battle.player_commands.pending)
        if (pending && pending->reserved_item != 255)
            outstanding.at(pending->character) = pending->reserved_item;
    for (unsigned i = 0; i < outstanding.size(); ++i) {
        if (outstanding[i] == 255 || bag.action_items[i]) continue;
        if (outstanding[i] >= item_count) throw std::invalid_argument("Invalid reserved item");
        bag.action_items[i] = BattleItem{outstanding[i], 128, 0, {}};
    }
    publish_battle_items(bag);
    // C2/5F54 sends grouped quantities to the same battle menu as Steal.
    // A blocked pickup stays ahead of later drops, even on the way out.
    for (const auto& drop : drops) {
        if (drop.item >= item_count || drop.item == 255) throw std::invalid_argument("Invalid battle drop");
        bag.obtained.push_back({BattleItem{drop.item, 128, 0, {}}, drop.quantity});
    }
    if (!drops.empty()) publish_battle_items(bag);
    // Keep the live wallet after GP Rain or enemy theft. Only identity and
    // quantity survive the return, with empty slots cleared in place.
    auto result = field;
    result.gil = bag.gil;
    for (std::size_t i = 0; i < bag.items.size(); ++i) {
        const auto& stack = bag.items[i];
        result.slots[i] = stack.item ? InventorySlot{stack.item->identity, stack.quantity} : InventorySlot{};
    }
    return result;
}
} // namespace

void retain_battle_party(const BattleState& battle, const BattleParty& party,
                        Roster& roster, Inventory& inventory) {
    auto next_roster = returning_roster(battle, party, roster);
    inventory = returning_inventory(battle, inventory, {});
    roster = std::move(next_roster);
}
BattleRewards award_colosseum_victory(const BattleState& battle, const BattleParty& party,
                                       Roster& roster, Inventory& inventory, ItemId prize) {
    if (!battle.colosseum) throw std::invalid_argument("Coliseum reward requires Coliseum battle");
    auto next_roster = returning_roster(battle, party, roster);
    BattleRewards rewards;
    if (prize != 255) rewards.items.push_back({prize, 1});
    auto next_inventory = returning_inventory(battle, inventory, rewards.items);
    // C2/5D57 returns before ordinary EXP, gil, drops and ability learning.
    roster = std::move(next_roster);
    inventory = std::move(next_inventory);
    return rewards;
}
BattleRewards award_battle_victory(BattleState& battle, const BattleParty& party,
                                    const BattlePreparation& preparation,
                                    const MonsterStatsData& monsters, const PartyData& growth,
                                    const std::array<std::uint8_t, 256>& random,
                                    Roster& roster, Inventory& inventory, bool on_veldt,
                                    const BattleRewardData& learning, BattleFormationSelection selection,
                                    bool morph_available, std::uint8_t cursed_shield_battles,
                                    AdvanceProgress* advance) {
    if (battle.participation.enemy_count || !battle.participation.ally_count ||
        battle.colosseum || battle.end_event)
        throw std::invalid_argument("Rewards require an ordinary living-party victory");
    auto next_roster = returning_roster(battle, party, roster);
    auto next_random = battle.random;
    std::optional<AdvanceProgress> next_advance;
    if (advance && advance->requires_adventures) next_advance = *advance;
    if (next_advance && battle.shadow_departure) {
        const auto slot = party.slots.at(*battle.shadow_departure).roster_index;
        if (slot) next_advance->equipped_espers.at(*slot).reset();
    }
    BattleRewards rewards;
    // C2/3127 retains the initial battle ID across reinforcements. C2/5D91
    // uses that ID for AP even when victory occurs in another formation.
    const auto identity = selection.battle_identity;
    rewards.magic_points = identity < learning.magic_points.size() ? learning.magic_points[identity] : 0;
    bool learning_active = false;
    const auto defeated = [&](unsigned slot) {
        return preparation.monsters.slots[slot] && has_defeat_status(battle, slot);
    };
    for (unsigned i = 0; i < 6; ++i)
        if (defeated(i)) {
            // C2/5DB0: Veldt battles still award gil and items, but no EXP.
            if (!on_veldt)
                rewards.experience += preparation.monsters.slots[i]->experience;
            // C2/5DCF reads live MonsterGil, including enemy GP Rain spending.
            rewards.gil += battle.monster_information[i].remaining_gil;
        }
    rewards.experience /= battle.participation.ally_count;
    bool doubled_gil = false;
    // C2/5E13 visits party slots in reverse order. The shared shield counter
    // makes that ordering observable if more than one shield is equipped.
    for (unsigned reverse = 4; reverse; --reverse) {
        const auto i = reverse - 1;
        const auto character = party.slots[i].roster_index;
        if (!character) continue;
        auto& persistent = next_roster.characters.at(*character);
        const auto& stats = battle.stats[i];
        if (!battle.participation.living_allies[i]) continue;
        const auto actor = persistent.properties.value_or(255);
        const auto* esper = active_esper(next_roster, next_advance ? &*next_advance : nullptr,
                                         *character, learning.espers, learning.advance_espers);
        auto* added = next_advance && actor < next_advance->magic.size()
            ? &next_advance->magic[actor] : nullptr;
        if (actor == 0 && morph_available) {
            next_roster.morph_gauge = static_cast<std::uint8_t>(
                std::min(255U, unsigned{next_roster.morph_gauge} + 2U * rewards.magic_points));
            learning_active = true;
        }
        if (actor < 12) {
            auto& progress = next_roster.abilities.magic[actor];
            const auto learn = [&](std::uint8_t rate, std::uint8_t spell) {
                if (!rate || spell == 255) return;
                if (spell >= progress.size()) throw std::invalid_argument("Invalid taught spell");
                learning_active |= learn_magic_points(progress[spell], rate, rewards.magic_points);
            };
            for (auto& item : persistent.equipment) {
                // LearnItemMagic C2/5FEF: every eligible equipped copy advances
                // the retained byte even with zero AP or on the Veldt. Learning
                // on the wraparound victory uses the replacement item's data.
                if (item == 102) {
                    cursed_shield_battles = wrap8(unsigned{cursed_shield_battles} + 1U);
                    if (!cursed_shield_battles) {
                        item = 103;
                        rewards.dispelled_cursed_shield = true;
                    }
                }
                if (item != 255) {
                    const auto& teaching = learning.item_magic.at(item);
                    learn(teaching[0], teaching[1]);
                }
            }
            if (esper)
                learning_active |= learn_esper_magic(*esper, rewards.magic_points, progress, added);
        }
        if ((stats.relic_effects[3] & 16U) && !doubled_gil) {
            rewards.gil *= 2;
            doubled_gil = true;
        }
        const auto gained = rewards.experience * ((stats.relic_effects[3] & 8U) ? 2U : 1U);
        // AddExp's three-byte cap is assembled from its low word and high byte.
        persistent.experience = std::min(persistent.experience + gained,
            unsigned{FF6_ROM_VALUE_BATTLE_REWARD_EXPERIENCE_CAP_0 + FF6_ROM_VALUE_BATTLE_REWARD_EXPERIENCE_CAP_1});
        const auto before = persistent.level;
        while (persistent.level < FF6_ROM_VALUE_BATTLE_REWARD_LEVEL_CAP_0) {
            if (persistent.experience < experience_at_level(growth, persistent.level + 1U))
                break;
            if (!persistent.level) throw std::invalid_argument("Invalid victory character level");
            const auto index = persistent.level - 1U;
            ++persistent.level;
            unsigned hp = growth.hp_growth[index], mp = growth.mp_growth[index];
            if (esper) apply_esper_bonus(persistent, esper->bonus, hp, mp);
            persistent.hp.base = static_cast<std::uint16_t>(std::min(unsigned{persistent.hp.base} + hp,
                unsigned{FF6_ROM_VALUE_BATTLE_CHARACTER_VITAL_CAPS_0}));
            persistent.mp.base = static_cast<std::uint16_t>(std::min(unsigned{persistent.mp.base} + mp,
                unsigned{FF6_ROM_VALUE_BATTLE_CHARACTER_VITAL_CAPS_1}));
            learn_battle_level(next_roster.abilities, growth, persistent,
                               static_cast<std::uint8_t>(i), rewards);
        }
        if (persistent.level != before) rewards.levelled_characters.push_back(static_cast<std::uint8_t>(i));
        if (added) for (auto spell = added->size(); spell; --spell) {
            auto& value = (*added)[spell - 1];
            if (value != 128) continue;
            value = 255;
            rewards.learned_spells.push_back({static_cast<std::uint8_t>(i),
                static_cast<std::uint8_t>(AdvanceMagic::first_spell + spell - 1)});
        }
        if (actor < 12) for (unsigned spell = 54; spell; --spell) {
            auto& value = next_roster.abilities.magic[actor][spell - 1];
            if (value == 128) {
                value = 255;
                rewards.learned_spells.push_back({static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(spell - 1)});
            }
        }
    }
    // C2/5EC5 commits observed Lores in descending order, independently of
    // Strago's survival at victory, EXP eligibility, AP or Veldt encounters.
    for (unsigned reverse = 24; reverse; --reverse) {
        const auto lore = reverse - 1U;
        const auto bit = static_cast<std::uint8_t>(1U << (lore % 8U));
        auto& known = next_roster.abilities.lores[lore / 8U];
        if (battle.observed_lores[lore] && !(known & bit)) {
            known |= bit;
            rewards.learned_lores.push_back(static_cast<std::uint8_t>(139U + lore));
        }
    }
    // LearnMagic C2/5EE2 checks Mog's actor mapping, not survival or EXP
    // eligibility. Use the terrain at victory, after any successful Dance.
    if (battle.terrain_background && std::ranges::any_of(party.slots,
            [](const auto& member) { return member.actor == 10 && member.present; })) {
        const auto dance = learning.terrain_dances.at(*battle.terrain_background);
        if (dance < 8) {
            const auto bit = static_cast<std::uint8_t>(1U << dance);
            rewards.learned_dance = !(next_roster.abilities.dances & bit);
            next_roster.abilities.dances |= bit;
        }
    }
    rewards.announce_magic_points = morph_available && learning_active && rewards.magic_points;
    // US Advance 080967C8–0809691C. A matched formation awards a single
    // guaranteed item, then jumps past the ordinary monster drop rolls.
    const auto prize = std::ranges::find(learning.formation_rewards, selection.formation,
                                         &AdvanceDenReward::formation);
    if (preparation.source == BattleFormationSource::advance && prize != learning.formation_rewards.end()) {
        rewards.items.push_back({prize->item, 1});
    } else {
        for (unsigned reverse = 6; reverse; --reverse) {
            const auto i = reverse - 1;
            if (!defeated(i)) continue;
            const auto identity = preparation.monsters.slots[i]->identity;
            const auto& items = monsters.at(identity, preparation.source).drop_items;
            const auto item = items[next_random.next(random) < FF6_ROM_VALUE_BATTLE_REWARD_DROP_THRESHOLD_0 ? 0 : 1];
            if (item == 255) continue;
            auto found = std::ranges::find_if(rewards.items, [&](auto value) { return value.item == item; });
            if (found == rewards.items.end()) rewards.items.push_back({item, 1});
            else ++found->quantity;
        }
    }
    auto next_inventory = returning_inventory(battle, inventory, rewards.items);
    next_inventory.gil = std::min(next_inventory.gil + rewards.gil,
        unsigned{FF6_ROM_VALUE_BATTLE_REWARD_GIL_CAP_0 + FF6_ROM_VALUE_BATTLE_REWARD_GIL_CAP_1});
    roster = std::move(next_roster);
    inventory = std::move(next_inventory);
    battle.random = next_random;
    if (next_advance) *advance = *next_advance;
    rewards.cursed_shield_battles = cursed_shield_battles;
    return rewards;
}
} // namespace ff6
