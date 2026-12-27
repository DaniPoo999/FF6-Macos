#include "ff6/advance_den.hpp"
#include "ff6/field_map_entry.hpp"
#include "ff6/advance.hpp"
#include "ff6/advance_deck.hpp"
#include "ff6/advance_scenes.hpp"
#include <algorithm>

namespace ff6 {
namespace {
void require(bool value, const char* why) {
    if (!value)
        throw std::invalid_argument(why);
}

// The handheld's 160-line viewport omits the dock just above the ferry.
// The native field exposes eight pixels of it. Continue the sea one metatile
// upward, using the startup's own solid water/clear fills on all three layers.
// Do this on each deck load, including the return from battle.
void extend_ferry_sea(FieldMap& map, ByteView script) {
    constexpr std::array<std::size_t, 3> fills{0x3288a, 0x32908, 0x32990};
    const auto band = slice(script, fills.front(), 5);
    require(band[2] > 0 && band[2] < 64, "Invalid Advance ferry waterline");
    auto& stage = map.adaptive_stage.emplace();
    for (std::uint8_t layer = 0; layer < fills.size(); ++layer) {
        const auto header = slice(script, fills[layer], 5);
        const auto row = slice(script, fills[layer] + 5, header[3]);
        require(header[0] == 0x73 && header[2] >> 6U == layer && !row.empty() &&
                std::ranges::all_of(row, [&](auto tile) { return tile == row.front(); }),
                "Invalid Advance ferry sea edit");
        stage.backdrop[layer] = row.front();
        apply_field_map_patch(map, layer, band[1], wrap8(band[2] - 1U),
                              {band[3], 1, Bytes(band[3], row.front())});
    }
    // The edits cover the handheld view on the shared port map. Keep
    // the whole SNES hull, including its tapered ends and the shadow
    // below it. Beyond that outline all three planes continue as sea.
    // This framing never edits collision, the script or the real port.
    const int left = band[1], right = left + band[3];
    stage.rows.resize(band[2] - 1U);
    const auto retain = [&](unsigned count, int bow, int stern) {
        // BG3 at the bow belongs to the quay's shadow, even where BG1
        // and BG2 contain the ship. Keep the rigging and wake aft.
        const AdaptiveFieldStage::Span hull{left - bow, right + stern};
        stage.rows.insert(stage.rows.end(), count, {hull, hull, {left, right + stern}});
    };
    retain(5, 0, 0); // Waterline and mast
    retain(5, 2, 7); // Bow through stern
    retain(2, 1, 6);
    retain(1, 0, 5); // Shadow. Below this, even tall views see only sea.
}
} // namespace
FieldMapEntryAssets load_field_map_entry_assets(const ContentPack& pack, std::uint16_t identity,
                                                const FieldMap& previous_display, bool extension) {
    FieldMapEntryAssets result;
    result.identity = identity;
    result.extension = extension;
    std::optional<AdvanceDeck> deck;
    if (has_advance_feature(pack, AdvanceFeature::adventures))
        deck = decode_advance_deck(pack.get(advance_deck_resource));
    const auto* extra = deck ? deck->find(identity) : nullptr;
    const bool landing = deck && extension && identity == 227;
    require(!extension || landing || (extra && extra->trigger), "No matching Advance field scene");
    const auto scenery = landing ? std::uint16_t{11} : extension ? extra->scenery : identity;
    result.scene = load_field_loop_assets(pack, scenery, &previous_display);
    if (landing) {
        // The extra landing uses the Falcon's deck without its crew and exits.
        const auto den = decode_advance_den(pack.get(advance_den_resource));
        require(den.deck.map == identity, "Advance landing scene mismatch");
        result.scene.triggers = {{{den.deck.x, den.deck.y}, den.entry}};
        result.scene.entrances = {};
        result.scene.player.treasures.clear();
        result.startup = 0x31361; // empty supplemental startup
        return result;
    }
    if (deck && (advance_den_room(identity) || advance_shrine_room(identity))) {
        const auto den = decode_advance_den(pack.get(advance_den_resource));
        const auto& room = den.room(identity);
        result.startup = advance_scene_startup(room.startup);
        for (const auto& actor : room.npcs) result.npcs.push_back(decode_field_npc(actor));
        return result;
    }
    result.startup = identity == 11 && deck ? advance_startup_chain(identity)
                                            : field_map_startup_event(pack, identity);
    if (!extension)
        result.npcs = load_field_npcs(pack, identity);
    if (const auto& auction = result.scene.advance_auction) {
        for (const auto& actor : auction->actors) {
            if (actor.map != identity) continue;
            const auto npc = decode_field_npc(actor.npc);
            require(actor.slot == 16 + result.npcs.size() && advance_scene_address(npc.interaction_data),
                    "Advance auction NPC mismatch");
            result.npcs.push_back(npc);
            result.startup = advance_startup_chain(identity);
        }
        if (identity == auction->arena) {
            // Advance enters a blank field for the confrontation. The SNES
            // placeholder has the same layout but starts a different song.
            const auto definition = decode_field_map_definition(auction->properties);
            result.scene.map.definition.song = definition.song;
            require(result.scene.map.definition == definition && result.scene.triggers.empty() &&
                    result.npcs.empty(), "Unexpected Advance arena scenery");
            result.scene.triggers.push_back({{auction->x, auction->y}, auction->trigger});
            result.startup = auction->startup;
        }
    }
    if (!extra || extension != extra->trigger.has_value())
        return result;

    require(std::ranges::equal(extra->properties, slice(pack.get("field_structure_map_prop_bin"),
                std::size_t{scenery} * 33, 33)), "Advance scenery does not match the base map");
    // US Advance 080261BC appends NPCs after the ordinary map list. Preserve
    // that order because event selectors address the resulting object slot.
    require(extra->slot == 16 + result.npcs.size(), "Advance scene actor slot mismatch");
    const auto npc = decode_field_npc(extra->npc);
    const auto& script = result.scene.actions.script;
    require(npc.interaction_data < script.size() && extra->startup < script.size(),
            "Advance actor or startup event outside script");
    result.npcs.push_back(npc);
    if (extension) {
        const auto trigger = *extra->trigger;
        require(trigger.event < script.size(), "Advance scene tile event outside script");
        result.scene.triggers = {{{trigger.x, trigger.y}, trigger.event}};
        result.scene.player.treasures.clear();
        result.scene.entrances = {};
        if (extra->startup)
            result.startup = extra->startup;
        if (extra->startup == 0x32869)
            extend_ferry_sea(result.scene.map, script);
    } else {
        // US Advance 0801522C retains the existing startup before the extra one.
        result.startup = advance_startup_chain(identity);
        require(result.startup < script.size(), "Advance startup chain outside script");
    }
    return result;
}
PreparedFieldMapEntry prepare_field_map_entry(FieldMapEntryAssets assets, FieldLoopSeed retained,
                                                bool reloading_same_map) {
    require(retained.transition.ready_to_load(), "Destination is not ready to load");
    const auto plan = *retained.transition.pending;
    reloading_same_map = reloading_same_map || plan.reload_same_map;
    require(!plan.dispatch_world && std::holds_alternative<FieldMapArrival>(plan.arrival),
            "World destinations require the world-map owner");
    require(assets.identity == plan.map && assets.extension == plan.advance_scene &&
            plan.map >= 3 && (plan.map < (assets.extension ? 512 : 415) ||
            (advance_den_room(plan.map) && retained.advance && retained.advance->requires_adventures)),
            "Destination resources do not match the pending map");
    require(!plan.keep_dimensions || reloading_same_map, "Retained-dimension new map entry is not implemented");
    require(!reloading_same_map || retained.state.field.current_map == plan.map,
            "Reload destination must be the retained field map");
    require(!retained.events.pending_request() && !retained.startup,
            "Cannot load through an unfinished event/startup operation");
    require(retained.window_skin < assets.scene.dialogue.colors.size(), "Invalid window theme");
    auto& state = retained.state;
    auto& field = state.field;
    auto& map = assets.scene.map;
    const auto arrival = std::get<FieldMapArrival>(plan.arrival);
    require(static_cast<unsigned>(arrival.facing) < 4, "Invalid destination facing");

    retained.travel.placement = arrival;
    retained.travel.characters = plan.characters;
    if (plan.saved_level)
        retained.travel.saved_level = *plan.saved_level;
    if (plan.return_facing)
        retained.travel.return_facing = *plan.return_facing;
    retained.travel.run_startup = plan.run_startup;
    retained.travel.fade_in = plan.fade_in;
    retained.travel.keep_dimensions = plan.keep_dimensions;
    field.parent_map = plan.parent;
    field.current_map = plan.map;
    field.event_visits = 0;
    retained.player.effects.entrances_disabled = true;
    // LoadMap skips the door-history clear when returning from battle/menu
    // on this map. DrawOpenDoor then restores those openings before startup.
    if (!reloading_same_map) {
        reset_field_doors(retained.player.doors);
        // LoadMap clears the active window, but retains its previous radius.
        retained.flashlight.active = false;
        // Masks belong to the current map's decoded atlas. A scripted arrival
        // can retain non-player movement, so UpdateOverlay will not replace
        // them yet. Do not reinterpret the previous map's image identities.
        clear_field_overlay(retained.player.overlay);
    }
    restore_field_character_positions(field, plan.characters);
    sort_field_objects(state);
    place_field_player(field, arrival.position.x, arrival.position.y);
    retained.actions.scroll_limits = field_scroll_limits(map.definition);
    retained.actions.scroll = initialize_field_scroll(map.definition, map.parallax,
                                                      arrival.position.x, arrival.position.y);
    // GetTopChar is gated by the exact idle continuation, not by whether the
    // event happens to have no pending native request.
    if (retained.events.continuation() == EventContinuation::script &&
        retained.events.position() == assets.scene.player.idle_event)
        (void)select_field_party_leader(state);
    retained.transition.pending.reset();
    retained.transition.fade.brightness = 0;
    retained.player.effects.encounters_enabled = false;
    // A map load (including party reloads) starts a new movement sequence.
    retained.actions.player_stride = {};
    retained.actions.stride_actor = 0;
    retained.actions.collision.stage = FieldCollision::Stage::none;
    retained.dialogue = FieldDialogue{};
    retained.ending_bars = state.flags.story[0x2c0];
    field.sort_pending = true;

    restore_field_treasures(map, state.flags, assets.scene.player.treasures,
                            assets.scene.player.treasure);
    restore_field_doors(map, retained.player.doors, assets.scene.player.doors);
    retained.palette = {map.colors, map.colors};
    const auto colors = retained.window_colors ? (*retained.window_colors)[retained.window_skin]
                                               : assets.scene.dialogue.colors[retained.window_skin];
    set_field_window_colors(retained.palette.base, retained.palette.pending, colors);
    std::copy_n(assets.scene.objects.sprites.palettes.begin(), 8, retained.object_colors.begin());
    retained.object_base_colors = retained.object_colors;
    refresh_field_equipment(state, assets.scene.party, assets.scene.equipment);
    state.flags.story.set(0x1b6);
    // LoadMap skips the two temporary-event flag bytes on a retained-map
    // reload, together with NPC/player initialization (field/init.asm).
    // Timed puzzles restore their edited tiles from these flags after battle
    // or menu return; clearing them can strand the party on an inactive bridge.
    if (!reloading_same_map)
        for (unsigned bit = 0x1f0; bit < 0x200; ++bit)
            state.flags.story.reset(bit);
    initialize_field_map_actors(state, map, assets.npcs, assets.scene.actions.poses, reloading_same_map,
                                arrival.preserve_facing ? std::nullopt
                                                        : std::optional{arrival.facing});
    // LoadMap clears this flag only after fresh NPC/player initialization.
    // Retained-map startup scripts inspect it to preserve in-flight actions
    // across menu, battle and party-switch returns instead of restarting routes.
    if (!reloading_same_map)
        state.flags.story.reset(0x1b6);
    prepare_field_special_graphics(field, assets.scene.objects, assets.npcs.size());
    // InitPortrait follows InitSpecialNPCs: its image deliberately overwrites
    // the shared atlas and pending palette 7, but not the base sprite palette.
    if (state.flags.story[0x1c6])
        prepare_field_portrait(assets.scene.objects, retained.portrait, retained.object_colors);
    retained.actions.occupancy =
        initialize_field_occupancy(map, field, *field.update_order[0], retained.actions.player_tile,
                                   retained.actions.player_terrain);
    // Keep the old tile/terrain/local cache through the real startup script.
    // InitZLevel refreshes it only after startup gives control back.
    retained.fade_in = plan.fade_in;
    retained.startup = plan.run_startup ? std::optional{assets.startup} : std::nullopt;
    retained.map_presentation_pending = true;
    return {std::move(assets.scene), std::move(retained)};
}
FieldLoop FieldLoop::load_destination(const ContentPack& pack) const {
    require(phase_ == Phase::stopped && stopped_ == FieldLoopBoundary::map_load,
            "Field scene is not at its destination-load boundary");
    const auto& plan = *owned_.transition.pending;
    auto assets = load_field_map_entry_assets(pack, plan.map, display_.map(), plan.advance_scene);
    // Ordinary character clearing and vehicle loading do not replace this
    // prefix. New special definitions can overwrite it during preparation.
    std::copy_n(assets_.objects.special_tiles.begin(), 32,
                assets.scene.objects.special_tiles.begin());
    auto entry = prepare_field_map_entry(std::move(assets), owned_);
    return FieldLoop(std::move(entry.assets), std::move(entry.seed));
}
} // namespace ff6
