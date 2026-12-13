#include "ff6/battle_formation.hpp"
#include "ff6/advance.hpp"
#include "ff6/advance_formations.hpp"
#include "ff6/formation_record.hpp"
#include <algorithm>

namespace ff6 {
BattleFormationData decode_battle_formation_data(ByteView random, ByteView conditional,
                                                 ByteView properties, ByteView monsters) {
    if (random.size() != 256 || conditional.size() != 64 || properties.size() != 576 * 4 ||
        monsters.size() != 576 * 15)
        throw std::invalid_argument("Invalid battle formation table extent");
    BattleFormationData result;
    std::ranges::copy(random, result.random.begin());
    for (std::size_t i = 0; i < result.conditional.size(); ++i)
        result.conditional[i] = {read16(conditional, i * 4), read16(conditional, i * 4 + 2)};
    for (std::size_t i = 0; i < result.formations.size(); ++i) {
        result.formations[i] = decode_formation_record(properties.subspan(i * 4, 4),
                                                        monsters.subspan(i * 15, 15), 384);
    }
    return result;
}
BattleFormationData load_battle_formation_data(const ContentPack& pack) {
    return decode_battle_formation_data(
        pack.get("encounter_rng_tbl_bin"), pack.get("data_cf3780_cond_battle"),
        pack.get("formation_battle_prop_bin"), pack.get("formation_battle_monsters_bin"));
}
BattleRandom BattleRandom::from_game_clock(std::uint8_t frames) {
    return {wrap8(unsigned{frames} * 4U)};
}
std::uint8_t BattleRandom::next(const std::array<std::uint8_t, 256>& table) {
    index = wrap8(unsigned{index} + 1U);
    return table[index];
}
void BattleFormationSelection::validate_source() const {
    constexpr auto first = AdvanceFormations::first;
    constexpr auto end = first + std::tuple_size_v<decltype(AdvanceFormations::formations)>;
    static_assert(first == std::tuple_size_v<decltype(BattleFormationData::formations)>);
    auto valid = [&](std::uint16_t id) {
        return source == BattleFormationSource::native ? id < first
            : source == BattleFormationSource::advance && id >= first && id < end;
    };
    if (!valid(formation) || !valid(battle_identity))
        throw std::invalid_argument("Formation identity outside selected source");
}
BattleFormationEntry load_advance_formation(const ContentPack& pack, std::uint16_t id,
                                           BattleRandom random) {
    const BattleFormationSelection selection{id, id, BattleFormationSource::advance};
    selection.validate_source();
    if (!has_advance_feature(pack, AdvanceFeature::adventures))
        throw std::invalid_argument("Advance battle requires Adventures");
    const auto tables = decode_advance_formations(pack.get(advance_formations_resource));
    return {selection, random, tables.at(id)};
}
BattleFormationSelection select_battle_formation(const BattleFormationData& data,
                                                 std::uint16_t request, std::bitset<16> conditions,
                                                 std::optional<std::uint16_t> retained_identity,
                                                 BattleRandom& random) {
    if (retained_identity && *retained_identity >= data.formations.size())
        throw std::invalid_argument("Invalid retained battle identity");
    for (unsigned remaining = 8; remaining != 0; --remaining) {
        const auto index = remaining - 1;
        const auto& rule = data.conditional[index];
        // Matches cascade in descending order. Low condition bits and the
        // last eight records are ignored by the original sizeof declaration.
        if (conditions[index + 8] && rule.from == request)
            request = rule.to;
    }
    auto next = random;
    const bool variant = (request & 0x8000U) != 0;
    request &= 0x7fffU;
    if (variant)
        request = wrap16(unsigned{request} + (next.next(data.random) & 3U));
    if (request >= data.formations.size())
        throw std::invalid_argument("Selected battle formation outside table");
    random = next;
    return {request, retained_identity.value_or(request)};
}
void remember_veldt_formation(std::bitset<512>& history, const BattleFormationEntry& entry) {
    // C2/49DE–4A06: a disabled formation, identity >=512, or an entirely
    // high-index/empty monster roster cannot become a Veldt encounter.
    if (!entry.formation.veldt || entry.selection.battle_identity >= history.size())
        return;
    if (std::ranges::any_of(entry.formation.monsters, [](const auto& slot) {
            return slot.monster && *slot.monster < 256;
        }))
        history.set(entry.selection.battle_identity);
}
} // namespace ff6
