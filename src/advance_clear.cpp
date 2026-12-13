#include "ff6/advance_clear.hpp"
#include "ff6/advance.hpp"
#include "ff6/saved_game.hpp"
#include <algorithm>

namespace ff6 {
SavedGame make_advance_clear_save(const ContentPack& pack, SavedGame game) {
    if (!game.advance || !advance_features(pack))
        throw std::invalid_argument("Clear data requires an Advance game and save bank");
    const auto data = decode_advance_clear(pack.get(advance_clear_resource));
    const auto party = load_party_data(pack);
    const auto equipment = load_equipment_data(pack);
    FieldState state{};
    state.roster = game.roster;
    state.inventory = game.inventory;
    state.flags = game.flags;
    for (unsigned id = 0; id < state.roster.membership.size(); ++id)
        state.field.objects[id].membership = state.roster.membership[id];
    auto apply = [&](const EventOperation& operation) {
        if (!apply_field_operation(state, operation, party, equipment))
            throw std::logic_error("Unowned clear-save party operation");
    };

    // Advance +33E5B uses the existing field assignment rules. If party one
    // is full, free the first matching BE case before placing the new leader.
    // Assignment order affects the physical battle slot even for a solo party.
    apply(EventActivateParty{data.party});
    // +2EAC7 counts DE's party bits, including disabled field actors.
    // +2EBEA considers only the fourteen identities in the BE table.
    auto active = [&](std::uint8_t id) {
        return state.roster.membership[id].party == data.party;
    };
    if (std::ranges::count_if(data.release_priority, active) >= 4) {
        for (auto id : data.release_priority) {
            if (active(id)) {
                apply(EventCharacterParty{id, 0});
                break;
            }
        }
    }
    state.roster.membership[data.leader].enabled = true;
    apply(EventCharacterParty{data.leader, data.party});
    for (auto id : data.release_priority)
        if (id != data.leader)
            apply(EventCharacterParty{id, 0});
    apply(EventCharacterMask{CharacterMaskSource::all_parties});
    // The party cleanup removes field objects, leaving their initialized
    // character records, recruitment flags, equipment and learned skills intact.
    for (auto id : data.release_priority) {
        auto& member = state.roster.membership[id];
        member.visible = member.enabled = id == data.leader;
        state.field.objects[id].membership = member;
    }
    apply(EventCharacterVital{data.leader, data.hp, false});
    apply(EventCharacterVital{data.leader, data.mp, true});
    apply(EventCharacterStatus{data.leader, EventStatusChange::remove,
                               wrap16(data.retain_status ^ 0xffffU)});

    // +33EA0 includes the normal Tower exit reset and its conditional
    // object changes. The Advance-only clear flag lives in the extension.
    FieldFlagAccess flags(state);
    for (const auto& reset : data.resets)
        flags.set(reset.id, reset.value);
    if (!flags.test(data.skip_if))
        for (const auto& reset : data.conditional)
            flags.set(reset.id, reset.value);
    game.advance->game_cleared = true;
    game.roster = state.roster;
    game.flags = state.flags;

    // Project the accepted post-credits map load, never the transient ending
    // actors, camera or world flight context, into the ordinary save codec.
    const auto& d = data.destination;
    const auto& p = data.parent;
    game.destination = {d.map, d.x, d.y, d.facing};
    game.parent = {p.map, p.x, p.y, p.facing};
    game.leader = data.leader;
    game.world.reset();
    game.parked_airship = FieldTilePosition{p.x, p.y};
    game.airship_resume.reset();
    game.scroll = {d.x, d.y};
    game.terrain_level = 1;
    game.party_levels.fill(game.terrain_level);
    game.map_song = decode_field_map_definition(
        slice(pack.get("field_structure_map_prop_bin"), std::size_t{d.map} * 33, 33)).song;
    auto& leader = game.characters[data.leader];
    leader.location = {d.map, d.x, d.y};
    leader.ride = FieldRide::none;
    leader.rider_visible = false;
    leader.facing = d.facing;
    game.travel = {};
    game.travel.placement = {{d.x, d.y}, static_cast<FieldFacing>(d.facing), false};
    for (unsigned id = 0; id < game.characters.size(); ++id)
        game.travel.characters[id] = game.characters[id].location;
    validate_saved_game(game);
    return game;
}
} // namespace ff6
