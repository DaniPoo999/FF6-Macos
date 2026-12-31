#include "ff6/advance_encounters.hpp"
#include "ff6/advance_den.hpp"

namespace ff6 {
namespace {
bool at_tile(const WorldState& world, AdvanceEvents::Tile position) {
    return world.map == position.map && world.x == unsigned{position.x} * 16U &&
           world.y == unsigned{position.y} * 16U && !world.vehicle && !world.chocobo &&
           !world.airship_transition;
}
bool available(const AdvanceProgress& progress, AdvanceEvents::Award award) {
    // The acquired bit and the Esper are set together by both Advance scripts.
    // Keep that fact in one owner, never in the unrelated vanilla story bits.
    return progress.requires_adventures && !progress.espers_owned.test(award.esper);
}
} // namespace

std::optional<AdvanceSceneEntry> advance_ferry_encounter(
    const AdvanceEvents& events, const AdvanceProgress& progress, const FieldFlags& flags,
    const WorldState& world, const WorldScriptState& script) {
    // US Advance 0804ABF8. The rumor NPC is not a prerequisite. Direction
    // comes from the first crossing hit, not the ship's current facing.
    const auto& ferry = events.ferry;
    // A westbound or northbound ship can display the intercept pixel
    // before its fractional movement reaches the actual tile boundary.
    if (!script.presentation.ship || script.walk_fraction || (!script.walk_x && !script.walk_y) ||
        !available(progress, ferry.award) || !flags.story.test(ferry.falcon_flag))
        return {};
    for (unsigned i = 0; i < ferry.routes.size(); ++i)
        if (at_tile(world, ferry.routes[i].intercept))
            return AdvanceSceneEntry{ferry.deck, i != 0};
    return {};
}

std::optional<AdvanceSceneEntry> advance_airship_landing(
    const AdvanceDen& den, const AdvanceProgress& progress, const FieldState& field,
    const WorldState& world) {
    if (!progress.requires_adventures || world.map != 1 || !world.vehicle || world.airship_transition)
        return {};
    // US Advance 08044996: older saves can already own the eighth-dragon
    // reward without the new landing flag.
    if ((field.flags.story[0x1e4] || (field.roster.espers_owned & (1U << 15))) &&
        den.contains(world.x, world.y))
        return AdvanceSceneEntry{den.deck, {}};
    // 08044AD8 and 08049E9C check extended bit 08. The Shrine doorway
    // checks the separate game-clear flag after landing.
    if (progress.den_cleared && den.contains_shrine(world.x, world.y))
        return AdvanceSceneEntry{den.shrine_start, {}};
    return {};
}

std::optional<AdvanceEncounter> advance_desert_encounter(
    const AdvanceEvents& events, const AdvanceProgress& progress, const FieldFlags& flags,
    const WorldAssets& assets, const WorldState& world, bool blocked_by_event) {
    // 08035614..080357CA checks the normal step and terrain gates first,
    // then bypasses both encounter-rate and formation RNG at the exact tile.
    const auto& desert = events.desert;
    if (blocked_by_event || world.remaining || (!world.dx && !world.dy) || world.map >= 2 ||
        flags.story[0x1cd] || !available(progress, desert.award) ||
        !at_tile(world, desert.encounter) ||
        progress.bestiary_defeats.at(desert.counted_enemy) < desert.required_kills)
        return {};
    const auto properties = world_tile_properties(assets, world);
    if (!(properties & 64U)) return {};
    AdvanceEncounter result;
    result.reward = desert.reward;
    result.battle.source = BattleFormationSource::advance;
    result.battle.formation = desert.formation;
    const auto terrain = (properties >> 8U) & 7U;
    result.battle.background = assets.encounter_rules[world.map * 8U + terrain];
    result.battle.continue_music = flags.story[0x2bc];
    result.battle.field_return.fade_in = true;
    result.award = desert.award;
    result.required_defeat = desert.defeated_boss;
    return result;
}

std::optional<AdvanceSceneEntry> AdvanceEncounter::return_from_battle(
    const AdvanceProgress& progress, std::uint16_t formation, bool won) const {
    // 0804AE76 checks the returning formation and the boss's own counter.
    if (!won || formation != battle.formation || !available(progress, award) ||
        !progress.bestiary_defeats.at(required_defeat))
        return {};
    return AdvanceSceneEntry{reward, std::nullopt};
}
} // namespace ff6
