#include "ff6/advance_den.hpp"
#include "ff6/field_session.hpp"
#include "rom-materials/world_veldt_song.macros.inc"
#include "rom-materials/world_session_effects.macros.inc"
#include "rom-materials/world_pigeon_frame_period.macros.inc"
#include "rom-materials/world_vehicle_battle_split.macros.inc"
#include "rom-materials/world_doom_gaze_selection.macros.inc"
#include "rom-materials/world_dismount_sound_deadline.macros.inc"
#include "rom-materials/world_dismount_fade_deadline.macros.inc"
#include "rom-materials/world_poison_mosaic_parameters.macros.inc"
#include "rom-materials/world_battle_zoom_span.macros.inc"
#include "rom-materials/approach_duration.macros.inc"
#include "rom-materials/audio_loading_choices.macros.inc"
#include "ff6/game_time.hpp"
#include <algorithm>

namespace ff6 {
void FieldSession::enter_world(const ContentPack& pack, const FieldMapLoadPlan& plan) {
    const auto arrival = std::get<WorldMapArrival>(plan.arrival);
    if (plan.map != 2 && arrival.vehicle == 3)
        throw std::runtime_error("This world vehicle requires its own traversal owner");
    const auto& script = scene_.assets_.actions.script;
    if (arrival.event_resume >= script.size())
        throw std::runtime_error("Invalid world entry event");
    world_script_ = script[arrival.event_resume] == 0xff
                        ? std::nullopt
                        : std::optional{WorldScriptState{arrival.event_resume, 0, {}}};
    WorldState world;
    world.minimap = scene_.owned_.world_minimap;
    world.map = static_cast<std::uint8_t>(plan.map);
    world.x = static_cast<std::uint16_t>(arrival.position.x * 16U);
    world.y = static_cast<std::uint16_t>(arrival.position.y * 16U);
    const auto facing = plan.return_facing.value_or(scene_.owned_.travel.return_facing);
    world.facing = (facing & 128U) ? facing & 3U : static_cast<std::uint8_t>(arrival.header_facing);
    if (arrival.vehicle == 2)
        enter_world_chocobo(world, arrival.header_facing);
    if (plan.map == 2 || arrival.vehicle == 1) {
        world.vehicle.emplace();
        world.minimap = plan.map != 2 && scene_.owned_.world_minimap;
        if (plan.map != 2) {
            scene_.owned_.state.flags.story.reset(0x1bb); // InitAirship leaves the Veldt.
            if (scene_.owned_.airship_resume) {
                world.vehicle->heading = unsigned{scene_.owned_.airship_resume->heading} * 256U;
                world.vehicle->altitude = scene_.owned_.airship_resume->altitude;
                scene_.owned_.airship_resume.reset();
            }
            // VehicleMain calls ClearAnimData (EE/4118): keep the initial
            // frame hidden until the selected travel owner publishes it.
            // A forced airship frame would survive the first picture snapshot
            // when an authored FD command selects Esper graphics instead.
        }
    }
    scene_.owned_.world = world;
    scene_.owned_.state.field.parent_map = plan.parent;
    scene_.owned_.transition.pending.reset();
    if (!world_script_)
        scene_.owned_.events = FieldEventRunner::parked(script, scene_.assets_.player.idle_event);
    reload_world(pack);
}
void FieldSession::begin_world_event(const ContentPack& pack, FieldEventRunner& events,
                                    std::uint32_t entry) {
    // Independent world interactions need a fresh field return owner. An
    // authored world-to-field continuation then resumes this invocation,
    // never an old transport script or the parked field's empty call stack.
    events = FieldEventRunner::parked(field_program(pack), scene_.assets_.player.idle_event);
    events.begin_object_event(entry);
    world_script_ = WorldScriptState{entry, 0, {}};
}
void FieldSession::begin_advance_scene(const AdvanceSceneEntry& encounter) {
    auto& seed = scene_.owned_;
    if (!advance_events_ || !seed.world || !seed.advance || !seed.advance->requires_adventures)
        throw std::logic_error("Invalid Advance scene handoff");
    // The handheld world callbacks replace travel with a fresh field entry.
    // The deck's own script selects the final port. Never resume the
    // suspended sailing commands, which can cross a second interception.
    FieldMapLoadPlan plan;
    plan.map = encounter.scene.map;
    // The Shrine exterior uses its own field map and normal entrance table.
    // The other world intercepts load staged scenes over existing scenery.
    plan.advance_scene = !advance_shrine_room(plan.map);
    plan.arrival = FieldMapArrival{{encounter.scene.x, encounter.scene.y}};
    plan.parent = seed.state.field.parent_map;
    plan.characters = save_field_character_locations(seed.state.field);
    plan.run_startup = true;
    seed.events = FieldEventRunner::parked(scene_.assets_.actions.script,
                                           scene_.assets_.player.idle_event);
    if (encounter.ferry_direction)
        seed.events.set_advance_flag(advance_events_->ferry.direction_flag, *encounter.ferry_direction);
    // The pending exit blocks further commands. Keep the script's picture
    // (including the ferry) until advance_world_exit retires it at black,
    // just as for an authored world exit (EE/045F, EE/22B6).
    queue_world_exit(std::move(plan), WorldExitFade::event);
    seed.world->dx = seed.world->dy = 0;
}
void FieldSession::reload_world(const ContentPack& pack) {
    auto& seed = scene_.owned_;
    auto& world = *seed.world;
    world_assets_ = load_world_assets(pack, world.map, seed.state.flags);
    // EE/83D7 consumes the parent override once. Reloading a world save
    // also has a resolved direction, including saves made with a stale flag.
    // The Serpent Trench takes a separate path before this write.
    if (world.map != 2)
        seed.travel.return_facing = world.facing;
    if (seed.advance && seed.advance->requires_adventures && !advance_events_)
        advance_events_ = decode_advance_events(pack.get(advance_events_resource));
    // Only InitAirship reaches EE/8698. InitSnakeRoad reloads its own
    // tilemap and jumps straight to the vehicle interrupts.
    if (world.vehicle && world.map != 2)
        doom_gaze_locations_ = initialize_doom_gaze_locations(
            seed.actions.random_index, world_assets_->battles.random);
    world.encounter_origin = {wrap8(world.x / 16), wrap8(world.y / 16)};
    world.forest = world.map < 2 && (world_tile_properties(*world_assets_, world) & 32U) != 0;
    world_brightness_ = 0;
    world.clock = 0;
    world_water_phase_offset_ = 0;
    world.remaining = world.walk_phase = world.walk_clock = world.poison_flash = 0;
    world.boarding_ready = false;
    world.stop_walking();
    boundary_ = FieldLoopBoundary::frame;
    stopped_ = pending_tick_ = loading_ = false;
    notice_.clear();
}
RasterScene FieldSession::world_scene() const {
    const auto& seed = scene_.state();
    const auto leader = seed.state.field.update_order[0];
    if (!leader || *leader >= 16)
        throw std::logic_error("World has no party leader");
    auto presentation = world_script_ ? world_script_->presentation : WorldPresentation{};
    if (seed.state.flags.story[0x1b9]) presentation.parked_airship = seed.parked_airship;
    presentation.water_phase_offset=world_water_phase_offset_;
    return compose_world_scene(
        *world_assets_, *seed.world, seed.state.roster.characters[*leader].graphics,
        seed.state.field.objects[*leader].upper.palette, world_brightness_, FF6_ROM_VALUE_WORLD_ONFOOT_CAMERA_SCALE_0,
        presentation);
}
void FieldSession::publish_world_picture(std::optional<std::uint8_t> brightness_override) {
    const auto& seed=scene_.state();
    const auto leader=seed.state.field.update_order[0];
    if (!leader || *leader >= 16) throw std::logic_error("World has no party leader");
    auto presentation=world_script_ ? world_script_->presentation : WorldPresentation{};
    if (seed.state.flags.story[0x1b9]) presentation.parked_airship=seed.parked_airship;
    presentation.water_phase_offset=world_water_phase_offset_;
    PublishedWorld snapshot{*seed.world,std::move(presentation),seed.state.roster.characters[*leader].graphics,
        seed.state.field.objects[*leader].upper.palette,brightness_override.value_or(world_brightness_)};
    // The Trench is controlled by an authored route, but its camera uses
    // the same continuous vehicle coordinates as ordinary free flight.
    // A pending interaction can still be finishing a player step. Keep
    // the travel projection through that step and any immediate exit fade.
    const bool continuing_travel = published_world_ && published_world_->free_motion &&
                                   published_world_->state.map == seed.world->map &&
                                   (world_exit_ || published_world_->state.remaining);
    snapshot.presentation.hold_vehicle_projection = world_battle_zoom_ && seed.world->vehicle;
    // Encounter selection still publishes the last travel picture. Keep
    // its projection until BattleZoom publishes its own object-free view.
    snapshot.free_motion = !world_script_ || continuing_travel || (seed.world->map == 2 && seed.world->vehicle);
    publish_picture(compose_world_scene(*world_assets_,snapshot.state,snapshot.graphics,snapshot.palette,
        snapshot.brightness,0x9000,snapshot.presentation),PictureKind::world);
    published_world_=std::move(snapshot);
}
std::optional<std::uint8_t> FieldSession::pending_airship_song() const {
    const auto& seed = scene_.state();
    const auto& flags = seed.state.flags.story;
    if (!world_assets_ || !seed.world || !seed.world->airship_transition || flags[0x1cc])
        return std::nullopt;
    // The camera switches travel modes only once. The second half of the
    // animation already owns the new cue. Liftoff always leaves the Veldt.
    using Phase = WorldAirshipTransition::Phase;
    const auto phase = seed.world->airship_transition->phase;
    const bool lifting = phase == Phase::lift_ground;
    if (!lifting && phase != Phase::descend && phase != Phase::land_camera)
        return std::nullopt;
    if (!lifting && flags[0x1bb]) return std::uint8_t{FF6_ROM_VALUE_WORLD_VELDT_SONG_0};
    const auto& songs = lifting ? world_assets_->airship_songs : world_assets_->songs;
    return songs[seed.world->map * 2 + unsigned{flags[0x1b8]}];
}
void FieldSession::queue_world_exit(FieldMapLoadPlan plan, WorldExitFade fade) {
    world_exit_ = std::move(plan);
    world_exit_fade_ = fade;
}
void FieldSession::advance_world_exit(const ContentPack& pack) {
    auto& world = *scene_.owned_.world;
    if (world_exit_fade_ == WorldExitFade::vehicle && world_script_ && world.map != 2 &&
        world.vehicle && world.vehicle->picture && !world_script_->presentation.held_sky) {
        // VehicleMain leaves the panorama at the last pre-move origin
        // (EE/0122). FadeOutVehicle (EE/22DF) presents the completed move
        // once, then dims it without another input, script or clock step.
        const auto& picture = *world.vehicle->picture;
        world_script_->presentation.held_sky =
            WorldPanorama{picture.sky_heading, picture.lean, picture.ground_rows};
        prepare_world_vehicle_picture(world);
    }
    world_brightness_ = advance_world_exit_fade(world_brightness_, world_exit_fade_);
    publish_world_picture();
    if (world_brightness_) return;

    const auto plan = *world_exit_;
    if (plan.dispatch_world) {
        world_exit_.reset();
        enter_world(pack, plan);
    } else {
        auto& seed = scene_.owned_;
        seed.transition.pending = plan;
        seed.transition.fade = {};
        seed.world.reset();
        // Ordinary travel already owns an idle field continuation.
        // Authored arrivals and Game Over retain their explicit event.
        auto assets = load_field_map_entry_assets(pack, plan.map, scene_.map(), plan.advance_scene);
        auto entry = prepare_field_map_entry(std::move(assets), std::move(seed));
        scene_ = FieldLoop(std::move(entry.assets), std::move(entry.seed));
        world_exit_.reset();
        world_script_.reset();
        world_assets_.reset();
        observed_frames_ = 0;
    }
    ++maps_loaded_;
}
FieldSessionTick FieldSession::advance_world(const ContentPack& pack, Buttons buttons) {
    if (!world_assets_)
        reload_world(pack);
    auto& seed = scene_.owned_;
    auto& world = *seed.world;
    FieldSessionTick tick;
    sample_input(seed.input, seed.settings, InputContext::field, buttons, 0);
    tick.complete = tick.input_sampled = true;
    ++ticks_;
    advance_game_time(seed.menu.time, seed.menu.time_frames);
    if (!world.clock && !world_exit_ && !world_battle_zoom_) {
        const auto song =
            seed.state.flags.story[0x1cc] ? seed.map_song
            : world.map == 2
                ? world_assets_->trench_songs[unsigned{seed.state.flags.story[0x1b8]}]
            : seed.state.flags.story[0x1bb]
                ? std::uint8_t{FF6_ROM_VALUE_WORLD_VELDT_SONG_0}
                : (world.vehicle ? world_assets_->airship_songs
                   : world.chocobo ? world_assets_->chocobo_songs
                                   : world_assets_->songs)[world.map * 2 +
                                                         unsigned{seed.state.flags.story[0x1b8]}];
        seed.map_song = song;
        tick.audio.push_back(GameSong{song, 255});
    }
    if (world_exit_) {
        advance_world_exit(pack);
        return tick;
    }
    // Both the vehicle fade and the on-foot zoom bypass the field mosaic.
    // Share its incremental decoding, leaving the last tick for entry.
    if (world_battle_zoom_ > 1)
        preparing_battle_.prepare_next(pack);
    // A scripted vehicle encounter suspends its continuation and its momentum.
    // VehicleBattleEffect fades for forty pictures without advancing travel.
    if (world_battle_zoom_ && world.vehicle) {
        world_brightness_ = advance_vehicle_battle_fade(world, world_brightness_, world_battle_zoom_);
        publish_world_picture();
        if (!--world_battle_zoom_) enter_battle(pack);
        return tick;
    }
    if (world.airship_transition) {
        const bool was_flying = world.vehicle.has_value();
        const auto song = pending_airship_song();
        const bool finished = advance_airship_transition(*world_assets_, world);
        world_brightness_ = world.airship_transition->brightness;
        if (was_flying != world.vehicle.has_value()) {
            if (world.vehicle) {
                seed.state.flags.story.reset(0x1bb);
                doom_gaze_locations_ = initialize_doom_gaze_locations(
                    seed.actions.random_index, world_assets_->battles.random);
            } else {
                // ExitVehicle reloads the direction saved at world entry
                // ($1F68), independently of walking or flight heading.
                world.facing = seed.travel.return_facing & 3U;
            }
            if (song) {
                seed.map_song = *song;
                tick.audio.push_back(GameSong{*song, 255});
            }
        }
        if (finished) world.airship_transition.reset();
        publish_world_picture();
        return tick;
    }
    if (world.remaining && world.poison_flash)
        world.poison_flash -= FF6_ROM_VALUE_WORLD_POISON_MOSAIC_PARAMETERS_0;
    if (world_script_) {
        const bool on_foot = !world.vehicle && !world.chocobo;
        if (on_foot) {
            world.boarding_ready = true;
            // EE/049A advances light on every ordinary walking visit, even
            // while a script waits for the party to reach the next tile.
            // The exit command then fades from that already prepared level.
            world_brightness_ = advance_world_brightness(
                world, world_brightness_, world_script_->presentation.target_brightness);
        }
        // MovePlayer reaches ExecWorldCmd only at a tile boundary
        // (EE/1D4E, 1E1F). A pending event owns the next arrival, so
        // finish the accepted step without polling for another one.
        if (world.remaining) {
            advance_world_walk(*world_assets_, world, 0);
            if (!world.remaining) world.stop_walking();
            publish_world_picture();
            return tick;
        }
        // Publish the camera origin and sprites before the next authored
        // movement/perspective update. Judgment moves under the beam this
        // way too. Vector instead publishes the already advanced origin
        // and propeller frame with its skyline (EE/09E9).
        if (world.vehicle && !world_script_->presentation.crash && !world_script_->presentation.ruin &&
            !world_script_->presentation.falcon && !world_script_->presentation.approach)
            prepare_world_vehicle_picture(world);
        const auto exit = advance_world_script(scene_.assets_.actions.script, *world_script_, world,
                                               seed.state.flags);
        // D2/D3 capture the parent during command execution (EE/7345,
        // EE/73A2), before the last automatic vehicle movement.
        const FieldTilePosition parent_tile{wrap8(world.x / 16U), wrap8(world.y / 16U)};
        if (!exit && advance_events_ && seed.advance && world_script_->presentation.ship) {
            if (const auto deck = advance_ferry_encounter(*advance_events_, *seed.advance,
                                                          seed.state.flags, world, *world_script_)) {
                publish_world_picture();
                begin_advance_scene(*deck);
                return tick;
            }
        }
        if (world_script_->parked_airship) {
            seed.parked_airship = world_script_->parked_airship;
            world_script_->parked_airship.reset();
        }
        if (world.vehicle) {
            if (world_script_->presentation.falcon) {
                // EE/5051 draws spray from the shared field random sequence.
                auto& rise = *world_script_->presentation.falcon;
                rise.random = seed.actions.random_index;
                advance_falcon_rise(*world_assets_, rise);
                seed.actions.random_index = rise.random;
                advance_world_vehicle(*world_assets_, world, 0, seed.state.flags);
            } else if (world_script_->presentation.judgment) {
                auto& shot = *world_script_->presentation.judgment;
                if (advance_world_judgment(*world_assets_, shot))
                    tick.audio.push_back(GameSoundEffect{FF6_ROM_VALUE_WORLD_SESSION_EFFECTS_0, 128});
                seed.actions.random_index = shot.random;
                advance_world_vehicle(*world_assets_, world, 0, seed.state.flags);
            } else if (world_script_->presentation.ruin) {
                if (advance_world_ruin_explosion(*world_script_->presentation.ruin))
                    tick.audio.push_back(GameSoundEffect{FF6_ROM_VALUE_WORLD_SESSION_EFFECTS_1, 128});
            } else if (world_script_->presentation.crash) {
                advance_airship_crash(*world_assets_, *world_script_->presentation.crash, world);
            } else if (world_script_->presentation.approach) {
                advance_world_approach(*world_assets_, *world_script_->presentation.approach, world);
                // The cinematic advances the normal airship propellers, but
                // owns its camera position independently of steering input.
                advance_world_vehicle(*world_assets_, world, 0, seed.state.flags);
            } else advance_world_vehicle(*world_assets_, world, seed.input.held, seed.state.flags);
            if (world_script_->presentation.smoke)
                advance_airship_smoke(*world_assets_, *world_script_->presentation.smoke);
            auto& presentation = world_script_->presentation;
            if (presentation.pigeon && !--presentation.pigeon_wait) {
                presentation.pigeon_phase = static_cast<std::uint8_t>((presentation.pigeon_phase + 1U) & 3U);
                presentation.pigeon_wait = FF6_ROM_VALUE_WORLD_PIGEON_FRAME_PERIOD_0;
            }
        }
        // Dedicated cinematics own their light. Ordinary scripted travel
        // uses the same picture timing as player control, including waits.
        const auto target = world_script_->presentation.target_brightness;
        if (world_script_->presentation.falcon)
            world_brightness_ = world_script_->presentation.falcon->picture_brightness;
        else if (world_script_->presentation.judgment)
            world_brightness_ = world_script_->presentation.judgment->picture_brightness;
        else if (world_script_->presentation.approach)
            world_brightness_ = world_script_->presentation.approach->brightness;
        else if (world_script_->presentation.ruin)
            world_brightness_ = world_script_->presentation.ruin->brightness;
        else if (world_script_->presentation.crash)
            world_brightness_ = world_script_->presentation.crash->picture_brightness;
        else if (!on_foot && !exit)
            world_brightness_ = advance_world_brightness(world, world_brightness_, target);
        ++world.clock;
        if (exit) {
            const auto& entrance = exit->entrance;
            if (entrance.map >= 415)
                throw std::runtime_error("Unsupported authored world destination");
            FieldMapLoadPlan plan;
            plan.map = entrance.map;
            plan.dispatch_world = entrance.map < 3;
            if (plan.dispatch_world)
                plan.arrival = WorldMapArrival{entrance.destination,
                    static_cast<FieldFacing>(entrance.facing), exit->vehicle, exit->resume};
            else
                plan.arrival =
                    FieldMapArrival{entrance.destination, static_cast<FieldFacing>(entrance.facing),
                                    entrance.show_name};
            plan.characters = save_field_character_locations(seed.state.field);
            plan.parent = entrance.set_parent ? FieldDestination{world.map, parent_tile.x, parent_tile.y,
                                                                 // VehicleCmd_d2/d3 retain parent facing;
                                                                 // only WorldCmd_d2/d3 replace it (EE/7345,7DF4).
                                                                 world.vehicle ? seed.state.field.parent_map.facing
                                                                               : world.facing}
                                              : seed.state.field.parent_map;
            plan.run_startup = (exit->flags & 128U) != 0;
            plan.fade_in = (exit->flags & 64U) == 0;
            plan.keep_dimensions = (exit->flags & 32U) != 0;
            seed.events.resume_from_world(exit->resume);
            queue_world_exit(std::move(plan), exit->fade);
            // FadeOutVehicle waits for the current picture before dimming.
            // WorldMain goes directly to the first fade step instead.
            if (exit->fade != WorldExitFade::vehicle) {
                advance_world_exit(pack);
                return tick;
            }
        } else if (world_script_->battle) {
            const auto [group, background] = *world_script_->battle;
            FieldBattleRequest request;
            request.formation = world_assets_->battles.event_groups[group][seed.menu.time_frames < FF6_ROM_VALUE_WORLD_VEHICLE_BATTLE_SPLIT_0 ? 0 : 1];
            request.background = background;
            // VehicleCmd_ca (EE/72EA, commands CA–CF) clears $11E4.
            // Only walking encounters inherit the map's music switch.
            request.continue_music = false;
            request.field_return.fade_in = true;
            seed.battle = request;
            world_script_->battle.reset();
            world_battle_zoom_ = vehicle_battle_frames;
            tick.audio.push_back(GameSoundEffect{FF6_ROM_VALUE_AUDIO_LOADING_CHOICES_10, 128});
        } else if (!world_script_->wait && !world_script_->movement_visits &&
                   !world_script_->walk_distance &&
                   (!world_script_->presentation.castle || world_script_->presentation.castle->finished) &&
                   (!world_script_->presentation.ruin || world_script_->presentation.ruin->finished) &&
                   (!world_script_->presentation.judgment || world_script_->presentation.judgment->finished) &&
                   (!world_script_->presentation.crash || world_script_->presentation.crash->finished) &&
                   (!world_script_->presentation.approach || world_script_->presentation.approach->frame >= FF6_ROM_VALUE_APPROACH_DURATION_0) &&
                   slice(scene_.assets_.actions.script, world_script_->position, 1)[0] == 0xff) {
            seed.world_minimap = world.minimap;
            world_script_.reset();
            seed.events = FieldEventRunner::parked(field_program(pack),
                                                   scene_.assets_.player.idle_event);
        }
        publish_world_picture();
        return tick;
    }
    if (world_battle_zoom_) {
        const auto at = (FF6_ROM_VALUE_WORLD_BATTLE_ZOOM_SPAN_0 / 2U - world_battle_zoom_) * 2U;
        const auto leader = *seed.state.field.update_order[0];
        PublishedWorld snapshot{world,{},seed.state.roster.characters[leader].graphics,
            seed.state.field.objects[leader].upper.palette,world_assets_->battle_zoom[at+1],
            static_cast<std::uint16_t>(unsigned{world_assets_->battle_zoom[at]}*256),true};
        snapshot.presentation.water_phase_offset=world_water_phase_offset_;
        auto image=compose_world_scene(*world_assets_,snapshot.state,snapshot.graphics,snapshot.palette,
                                      snapshot.brightness,snapshot.camera_scale,snapshot.presentation);
        image.objects.reset(); // BattleZoom disables the object plane.
        publish_picture(std::move(image),PictureKind::world);
        published_world_=std::move(snapshot);
        if (!--world_battle_zoom_)
            enter_battle(pack);
        return tick;
    }
    world_brightness_ = advance_world_brightness(world, world_brightness_);
    if (world.vehicle) {
        auto& v = *world.vehicle;
        std::optional<std::uint32_t> event;
        // LandAirship tests the tile under the craft before this frame's motion.
        if (held(seed.input.held, Button::b) && !held(seed.input.held, Button::y)) {
            const auto properties = world_tile_properties(*world_assets_, world);
            if (!(properties & 2U)) {
                if (world.map == 1 && (properties & 0xc000U))
                    event = properties & 0x8000U ? world_assets_->kefka_tower_event
                                                : world_assets_->phoenix_cave_event;
                else {
                    if (world.map == 1 && !(properties & 0x2000U) && advance_events_ &&
                        seed.advance && seed.advance->requires_adventures) {
                        const auto den = decode_advance_den(pack.get(advance_den_resource));
                        if (const auto site = advance_airship_landing(den, *seed.advance, seed.state, world)) {
                            begin_advance_scene(*site);
                            publish_world_picture();
                            return tick;
                        }
                    }
                    if (properties & 0x2000U) seed.state.flags.story.set(0x1bb);
                    seed.parked_airship = FieldTilePosition{wrap8(world.x / 16), wrap8(world.y / 16)};
                    seed.state.flags.story.set(0x1b9);
                    seed.airship_resume.reset();
                    begin_airship_landing(world, world_brightness_);
                }
            }
        }
        if (held(seed.input.pressed, Button::start)) {
            world.minimap = !world.minimap;
            seed.world_minimap = world.minimap;
        }
        if (!world.airship_transition) {
            const bool deck = !event && held(seed.input.pressed, Button::x);
            if (!event && !deck && encounters_doom_gaze(world, doom_gaze_locations_, seed.input.held,
                                     (seed.state.battle_variables[9] & 1U) != 0)) {
                // EE/6F3A uses the first event-group entry without a random
                // formation draw. Stop velocity without rounding the origin.
                prepare_world_vehicle_picture(world);
                v.speed = 0; v.turn = v.climb = 0;
                FieldBattleRequest request;
                request.formation = world_assets_->battles.event_groups[FF6_ROM_VALUE_WORLD_DOOM_GAZE_SELECTION_0 / 4][0];
                request.background = FF6_ROM_VALUE_WORLD_DOOM_GAZE_SELECTION_1;
                request.field_return.fade_in = true;
                seed.battle = request;
                doom_gaze_encounter_ = true;
                world_battle_zoom_ = vehicle_battle_frames;
                tick.audio.push_back(GameSoundEffect{FF6_ROM_VALUE_AUDIO_LOADING_CHOICES_10, 128});
            } else {
                // GetVehicleInput queues an event. MoveVehicle still finishes
                // this pilot step before executing the script on the next visit.
                prepare_world_vehicle_picture(world);
                const auto resume = advance_world_vehicle(*world_assets_, world, seed.input.held,
                                                          seed.state.flags, true);
                ++world.clock;
                if (deck) {
                    seed.airship_resume = resume;
                    event = world_assets_->airship_deck_event;
                }
            }
        }
        publish_world_picture();
        if (event) begin_world_event(pack, seed.events, *event);
        return tick;
    }
    if (world.chocobo) {
        if (!world.chocobo->dismount && held(seed.input.pressed, Button::start)) {
            world.minimap = !world.minimap;
            seed.world_minimap = world.minimap;
        }
        if (advance_world_chocobo(*world_assets_, world, seed.input.held)) {
            if (world_tile_properties(*world_assets_, world) & 0x2000U)
                seed.state.flags.story.set(0x1bb);
            world.chocobo.reset();
            world.x &= 4080;
            world.y &= 4080;
            reload_world(pack);
        } else if (world.chocobo->dismount) {
            const auto age = world.chocobo->departure_frame();
            if (age == FF6_ROM_VALUE_WORLD_DISMOUNT_SOUND_DEADLINE_0)
                tick.audio.push_back(GameSoundEffect{FF6_ROM_VALUE_WORLD_SESSION_EFFECTS_2, 128});
            if (age > FF6_ROM_VALUE_WORLD_DISMOUNT_FADE_DEADLINE_0)
                world_brightness_ = static_cast<std::uint8_t>(FF6_ROM_VALUE_WORLD_DISMOUNT_FADE_DEADLINE_0 + 15 - age);
        }
        publish_world_picture();
        return tick;
    }
    const auto walk = world_assets_->diagonal ? walk_buttons(seed.input.held, scene_.walk_stick_)
                                              : seed.input.held;
    const bool completed_step = !world.remaining && (world.dx || world.dy);
    if (completed_step) {
        // EE/1D54 applies destination cover before events, entrances and
        // encounters. Any of them can skip the next walking update entirely.
        world.forest = (world_tile_properties(*world_assets_, world) & 32U) != 0;
        const FieldTilePosition tile{wrap8(world.x / 16), wrap8(world.y / 16)};
        const auto [destination, on_trigger] =
            world_entrance_at(*world_assets_, field_event_script(pack), seed.state.flags, tile);
        if (destination) {
            const auto& entrance = destination->entrance;
            FieldMapLoadPlan plan;
            plan.map = entrance.map;
            if (plan.map < 3 || plan.map >= 415)
                throw std::runtime_error("Unsupported world entrance destination");
            plan.arrival =
                FieldMapArrival{entrance.destination, static_cast<FieldFacing>(entrance.facing),
                                entrance.show_name};
            plan.characters = save_field_character_locations(seed.state.field);
            plan.parent = entrance.set_parent
                              ? FieldDestination{world.map, tile.x, tile.y, world.facing}
                              : seed.state.field.parent_map;
            plan.run_startup = (destination->flags & 128U) != 0;
            plan.fade_in = (destination->flags & 64U) == 0;
            plan.keep_dimensions = (destination->flags & 32U) != 0;
            queue_world_exit(std::move(plan), destination->fade);
            world.stop_walking();
            // WorldMain updates water once on the entrance visit, then
            // holds that picture for the remaining fade steps.
            ++world.clock;
            advance_world_exit(pack);
            return tick;
        }
        if (!on_trigger && !seed.state.flags.story[0x1cd]) {
            // The authored desert interception precedes the rate/RNG visit.
            // A disabled option must consume exactly the native draws.
            if (advance_events_ && seed.advance)
                advance_encounter_ = advance_desert_encounter(*advance_events_, *seed.advance,
                    seed.state.flags, *world_assets_, world, false);
            const auto battle = advance_encounter_ ? std::optional{advance_encounter_->battle}
                : select_world_encounter(*world_assets_, world, seed.battle_random,
                                         seed.encounter_counter, seed.state.field.equipment_effects,
                                         seed.state.flags.story[0x2bc], seed.state.encountered_formations);
            if (battle) {
                seed.battle = battle;
                seed.state.field.objects[*seed.state.field.update_order[0]].facing = world.facing;
                world_battle_zoom_ = FF6_ROM_VALUE_WORLD_BATTLE_ZOOM_SPAN_0 / 2;
                world.stop_walking();
                tick.audio.push_back(GameSoundEffect{FF6_ROM_VALUE_AUDIO_LOADING_CHOICES_10, 128});
            }
        }
    }
    if (!world_battle_zoom_) {
        if (!world.remaining && held(seed.input.pressed, Button::start)) {
            world.minimap = !world.minimap;
            seed.world_minimap = world.minimap;
        }
        const bool ground_event = seed.state.flags.story[0x1ba];
        const auto input = advance_world_foot(*world_assets_, world, walk, seed.input.pressed,
            seed.state.flags.story[0x1b9] ? seed.parked_airship : std::nullopt, ground_event);
        if (input.started_step && apply_world_step_effects(seed.state.roster, seed.player.effects)) {
            world.poison_flash = FF6_ROM_VALUE_WORLD_POISON_MOSAIC_PARAMETERS_1;
            tick.audio.push_back(GameSoundEffect{FF6_ROM_VALUE_WORLD_SESSION_EFFECTS_3, 128});
        }
        if (input.board) {
            // EE/9504 updates the rotor before drawing the empty deck.
            publish_world_picture();
            if (ground_event)
                begin_world_event(pack, seed.events, world_assets_->airship_ground_event);
            else
                begin_airship_liftoff(world, world_brightness_);
            return tick;
        }
        if (input.open_menu) {
            // EE/03A3 can open the menu before the world has fully faded
            // in. Start FadeOut at the current level. The optional blur
            // instead uses 15 as its capture cue and opacity clock.
            if (!quick_menu_fade_) {
                menu_fade_ = advance_world_exit_fade(world_brightness_, WorldExitFade::entrance);
                publish_world_picture(menu_fade_);
                if (!menu_fade_) enter_field_menu(pack, buttons);
                return tick;
            }
            menu_fade_ = 15;
        }
    }
    publish_world_picture();
    return tick;
}
} // namespace ff6
