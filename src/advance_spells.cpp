#include "ff6/advance_spells.hpp"
#include "ff6/advance_catalog.hpp"
#include "ff6/advance_learning.hpp"
#include <algorithm>

namespace ff6 {
AdvanceSpellMenu::AdvanceSpellMenu(const ContentPack& pack)
    : effects(decode_advance_magic(pack.get(advance_magic_resource))) {
    const auto catalog = decode_advance_catalog(pack.get(advance_labels_resource),
                                                AdvanceFeature::adventures, true);
    for (std::size_t i = 0; i < categories.size(); ++i)
        categories[i] = catalog.at(i).category.value();
}
BattleSpellList AdvanceSpellMenu::party_list(
    const BattleCommandData& data, const LearnedAbilities& learned,
    const std::array<std::optional<std::uint8_t>, 4>& actors, const AdvanceProgress& progress,
    std::uint8_t order, GameTime time) const {
    auto list = prepare_battle_spell_list(data, actors, learned, order, time);
    if (!progress.requires_adventures) return list;
    const auto layout = advance_magic_order(data.magic_order.at(order), categories);
    std::array<std::optional<BattleSpell>, 57> sorted{};
    bool changed = false;
    for (std::size_t i = 0; i < effects.spells.size(); ++i) {
        const auto known = [&](const auto actor) {
            return actor && *actor < progress.magic.size() && progress.magic[*actor][i] == 255;
        };
        if (!std::ranges::any_of(actors, known)) continue;
        const auto& effect = effects.spells[i];
        const auto id = static_cast<std::uint8_t>(AdvanceMagic::first_spell + i);
        sorted[layout[id]] = BattleSpell{id, effect.targeting, effect.original_mp_cost, true,
                                          BattleAttackBank::advance_magic};
        changed = true;
    }
    if (!changed) return list;
    for (const auto& spell : list.magic)
        if (spell) sorted[layout.at(spell->identity)] = spell;
    list.magic.fill({});
    std::size_t out = 0;
    for (std::size_t i = 0; i < sorted.size(); i += 3) {
        if (!sorted[i] && !sorted[i+1] && !sorted[i+2]) continue;
        for (unsigned j = 0; j < 3; ++j) list.magic.at(out++) = sorted[i+j];
    }
    return list;
}

BattleSpellList AdvanceSpellMenu::actor_list(
    const BattleCommandData& data, const BattleSpellList& party, const Roster& roster,
    const AdvanceProgress& progress, std::uint8_t actor, std::uint8_t slot,
    std::uint8_t relic_effects) const {
    auto base = party;
    for (auto& spell : base.magic)
        if (spell && spell->bank == BattleAttackBank::advance_magic) spell.reset();
    auto result = validate_battle_spell_list(data, base, roster.abilities, actor,
                                              roster.characters.at(slot).esper, relic_effects);
    if (!progress.requires_adventures || actor > progress.magic.size()) return result;
    for (std::size_t pos = 0; pos < party.magic.size(); ++pos) {
        const auto& spell = party.magic[pos];
        if (!spell || spell->bank != BattleAttackBank::advance_magic) continue;
        const auto i = spell->identity - AdvanceMagic::first_spell;
        if (i >= effects.spells.size()) throw std::invalid_argument("Invalid added spell");
        if (actor < progress.magic.size() && progress.magic[actor][i] != 255) continue;
        result.magic[pos] = spell;
        result.magic[pos]->mp_cost = battle_mp_cost(spell->mp_cost, relic_effects);
        ++result.known_magic;
    }
    const auto owner = equipped_esper(roster, &progress, slot);
    if (owner && *owner >= AdvanceMagic::first_esper) {
        const auto& effect = effects.summons.at(*owner - AdvanceMagic::first_esper);
        result.esper = BattleSpell{*owner, effect.targeting,
            battle_mp_cost(effect.original_mp_cost, relic_effects), true, BattleAttackBank::advance_summon};
    }
    return result;
}
} // namespace ff6
