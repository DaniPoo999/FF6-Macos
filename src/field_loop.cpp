#include "rom-materials/field_event_mosaic_start.macros.inc"
#include "rom-materials/field_startup_fade.macros.inc"
#include "rom-materials/field_event_fade_brightness.macros.inc"
#include "rom-materials/field_window_anchor_x.macros.inc"
#include "rom-materials/field_flashlight_anchor_y.macros.inc"
#include "ff6/advance_formations.hpp"
#include "ff6/advance_den_maps.hpp"
#include "ff6/advance_den_treasures.hpp"
#include "ff6/advance_den.hpp"
#include "ff6/field_loop.hpp"
#include "ff6/field_adaptive.hpp"
#include "ff6/advance_learning.hpp"
#include "ff6/advance_events.hpp"
#include "ff6/advance.hpp"
#include "ff6/field_party_switch.hpp"
#include <algorithm>

namespace ff6 {
// The original event fade endpoints are opposite unsigned bytes. Their shared
// native magnitude is restored from both authenticated choices, not retained
// as an executable fallback in the Builder template.
static_assert(FF6_ROM_VALUE_FIELD_EVENT_FADE_BRIGHTNESS_0 +
              FF6_ROM_VALUE_FIELD_EVENT_FADE_BRIGHTNESS_1 == 256U);
namespace {
void require(bool value, const char* why) {
    if (!value)
        throw std::invalid_argument(why);
}
ByteView records(ByteView pointers, ByteView data, unsigned map, unsigned count, unsigned base,
                 unsigned stride) {
    require(map < count && pointers.size() == (count + 1U) * 2U,
            "Invalid field trigger pointer table");
    const unsigned first = read16(pointers, map * 2U), end = read16(pointers, map * 2U + 2U);
    require(first >= base && end >= first && end - base <= data.size() &&
                (first - base) % stride == 0 && (end - first) % stride == 0,
            "Invalid field trigger record range");
    return data.subspan(first - base, end - first);
}
const FieldObject& selected(const FieldObjects& field) {
    require(field.update_order[0] && *field.update_order[0] < field.objects.size(),
            "Field loop needs a selected actor");
    return field.objects[*field.update_order[0]];
}
bool aligned(const FieldObject& actor, bool fractions) {
    return fractions ? actor.x % 4096 == 0 && actor.y % 4096 == 0
                     : ((actor.x >> 8U) & 15U) == 0 && ((actor.y >> 8U) & 15U) == 0;
}
FieldOverlayView overlay_view(const FieldScroll& scroll) {
    const auto origins = field_scroll_origins(scroll);
    return {{wrap16(static_cast<std::uint32_t>(origins[0].x)),
             wrap16(static_cast<std::uint32_t>(origins[0].y))},
            {scroll.layers[0][0].follow_rate, scroll.layers[0][1].follow_rate},
            0};
}
} // namespace

FieldLoopAssets load_field_loop_assets(const ContentPack& pack, std::uint16_t map,
                                       const FieldMap* previous_display) {
    FieldLoopAssets result;
    result.map = previous_display ? load_field_map_destination(pack, map, *previous_display)
                                  : load_field_map(pack, map);
    result.animation = load_field_animation(pack, result.map.definition);
    result.objects = load_field_object_view(pack);
    result.actions = load_field_action_data(pack);
    if (has_advance_feature(pack, AdvanceFeature::adventures)) {
        const auto events = decode_advance_events(pack.get(advance_events_resource));
        const auto auction = decode_advance_auction(pack.get(advance_auction_resource));
        require(auction.flags.purchased == events.coliseum.purchased_flag &&
                auction.flags.defeated == events.coliseum.defeated_flag,
                "Mismatched Advance auction flags");
        result.advance_auction = auction;
        result.advance_awards = {events.ferry.award, events.desert.award, events.coliseum.award, events.den.award};
    }
    result.player = load_field_player_data(pack, map);
    result.dash = load_pixel_dash(pack);
    result.diagonal = has_pixel_diagonal(pack);
    result.party = load_party_data(pack);
    result.actor_names = ActorNames(pack);
    result.equipment = load_equipment_data(pack);
    result.menu_items = load_menu_items(pack);
    result.dialogue = load_field_dialogue(pack);
    result.battles = load_field_battle_data(pack);
    result.timer_graphics = load_event_timer_graphics(pack);
    result.window_sine = load_field_window_sine(pack);
    result.entrances = load_field_entrances(pack, map);
    std::array<std::uint8_t, 33> properties{};
    if (is_advance_extra_map(map) && has_advance_feature(pack, AdvanceFeature::adventures)) {
        const auto den = decode_advance_den(pack.get(advance_den_resource));
        const auto& room = den.room(map);
        for (const auto& tile : room.tiles)
            result.triggers.push_back({{tile.x, tile.y}, tile.event});
        properties = decode_advance_den_map(pack.get(advance_den_maps_resource), map).properties;
        if (properties[5] & 128U) {
            const auto groups = decode_advance_formations(pack.get(advance_formations_resource));
            result.battles.map_groups[map] = room.group;
            result.battles.map_rates[map] = room.rate;
            result.battles.random_groups[room.group] = groups.random_group(room.group);
        }
    } else {
        const auto triggers = pack.get("data_c40000_event_triggers");
        constexpr unsigned base = 417U * 2U;
        require(triggers.size() >= base, "Truncated field trigger resource");
        const auto entries = records(slice(triggers, 0, base),
                                     slice(triggers, base, triggers.size() - base), map, 416, base, 5);
        for (std::size_t at = 0; at < entries.size(); at += 5) {
            const auto event = read24(entries, at + 2);
            require(event < result.actions.script.size(), "Field trigger event outside script");
            result.triggers.push_back({{entries[at], entries[at + 1]}, event});
        }
        std::ranges::copy(slice(pack.get("field_structure_map_prop_bin"), std::size_t{map} * 33, 33),
                          properties.begin());
    }
    result.random_encounters = (properties[5] & 128U) != 0;
    result.map_title = properties[0];
    result.waves = load_field_scroll_waves(pack, properties[1]);
    result.spotlights = (properties[1] & 0x20U) != 0;
    result.menu_permissions = properties[1] & 3U;
    result.battle_background = properties[2];
    require(result.map_title < result.dialogue.titles.size(), "Map title outside table");
    return result;
}
std::optional<SongLoad> field_map_song(std::uint8_t map_song, bool override_song,
                                       std::uint8_t& retained_song) {
    if (!override_song) {
        if (map_song == 0)
            return {};
        retained_song = map_song;
    }
    return SongLoad{retained_song, 255, false, false};
}

FieldLoop::FieldLoop(FieldLoopAssets assets, FieldLoopSeed seed)
    : assets_(std::move(assets)), owned_(std::move(seed)),
      updates_(assets_.map, field_map_centers(owned_.actions.scroll)),
      display_(assets_.map, assets_.animation, owned_.third_phase, owned_.palette) {
    require(!owned_.transition.pending, "Field entry still has a pending map load");
    // LoadMap retains the mapped pad state. A press carried through the
    // fade belongs to the previous room, even if startup immediately ends.
    field_confirm_consumed_ = assets_.diagonal && owned_.map_presentation_pending &&
                              held(owned_.input.held, Button::a);
    require(owned_.actions.occupancy.width == assets_.map.definition.layouts[0].width &&
                owned_.actions.occupancy.height == assets_.map.definition.layouts[0].height,
            "Field entry occupancy does not match its map");
    (void)owned_.actions.occupancy.at(0, 0);
    require(owned_.state.field.update_count <= owned_.state.field.update_order.size(),
            "Invalid initial field update count");
    (void)selected(owned_.state.field);
    if (owned_.advance && owned_.advance->requires_adventures) {
        const auto& progress = *owned_.advance;
        for (unsigned i = 0; i < progress.den_dragons.size(); ++i)
            owned_.events.set_advance_flag(wrap8(i), progress.den_dragons.test(i));
        owned_.events.set_advance_flag(8, progress.den_cleared);
        for (unsigned i = 0; i < progress.den_switches.size(); ++i)
            owned_.events.set_advance_flag(wrap8(AdvanceProgress::den_flag(i)), progress.den_switches.test(i));
        // The clear save owns bit 5E even when loading a pre-Shrine save
        // whose legacy Den switch snapshot still has the bit reset.
        owned_.events.set_advance_flag(0x5e, progress.game_cleared);
        owned_.state.flags.story[0x1e5] = progress.shrine_cleared;
        for (const auto& award : assets_.advance_awards)
            owned_.events.set_advance_flag(award.acquired_flag,
                                           owned_.advance->espers_owned.test(award.esper));
        if (assets_.advance_auction) {
            const auto flags = assets_.advance_auction->flags;
            owned_.events.set_advance_flag(flags.unlocked, owned_.advance->auction_unlocked);
            owned_.events.set_advance_flag(flags.purchased, owned_.advance->excalipoor_purchased);
            owned_.events.set_advance_flag(flags.defeated, owned_.advance->gilgamesh_defeated);
        }
    }
    if (owned_.world) {
        // A world save retains the previous field for the next field arrival,
        // but does not re-enter it. Its last scripted coordinates can lie beyond
        // walkable terrain (for example a scrolling exit). WorldSession owns
        // rendering, music and input until an actual field destination loads.
        require(!owned_.startup, "World restoration cannot run a field startup");
        owned_.map_presentation_pending = false;
        owned_.fade_in = false;
        phase_ = Phase::frame_begin;
    } else if (owned_.startup && begin_field_map_startup(owned_.state, owned_.events, *owned_.startup))
        phase_ = Phase::startup_begin;
    else
        finish_startup();
}
bool FieldLoop::event_running() const {
    return owned_.events.continuation() != EventContinuation::script ||
           owned_.events.position() != assets_.player.idle_event;
}
void FieldLoop::sample_field_input(Buttons first, Buttons second) {
    sample_input(owned_.input, owned_.settings, InputContext::field, first, second);
    // Sample releases even between player visits. The same press may still
    // advance dialogue or set a story flag, but cannot open another interaction.
    if (!held(owned_.input.held, Button::a))
        field_confirm_consumed_ = false;
    else if (assets_.diagonal && (event_running() || owned_.dialogue.open()))
        field_confirm_consumed_ = true;
}
bool FieldLoop::run_events(std::size_t& budget) {
    while (budget != 0) {
        --budget;
        const auto result =
            advance_field_contact_event(owned_.state, owned_.actions, owned_.events,
                                        {.confirm_down = held(owned_.input.held, Button::a),
                                         .backgrounds_ready = updates_.ready(),
                                         .map_load_pending = owned_.transition.pending.has_value(),
                                         .dialogue_open = owned_.dialogue.open(),
                                         .dialogue_text_ready = owned_.dialogue.text_ready(),
                                         .fade_active = owned_.transition.fade.active(),
                                         .music_finished = music_finished_,
                                         .music_position = music_position_},
                                        1);
        if (result == EventYield::budget)
            continue;
        if (result != EventYield::operation)
            return true;
        FieldFlagAccess flags(owned_.state);
        if (const auto* esper = std::get_if<EventInventoryEsper>(&owned_.events.pending_request()->operation);
            esper && esper->advance) {
            require(owned_.advance && owned_.advance->requires_adventures && esper->give,
                    "Advance reward outside an adventure");
            // The grant belongs to the event after its animations and battle
            // check. Repeating an already owned grant cannot equip it twice.
            grant_advance_esper(*owned_.advance, esper->esper);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* timer =
                std::get_if<EventSetTimer>(&owned_.events.pending_request()->operation)) {
            owned_.timers.at(timer->identity) =
                {timer->frames, timer->event, timer->pause_in_menu_battle,
                 timer->visible_field, timer->visible_menu_battle, timer->terminate_external};
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* timer =
                std::get_if<EventResetTimer>(&owned_.events.pending_request()->operation)) {
            owned_.timers.at(timer->identity) = {};
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* scroll =
                std::get_if<EventBackgroundScroll>(&owned_.events.pending_request()->operation)) {
            auto& layer = owned_.actions.scroll.layers.at(scroll->layer);
            layer[0].background_rate = scroll->x;
            layer[1].background_rate = scroll->y;
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* palette =
                std::get_if<EventLoadPalette>(&owned_.events.pending_request()->operation)) {
            const auto& colors = assets_.objects.sprites.palettes.at(palette->source);
            if (palette->destination < 8)
                display_.load_palette(palette->destination, colors);
            else {
                owned_.object_base_colors[palette->destination - 8] = colors;
                owned_.object_colors[palette->destination - 8] = colors;
            }
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* filter = std::get_if<EventPaletteFilter>(&owned_.events.pending_request()->operation)) {
            if (filter->first < 128)
                display_.filter_palette(filter->channels, filter->first, std::min<std::uint8_t>(filter->last, 127));
            for (unsigned i = std::max<unsigned>(filter->first, 128); i <= filter->last; ++i) {
                const unsigned palette = (i - 128) / 16, color = i % 16;
                owned_.object_colors[palette][color] =
                    filter_field_color(owned_.object_base_colors[palette][color], filter->channels);
            }
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* palette = std::get_if<EventBackgroundPalette>(&owned_.events.pending_request()->operation)) {
            display_.modify_palette(palette->control, palette->first, palette->last);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* palette = std::get_if<EventSpritePalette>(&owned_.events.pending_request()->operation)) {
            modify_field_sprite_palettes(owned_.object_colors, owned_.object_base_colors,
                                         palette->control, palette->first, palette->last);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (std::holds_alternative<EventRestoreColorMath>(owned_.events.pending_request()->operation)) {
            display_.restore_color_math();
            owned_.flash = {};
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* color =
                std::get_if<EventFixedColor>(&owned_.events.pending_request()->operation)) {
            owned_.flash.ramp(color->control, color->subtract);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* flash =
                std::get_if<EventScreenFlash>(&owned_.events.pending_request()->operation)) {
            owned_.flash.flash(flash->channels);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* rate = std::get_if<EventBackgroundRate>(&owned_.events.pending_request()->operation)) {
            display_.set_background_rate(rate->group, rate->rate);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* portrait = std::get_if<EventPortrait>(&owned_.events.pending_request()->operation)) {
            owned_.portrait = portrait->identity;
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* pyramid = std::get_if<EventPyramid>(&owned_.events.pending_request()->operation)) {
            owned_.pyramid.object = pyramid->object;
            if (!pyramid->object) {
                owned_.pyramid.spans = {};
                owned_.pyramid.wide_spans = {};
            }
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* light = std::get_if<EventFlashlight>(&owned_.events.pending_request()->operation)) {
            owned_.flashlight.active = true;
            owned_.flashlight.target = light->radius;
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* mosaic = std::get_if<EventScreenMosaic>(&owned_.events.pending_request()->operation)) {
            owned_.player.effects.mosaic_speed = mosaic->speed;
            owned_.player.effects.mosaic_counter = FF6_ROM_VALUE_FIELD_EVENT_MOSAIC_START_0;
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* shake = std::get_if<EventScreenShake>(&owned_.events.pending_request()->operation)) {
            owned_.shake.control = shake->control;
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (std::holds_alternative<EventClearOverlay>(owned_.events.pending_request()->operation)) {
            clear_field_overlay(owned_.player.overlay);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* fade =
                std::get_if<EventScreenFade>(&owned_.events.pending_request()->operation)) {
            // Retain all operand bits when deciding active/direction; only the
            // numerical step is five-bit. Fade-in with rate zero is already idle.
            const unsigned control = fade->rate | (fade->fade_out ? 128U : 0U);
            owned_.transition.fade = {static_cast<std::uint8_t>(fade->fade_out
                                          ? FF6_ROM_VALUE_FIELD_EVENT_FADE_BRIGHTNESS_0
                                          : FF6_ROM_VALUE_FIELD_EVENT_FADE_BRIGHTNESS_1),
                                      static_cast<std::uint8_t>(control & 31U),
                                      control == 0            ? FieldFadeDirection::steady
                                      : (control & 128U) != 0 ? FieldFadeDirection::darker
                                                              : FieldFadeDirection::brighter};
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        // PlayOperaEventSelectFailed stops the song before showing an
        // incorrect lyric. Do not sing the correct words over that branch.
        // Leave the field script in charge of the ensuing effects and retry.
        if (const auto* line = std::get_if<EventDialogue>(&owned_.events.pending_request()->operation);
            assets_.dialogue.recorded_opera && line &&
            (line->message == 1211 || line->message == 1214 || line->message == 1216))
            stop_sound(PlaybackGroup::music);
        if (const auto* adjustment =
                std::get_if<EventMusicAdjustment>(&owned_.events.pending_request()->operation)) {
            if (adjustment->pitch)
                audio_.push_back(MusicPitchRamp{adjustment->duration, adjustment->target});
            else
                audio_.push_back(MusicTempoRamp{adjustment->duration, adjustment->target});
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* stop = std::get_if<EventStopSound>(&owned_.events.pending_request()->operation)) {
            stop_sound(stop->group);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* volume =
                std::get_if<PlaybackVolumeRamp>(&owned_.events.pending_request()->operation)) {
            audio_.push_back(*volume);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* pan =
                std::get_if<EffectPanRamp>(&owned_.events.pending_request()->operation)) {
            audio_.push_back(*pan);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (std::holds_alternative<EventStopScreenFade>(
                owned_.events.pending_request()->operation)) {
            owned_.transition.fade.step = 0;
            owned_.transition.fade.direction = FieldFadeDirection::steady;
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* camera =
                std::get_if<EventCameraLock>(&owned_.events.pending_request()->operation)) {
            // Event 38/39 only changes following eligibility. Retain the current
            // position and rates; the shared action owner governs later movement.
            owned_.actions.camera_locked = camera->locked;
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* song =
                std::get_if<EventPlaySong>(&owned_.events.pending_request()->operation)) {
            require(song->identity < 85, "Event requests a song outside the supported content");
            if (song->update_map_song)
                owned_.map_song = song->identity;
            // F6/10 and F6/11 retain the map's return song. All go through the
            // session's ordinary song selector, which suppresses duplicate loads.
            play_song({song->identity, song->volume, song->alternate, song->suspend_current});
            if (song->fade_in)
                audio_.push_back(PlaybackVolumeRamp{PlaybackGroup::music, *song->fade_in, 255});
            // Keep this request and event visit alive across display/audio work.
            // Actor actions, dialogue reveal and event waits cannot advance here.
            audio_resume_ = phase_;
            phase_ = Phase::audio_wait;
            return false;
        }
        if (const auto* resume =
                std::get_if<EventResumeSong>(&owned_.events.pending_request()->operation)) {
            // C0/B827 selects the previous song at zero, then fades it in.
            owned_.map_song = owned_.songs.previous;
            play_song({owned_.map_song, 0});
            audio_.push_back(PlaybackVolumeRamp{PlaybackGroup::music, resume->fade, 255});
            audio_resume_ = phase_;
            phase_ = Phase::audio_wait;
            return false;
        }
        if (std::holds_alternative<EventContinueSong>(
                owned_.events.pending_request()->operation)) {
            audio_.push_back(MusicCue{});
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* fade =
                std::get_if<EventFadeSong>(&owned_.events.pending_request()->operation)) {
            audio_.push_back(PlaybackVolumeRamp{PlaybackGroup::music, fade->duration, 0});
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* removed =
                std::get_if<EventDeleteObject>(&owned_.events.pending_request()->operation)) {
            // Empty party selectors have no visible object or occupancy to
            // remove. Do not manufacture the original unused dummy-object RAM.
            if (const auto identity = find_field_object_reference(owned_.state, removed->object))
                delete_field_object(owned_.state, owned_.actions.occupancy, *identity);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* hide =
                std::get_if<EventHideObject>(&owned_.events.pending_request()->operation)) {
            if (const auto identity = find_field_object_reference(owned_.state, hide->object))
                hide_field_object(owned_.state, owned_.actions.occupancy, *identity);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (const auto* effect =
                std::get_if<EventGameSoundEffect>(&owned_.events.pending_request()->operation)) {
            audio_.push_back(FieldSoundEffect{effect->identity, 128});
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (std::holds_alternative<EventRandomBranch>(owned_.events.pending_request()->operation)) {
            // C0/B271 shares Rand with actor movement and screen shake.
            // Draw only when accepting the request, never on budget retries.
            owned_.actions.random_index = wrap8(unsigned{owned_.actions.random_index} + 1U);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags, {}, {},
                                           {}, {},
                                           assets_.actions.random[owned_.actions.random_index]);
            continue;
        }
        if (const auto* optimum =
                std::get_if<EventOptimizeEquipment>(&owned_.events.pending_request()->operation)) {
            // C0/B08C calls the same C3/96D2 Optimum entry as the equipment
            // menu, then refreshes field equipment effects. No stock is created.
            auto next = owned_.state;
            save_field_membership(next);
            const auto members = current_menu_party(next.roster);
            require(std::ranges::find(members, optimum->character) != members.end(),
                    "Event Optimum requires a character in the active party");
            optimize_menu_equipment(assets_.menu_items, assets_.party, assets_.equipment,
                                    next.inventory, next.roster.characters[optimum->character]);
            refresh_field_equipment(next, assets_.party, assets_.equipment);
            owned_.state = std::move(next);
            owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
            continue;
        }
        if (consume_field_party_control(owned_) ||
            queue_field_battle_request(owned_, assets_.battles, assets_.battle_background) ||
            owned_.dialogue.consume(assets_.dialogue, owned_.events, flags) ||
            consume_field_map_edit(assets_.map, updates_, owned_.events, flags) ||
            consume_field_party_request(owned_.state, owned_.actions.occupancy, owned_.events) ||
            queue_field_map_request(owned_.state, owned_.transition, owned_.events) ||
            consume_field_request(owned_.state, owned_.events, assets_.party, assets_.equipment,
                                  owned_.advance ? &*owned_.advance : nullptr))
            continue;
        return false;
    }
    return false;
}
void FieldLoop::run_actions(bool startup) {
    auto& field = owned_.state.field;
    auto& context = owned_.actions;
    auto& stride = context.player_stride;
    if (stride.finished()) {
        // Only a continuous departure by the same leader can use the
        // fractional tick from this arrival.
        if (startup || field.update_order[0] != context.stride_actor ||
            field.objects[context.stride_actor].movement.mode != 2) {
            stride = {};
        } else if (field.event_visits & 3U) {
            // A dash can finish between visits to the first group of six.
            // Settle just the returning leader, never the other five actors.
            run_action_pass(FieldActionPass::player_arrival(), false);
        }
    }
    run_action_pass(FieldActionPass(field.event_visits), startup);
    // An idle, blocked or interrupted arrival has no successor.
    if (stride.finished()) stride = {};
    if (stride.duration) advance_player_stride();
}
void FieldLoop::advance_player_stride() {
    auto& context = owned_.actions;
    auto& stride = context.player_stride;
    auto& field = owned_.state.field;
    auto& actor = field.objects[context.stride_actor];
    if (field.update_order[0] != context.stride_actor ||
        (!actor.velocity_x && !actor.velocity_y)) {
        stride = {};
        return;
    }
    // Move the actor and all following layers by the same fraction of
    // this tile. Reuse the departure cell for scroll limits in reverse.
    if (stride.diagonal()) {
        const auto delta = stride.advance_diagonal();
        actor.velocity_x = static_cast<std::int16_t>(stride.dx * delta);
        actor.velocity_y = static_cast<std::int16_t>(stride.dy * delta);
    } else {
        const auto pixels = static_cast<int>(stride.advance());
        const auto velocity = [pixels](int previous) {
            return static_cast<std::int16_t>(((previous > 0) - (previous < 0)) * pixels * 256);
        };
        actor.velocity_x = velocity(actor.velocity_x);
        actor.velocity_y = velocity(actor.velocity_y);
    }
    if (!context.camera_locked) {
        const auto origin = [](std::uint32_t pos, int v) {
            return wrap8((pos + (v < 0 ? 4095U : 0U)) >> 12U);
        };
        update_field_scroll_rate(context.scroll, context.scroll_limits, assets_.map.parallax.multiplier,
            {false, false, {origin(actor.x, actor.velocity_x), origin(actor.y, actor.velocity_y)},
             {actor.velocity_x, actor.velocity_y}, {0, 0}});
    }
}
void FieldLoop::run_action_pass(FieldActionPass pass, bool startup) {
    while (!pass.complete()) {
        const auto result =
            pass.advance(owned_.state, owned_.actions, assets_.map, assets_.actions,
                         {event_running(), false, owned_.transition.pending.has_value()});
        if (result.boundary == FieldActionBoundary::event) {
            pass.consume_event(owned_.state, assets_.actions, owned_.events);
        } else if (result.boundary == FieldActionBoundary::player) {
            auto& field = owned_.state.field;
            const bool manual = !startup && field.update_order[0] == result.object;
            // The action pass already checked user control (C0/76DE).
            // Command 3A can restore walking well before the script returns.
            const bool eight_way = assets_.diagonal && manual &&
                                   selected(field).ride == FieldRide::none;
            auto buttons = eight_way ? walk_buttons(owned_.input.held, walk_stick_)
                                     : owned_.input.held;
            if (eight_way && field_confirm_consumed_)
                buttons &= ~button(Button::a);
            const auto effect = pass.consume_player(
                owned_.state, owned_.actions, owned_.player, assets_.map, assets_.actions,
                assets_.player, owned_.events,
                {buttons, !startup && (owned_.transition.fade.brightness >> 4U) == 15,
                 false, owned_.transition.pending.has_value(), owned_.dialogue.open(),
                 updates_.status(), overlay_view(owned_.actions.scroll).origin,
                 eight_way, assets_.triggers, &assets_.entrances});
            if (eight_way && (effect.talk || effect.treasure))
                field_confirm_consumed_ = true;
            // Latch the speed only on a successful manual departure, after
            // collision, door and scripted-control checks have succeeded.
            const bool free_step = effect.step.kind == FieldStep::Kind::free_diagonal;
            const bool stairs = effect.step.kind == FieldStep::Kind::diagonal;
            if (eight_way && (free_step || stairs || effect.step.kind == FieldStep::Kind::cardinal)) {
                auto& context = owned_.actions;
                const auto& leader = selected(field);
                const bool sprint = !FieldFlagAccess(owned_.state).test(0x1c1);
                const bool dash = assets_.dash && sprint && held(buttons, Button::b);
                // Stairs keep their authored two-axis velocity and straight
                // timing. A diagonal approach can put their arrival between
                // scheduled player visits, even with no Dash installed.
                const bool shoes = stairs ? sprint && (field.equipment_effects & 32U)
                                          : leader.speed == 3;
                const unsigned speed = 1U + unsigned(shoes) + unsigned(dash);
                auto& stride = context.player_stride;
                turn_gap_.reset();
                if (!stairs && stride.finished() && context.stride_actor == *result.object &&
                    stride.diagonal() != free_step && (free_step || speed == 3)) {
                    const int gap = std::max(std::abs(drawn_stride_lag_[0]), std::abs(drawn_stride_lag_[1]));
                    turn_gap_ = static_cast<std::uint8_t>(gap / 256);
                }
                stride = TileStride::manual(speed, free_step, stride.time_error);
                if (free_step) {
                    stride.dx = leader.velocity_x > 0 ? 1 : -1;
                    stride.dy = leader.velocity_y > 0 ? 1 : -1;
                }
                context.stride_actor = *result.object;
                const bool paired = (held(buttons, Button::right) || held(buttons, Button::left)) &&
                                    (held(buttons, Button::up) || held(buttons, Button::down));
                if (stairs) {
                    walk_cycle_.reset();
                } else if (!walk_cycle_ || walk_cycle_->actor != context.stride_actor ||
                           walk_cycle_->facing != leader.facing) {
                    // Follow the normal leading foot even before a sideways
                    // run turns diagonal. PlayMovingAnim continues that clip.
                    const auto position = leader.velocity_x ? leader.x : leader.y;
                    const auto velocity = leader.velocity_x ? leader.velocity_x : leader.velocity_y;
                    const auto parity = ((position - (velocity < 0 ? 1U : 0U)) >> 12U) & 1U;
                    walk_cycle_ = WalkCycle{context.stride_actor, leader.facing,
                                            static_cast<std::uint8_t>(parity * 16U), paired};
                } else if (paired) {
                    walk_cycle_->paired = true;
                }
            } else if (assets_.dash && manual &&
                (effect.step.kind == FieldStep::Kind::cardinal ||
                 effect.step.kind == FieldStep::Kind::diagonal) &&
                !FieldFlagAccess(owned_.state).test(0x1c1)) {
                const bool dash = held(owned_.input.held, Button::b);
                const bool shoes = (field.equipment_effects & 32U) != 0;
                // Ordinary on-schedule walks use the native player path.
                // A walk following a fractional dash can still need a
                // leader-only arrival between regular object-group visits.
                if (dash || shoes || (field.event_visits & 3U)) {
                    auto& stride = owned_.actions.player_stride;
                    stride = assets_.dash.begin_step(dash, shoes, stride.remainder);
                    owned_.actions.stride_actor = *result.object;
                }
            }
            if (effect.door) {
                updates_.request(0, true);
                audio_.push_back(FieldSoundEffect{effect.door->sound_effect});
            }
            if (effect.treasure) {
                if (effect.treasure->update_background)
                    updates_.request(0, true);
                audio_.push_back(FieldSoundEffect{effect.treasure->sound_effect});
            }
            if (effect.close_map_title())
                close_map_title();
        }
    }
}
void FieldLoop::move_objects() {
    const auto tile = owned_.player.local.cells[7];
    const bool ladder = tile.directions != 255 && (tile.directions & 64U) != 0;
    auto& field = owned_.state.field;
    const auto& stride = owned_.actions.player_stride;
    drawn_stride_pose_.reset();
    // Capture both axes before arrival clears velocity, even on stairs or
    // where the camera stops. Only the optional preview uses these offsets.
    if (stride.duration && field.update_order[0] == owned_.actions.stride_actor) {
        const auto& actor = selected(field);
        int lag;
        if (stride.diagonal()) {
            lag = stride.diagonal_preview_lag(turn_gap_.value_or(0));
        } else if (turn_gap_) {
            // A diagonal arrives exactly on the corner. Join the straight
            // 3x cadence at its next endpoint, including a one-axis slide.
            const auto span = static_cast<unsigned>(4096 - 256 * stride.manual_dash_gap());
            lag = 256 * static_cast<int>(stride.distance()) - static_cast<int>(stride.distance(span));
        } else {
            lag = assets_.dash.preview_lag(stride) * 256;
        }
        const auto offset = [&](int velocity, int previous) {
            const int direction = (velocity > 0) - (velocity < 0);
            // Going from 3x to 2x in the same direction can leave two
            // pixels to settle. Recover one per tick to avoid a 4px jump.
            if (!stride.diagonal() && stride.elapsed == 1 &&
                stride.duration == TileStride::tile_pixels / 2 &&
                drawn_.update_order[0] == field.update_order[0] && previous * direction == 512)
                return static_cast<std::int16_t>(direction * 256);
            return static_cast<std::int16_t>(direction * lag);
        };
        drawn_stride_lag_ = {offset(actor.velocity_x, drawn_stride_lag_[0]),
                             offset(actor.velocity_y, drawn_stride_lag_[1])};
    } else {
        drawn_stride_lag_ = {};
        turn_gap_.reset();
    }
    if (walk_cycle_) {
        const auto& actor = selected(field);
        if (!stride.speed || field.update_order[0] != walk_cycle_->actor ||
            actor.facing != walk_cycle_->facing || !actor.walking_animation ||
            actor.ride != FieldRide::none || actor.special_pose || actor.special_graphics || ladder) {
            walk_cycle_.reset();
        } else {
            // Use the ordinary 16-pixel footfall at the selected rate even
            // when the projection onto X is shorter. Sample at mid-tick so
            // a 3x run keeps the 5/6/5 cadence and two passing frames.
            const unsigned distance = walk_cycle_->phase + stride.speed / 2U;
            if (walk_cycle_->paired) {
                const bool passing = stride.speed == 3
                    ? (actor.facing & 1U) && (distance % 16U >= 10)
                    : distance % 16U >= 8;
                const unsigned foot = (distance / 16U) & 1U;
                drawn_stride_pose_ = assets_.objects.sprites.selection.walking.at(
                    actor.facing * 4U + foot * 2U + (passing ? 0U : 1U));
            }
            walk_cycle_->phase = static_cast<std::uint8_t>((walk_cycle_->phase + stride.speed) % 32U);
        }
    }
    // Above 2x, an eight-pixel walk phase can pass between two visits
    // to the same sprite slot. Alternate the leading foot once per tile
    // independently of the slot schedule, as in the fast Advance walk.
    if (!drawn_stride_pose_ && stride.duration &&
        (stride.speed == 3 || stride.duration < TileStride::tile_pixels / 2) &&
        field.update_order[0] == owned_.actions.stride_actor) {
        const auto& actor = selected(field);
        if (actor.walking_animation && actor.ride == FieldRide::none && !actor.special_pose &&
            !actor.special_graphics && (actor.velocity_x || actor.velocity_y)) {
            // Use the tile being crossed for the entire stride, including
            // its arrival tick. Negative travel enters it on the first pixel.
            const auto position = actor.velocity_x ? actor.x : actor.y;
            const auto velocity = actor.velocity_x ? actor.velocity_x : actor.velocity_y;
            const auto parity = ((position - (velocity < 0 ? 1U : 0U)) >> 12U) & 1U;
            const unsigned facing = ladder ? 0U : actor.facing;
            // In profile both extended poses keep the feet apart.
            // Show the SNES passing pose for the last two ticks of each
            // 5/6-tick footfall. Keep the vertical and stair cycles intact.
            const bool passing = actor.velocity_x && (!actor.velocity_y || stride.diagonal()) && !ladder &&
                                 stride.duration - stride.elapsed < 2;
            drawn_stride_pose_ = assets_.objects.sprites.selection.walking.at(
                facing * 4U + parity * 2U + (passing ? 0U : 1U));
        }
    }
    // UpdateObjFrame uses the continuous field clock ($45) for animated
    // NPCs and $46 for stairs. Both advance at field VBlank. ExecEvent's
    // separate $47 only schedules which six poses latch this visit.
    step_field_objects(field, assets_.objects,
                       {owned_.vblank, owned_.vblank, (tile.flags & 192U) != 0, ladder});
    // A diagonal or dash can land between scheduled player visits. Contact,
    // a battle or an event that hides the leader can take over before the
    // next one. Commit the cell now without running any actor early.
    owned_.actions.commit_stride_reservation(field, assets_.map);
    if (drawn_stride_pose_) {
        // Keep the normal slot ready for a stop, even between scheduled visits.
        auto& actor = field.objects[owned_.actions.stride_actor];
        actor.pending_pose = assets_.objects.sprites.selection.standing[ladder ? 0U : actor.facing];
    }
}
void FieldLoop::retain_drawing() {
    drawn_ = owned_.state.field;
    drawn_terrain_ = owned_.actions.player_terrain;
    drawn_overlay_ = owned_.player.overlay;
    drawn_scroll_ = owned_.actions.scroll;
    drawn_camera_locked_ = owned_.actions.camera_locked;
    drawn_vblank_ = owned_.vblank;
}
void FieldLoop::smooth_player_stride() {
    // Called only on the disposable free-movement preview. Stay inside the
    // last accepted step even at a reversal, wall or event boundary.
    const auto& actions = owned_.actions;
    const auto& stride = actions.player_stride;
    if (!stride.duration || drawn_.update_order[0] != actions.stride_actor)
        return;
    auto& actor = drawn_.objects[actions.stride_actor];
    for (unsigned axis = 0; axis < 2; ++axis) {
        const int lag = drawn_stride_lag_[axis];
        if (!lag) continue;
        auto& position = axis == 0 ? actor.x : actor.y;
        position = (position - static_cast<std::uint32_t>(lag)) & 0xffffffU;
        // Only rewind the party component. Keep independent scenery drift,
        // scripted camera movement and the terrain mask's direction intact.
        const int follow = drawn_scroll_.layers[0][axis].follow_rate;
        if (!actions.camera_locked && follow) {
            for (std::size_t i = 0; i < drawn_scroll_.layers.size(); ++i) {
                auto& plane = drawn_scroll_.layers[i][axis];
                const auto prepared = plane.position;
                plane.position -= static_cast<std::uint32_t>(plane.follow_rate * lag / follow);
                // The new edge reuses the trailing edge's slot in the 16x16
                // map window. Keep that slot until this preview crosses too.
                if (plane.position / 4096U != prepared / 4096U)
                    updates_.hold_preview_edge(i, axis);
            }
        }
    }
}
void FieldLoop::finish_startup() {
    if (owned_.fade_in)
        owned_.transition.fade = {
            static_cast<std::uint8_t>(FF6_ROM_VALUE_FIELD_STARTUP_FADE_0),
            static_cast<std::uint8_t>(FF6_ROM_VALUE_FIELD_STARTUP_FADE_0 >> 8U),
            FieldFadeDirection::brighter};
    auto& field = owned_.state.field;
    auto& actor = field.objects[*field.update_order[0]];
    // Scripted movement can cross the top of a scrolling map and return from
    // battle there. UpdateLocalTiles (C0/5044) leaves its central row unmasked,
    // so the original samples unrelated storage beyond BG1's 64 terrain rows.
    // Retain navigation state while such an actor is script-owned; its authored
    // position/graphics continue normally. A player-controlled arrival or later
    // player visit still requires real terrain and refreshes this cache.
    const bool scripted_outside_terrain = actor.movement.mode != 2 &&
                                         wrap8(actor.y >> 12U) >= 64;
    if (!scripted_outside_terrain) {
        owned_.player.local = field_local_tiles(assets_.map, actor.x, actor.y);
        owned_.actions.player_tile = owned_.player.local.cells[7];
        initialize_field_player_terrain(actor, owned_.actions.player_terrain, owned_.player.local,
                                        owned_.travel.saved_level);
        update_field_overlay(owned_.player.overlay, assets_.player.overlay, assets_.player.layouts,
                             assets_.map, actor, owned_.actions.player_terrain, owned_.player.local,
                             overlay_view(owned_.actions.scroll));
    }
    owned_.startup.reset();
    if (owned_.map_presentation_pending) {
        if (const auto song = field_map_song(assets_.map.definition.song,
                                             owned_.state.flags.story[0x1cc], owned_.map_song))
            play_song(*song);
        owned_.travel.run_startup = owned_.travel.keep_dimensions = false;
        owned_.travel.fade_in = true;
        owned_.fade_in = false;
        if (owned_.travel.placement.show_name && !owned_.state.flags.story[0x1ce])
            owned_.dialogue.show_map_title(assets_.dialogue, assets_.map_title);
        owned_.travel.placement.show_name = owned_.dialogue.title_remaining() != 0;
        owned_.map_presentation_pending = false;
    }
    // LoadMap initializes poses for every active object without moving them.
    for (std::size_t i = 0; i < field.update_count; ++i) {
        require(field.update_order[i] && *field.update_order[i] < field.objects.size(),
                "Invalid initial field object order");
        auto& object = field.objects[*field.update_order[i]];
        FieldPoseInput pose;
        pose.facing = static_cast<FieldFacing>(object.facing);
        pose.ride = object.ride;
        pose.walking = object.walking_animation;
        pose.moving_x = object.velocity_x != 0;
        pose.moving_y = object.velocity_y != 0;
        require(object.x <= 0xffffff && object.y <= 0xffffff, "Invalid initial field position");
        pose.x = wrap16(object.x >> 8U);
        pose.y = wrap16(object.y >> 8U);
        pose.vblank_count = owned_.vblank;
        pose.logic_count = owned_.vblank;
        pose.diagonal_tile = (owned_.actions.player_tile.flags & 192U) != 0;
        pose.party_on_ladder = field.update_order[i] == field.update_order[0] &&
                               owned_.actions.player_tile.directions != 255 &&
                               (owned_.actions.player_tile.directions & 64U) != 0;
        pose.special = object.special_pose;
        object.pose = object.pending_pose =
            select_field_pose(assets_.objects.sprites.selection, pose, object.pending_pose);
    }
    for (unsigned phase = 0; phase < 4; ++phase) {
        field.event_visits = static_cast<std::uint8_t>(phase);
        publish_field_objects(field, assets_.objects, publication_);
    }
    retain_drawing();
    phase_ = Phase::frame_begin;
}
void FieldLoop::publish_frame(bool advance_palette, std::optional<std::uint8_t> battle_mosaic) {
    // UpdateMosaic still advances the ambient pulse during WaitVblank.
    // BattleMosaic writes the map strips afterward, including its clear frames.
    const auto pulse_size = advance_field_mosaic(owned_.player.effects);
    const auto mosaic_size = battle_mosaic.value_or(pulse_size);
    if (display_.displaying())
        display_.finish();
    updates_.publish_frame();
    display_.set_committed_map_edits(updates_.visible_edits());
    publish_field_objects(owned_.state.field, assets_.objects, publication_);
    owned_.dialogue.publish();
    display_.commit(advance_field_fade(owned_.transition.fade), updates_.visible());
    published_brightness_=owned_.transition.fade.brightness;
    const auto origins = field_scroll_origins(drawn_scroll_);
    // BattleMosaic resets the scroll clock, independently of object animation.
    const auto phase = battle_mosaic ? transition_clock_++ : owned_.vblank;
    published_scroll_ = assets_.waves.rows(origins, phase, owned_.shake);
    const bool text_only = owned_.dialogue.text_only_visible();
    dialogue_backgrounds_ = text_only;
    const int camera_dx = signed16(wrap16(static_cast<unsigned>(origins[0].x) -
                                         static_cast<unsigned>(published_origins_[0].x)));
    published_origins_ = origins;
    // The next action visit can move the party or hand control to a
    // scripted camera before this frame is presented or used by a menu.
    const auto leader = drawn_.update_order[0];
    // C0/A336 hides the sprite without removing the actor or its position.
    // A hidden leader still identifies the room during a scripted pan.
    if (leader && *leader != FieldObjects::camera && drawn_.objects[*leader].membership.enabled) {
        const auto& actor = drawn_.objects[*leader];
        const FieldOrigin position{int(actor.x >> 8U), int(actor.y >> 8U)};
        published_room_focus_.player_pixels = position;
        // An unbounded field follows seven metatiles behind the leader.
        // Keep the last correction through a hide, lock or detached return.
        // An invisible staging position must not acquire new framing.
        const bool coupled = actor.membership.visible && !drawn_camera_locked_ &&
            !drawn_scroll_.layers[0][0].background_rate &&
            wrap16((actor.x >> 8U) - 7U * 16U) == origins[0].x;
        const bool starting_shot = !published_room_focus_.page_start;
        published_room_focus_.publish(display_.map().definition, drawn_.current_map,
            {origins[0].x-8, origins[0].y+1}, camera_dx, coupled, published_brightness_ == 0);
        if (starting_shot && drawn_camera_locked_ && published_room_focus_.page_start)
            published_room_focus_.page_start->observe_riders(drawn_, *leader);
    } else if (leader == FieldObjects::camera && drawn_camera_locked_ && owned_.ending_bars) {
        // The ending removes the party before loading its stages. The
        // camera then occupies the arrival slot itself (C0/714A). Use
        // its position to identify the room, never to reframe the shot.
        const auto& camera = drawn_.objects[FieldObjects::camera];
        published_room_focus_ = {FieldOrigin{int(camera.x >> 8U), int(camera.y >> 8U)}, std::nullopt};
    } else {
        published_room_focus_ = {};
    }
    if(owned_.state.field.current_map==54&&display_.map().adaptive_castle){
        // This is a snapshot of the actual script/scroll publication, not
        // elapsed-time guesses. The sink keeps its phase after scroll stops.
        // The second wing locks with the committed roof patch, before
        // the pan upward. From then on the roof already belongs to BG1.
        if(field_map_tile(display_.map(),0,32,16)!=0||drawn_scroll_.layers[0][1].background_rate!=0)
            published_castle_phase_=AdaptiveCastlePhase::sinking;
        else if(published_castle_phase_!=AdaptiveCastlePhase::sinking)
            published_castle_phase_=field_map_tile(display_.map(),0,16,19)!=0?
                AdaptiveCastlePhase::right_wing:AdaptiveCastlePhase::left_wing;
    }else published_castle_phase_=AdaptiveCastlePhase::left_wing;
    // Keep fractions with the published tile origins. A later action visit
    // can already have moved the live camera by the time we compose a view.
    for (unsigned axis=0; axis<2; ++axis) {
        for (unsigned layer=0; layer<3; ++layer)
            published_fraction_[layer][axis] =
                static_cast<std::uint8_t>(drawn_scroll_.layers[layer][axis].position & 255U);
    }
    published_flash_ = owned_.flash;
    published_mosaic_ = mosaic_size;
    // Keep the signed displacement until each aperture has made its Classic
    // and expanded contours. The scroll origin itself can wrap at zero.
    const auto relative = [](std::uint32_t position, int origin, int adjustment) {
        return static_cast<std::int16_t>(signed16(wrap16(
            (position >> 8U) - static_cast<unsigned>(origin) + static_cast<unsigned>(adjustment))));
    };
    if (owned_.flashlight.active) {
        const auto& object = owned_.state.field.objects[
            owned_.state.field.update_order[0].value_or(FieldObjects::camera)];
        owned_.flashlight.advance(relative(object.x, origins[0].x, FF6_ROM_VALUE_FIELD_WINDOW_ANCHOR_X_0),
                                  relative(object.y, origins[0].y, -FF6_ROM_VALUE_FIELD_FLASHLIGHT_ANCHOR_Y_0));
    }
    published_window_.active = false;
    if (owned_.flashlight.active)
        published_window_ = {true, owned_.flashlight.spans, owned_.flashlight.wide_spans};
    // FieldMain updates all three producers in order. Only the last active
    // one owns the single aperture, even when two effects overlap.
    if (owned_.pyramid.object) {
        const auto& object = owned_.state.field.objects.at(*owned_.pyramid.object);
        owned_.pyramid.advance(relative(object.x, origins[0].x, FF6_ROM_VALUE_FIELD_WINDOW_ANCHOR_X_0),
                               relative(object.y, origins[0].y, 0), assets_.window_sine);
        published_window_ = {true, owned_.pyramid.spans, owned_.pyramid.wide_spans};
    }
    if (assets_.spotlights)
        published_window_ = owned_.spotlights.advance(owned_.pyramid.phase, assets_.window_sine);
    const bool light = published_window_.active;
    // Text-only bands reveal both underlying backgrounds even when the map
    // normally hides them. Including both guarantees their first two indices.
    auto scene = display_.scene(origins, {text_only || light, text_only || light, light},
                                published_scroll_);
    // LoadMap clears the sprite list. Initial pose/graphics publication does
    // not draw actors; the first ordinary DrawObjSprites produces that list.
    adaptive_object_publication_.reset();
    if (drawing_ready_) {
        const bool fractional = (owned_.actions.player_stride.diagonal() || turn_gap_) &&
                                leader == owned_.actions.stride_actor;
        auto overlay = overlay_view(drawn_scroll_);
        overlay.shake_y = owned_.shake.offsets[3];
        auto masks = make_field_overlay_sprites(
            assets_.player.overlay,
            project_field_overlay(drawn_overlay_, overlay),
            owned_.object_colors, assets_.map.composition.objects.mix);
        scene.objects = make_field_object_layer(drawn_, assets_.objects, publication_,
                                                {{origins[0], origins[1]},
                                                 owned_.shake.offsets[3],
                                                 drawn_terrain_.low_priority,
                                                 owned_.object_colors,
                                                 assets_.map.composition.objects,
                                                 drawn_vblank_, drawn_stride_pose_, 0, 0, {}, fractional},
                                                &masks);
        // Presentation-only expansion has to happen here, not after the next
        // movement/pose/event visit. Keep original publication independent.
        try {
            const auto excluded = adaptive_room_exclusions(masks);
            adaptive_object_publication_ = make_field_object_layer(
                drawn_, assets_.objects, publication_, {{origins[0], origins[1]},
                owned_.shake.offsets[3], drawn_terrain_.low_priority,
                owned_.object_colors, assets_.map.composition.objects,
                drawn_vblank_, drawn_stride_pose_, adaptive_field_sprite_margin,
                (owned_.state.field.current_map>=104&&owned_.state.field.current_map<=107)?128:0,
                excluded, fractional}, &masks);
        } catch (const std::invalid_argument&) {
            // An unresolved offscreen sprite must never stop Classic gameplay.
            // Fall back to the published canonical object list for this frame.
        }
    }
    published_field_timer_=owned_.timers[0].visible_field;
    if (published_field_timer_) {
        draw_field_event_timer(scene, assets_.timer_graphics, owned_.timers[0].remaining,
                               owned_.object_colors[0]);
        if (adaptive_object_publication_) {
            auto timer=scene.objects->sprites.front();
            timer.x+=adaptive_field_sprite_margin;
            adaptive_object_publication_->sprites.insert(adaptive_object_publication_->sprites.begin(),std::move(timer));
        }
    }
    owned_.flash.apply(scene);
    if (adaptive_object_publication_ && owned_.flash.rate)
        for (auto& sprite : adaptive_object_publication_->sprites) sprite.mix = {};
    adaptive_unmasked_field_.reset();
    if(published_window_.active){
        adaptive_unmasked_field_=scene;
        if(mosaic_size!=1)apply_field_mosaic(*adaptive_unmasked_field_,mosaic_size);
    }
    published_window_.apply(scene, assets_.map.definition.window_mode);
    if (mosaic_size != 1)
        apply_field_mosaic(scene, mosaic_size);
    dialogue_underlay_ = std::move(scene);
    compose_dialogue();
    ++frames_;
    advance_game_time(owned_.menu.time, owned_.menu.time_frames);
    owned_.vblank = wrap8(unsigned{owned_.vblank} + 1U);
    if (advance_palette)
        display_.advance_palette();
}
void FieldLoop::compose_dialogue() {
    if (!dialogue_underlay_)
        return;
    if (!owned_.ending_bars && !owned_.dialogue.title_remaining() &&
        std::ranges::none_of(owned_.dialogue.bands(), [](auto phase) { return phase != 0; })) {
        // Both publication and the subsequent event visit can reach this
        // point. Keep one map image until a window actually needs a copy.
        visible_.reset();
        return;
    }
    const bool text_only = owned_.dialogue.text_only_visible();
    if (text_only && !dialogue_backgrounds_) {
        // A text-only message may start after field publication. Materialize
        // hidden backgrounds only when this actual caller needs them, retaining
        // that frame's origins, effects and already published object plane.
        auto backgrounds = display_.scene(published_origins_, {true, true, published_window_.active},
                                          published_scroll_);
        auto flash = published_flash_;
        flash.apply(backgrounds);
        published_window_.apply(backgrounds, assets_.map.definition.window_mode);
        if (published_mosaic_ != 1)
            apply_field_mosaic(backgrounds, published_mosaic_);
        dialogue_underlay_->layers = std::move(backgrounds.layers);
        dialogue_backgrounds_ = true;
    }
    auto scene = *dialogue_underlay_;
    if (owned_.ending_bars)
        compose_field_ending_bars(scene, assets_.dialogue);
    owned_.dialogue.compose(scene, assets_.dialogue, owned_.window_skin, display_.map().colors,
                            text_only ? std::optional{std::array<std::size_t, 2>{0, 1}}
                                      : std::nullopt);
    visible_ = std::move(scene);
}
void FieldLoop::publish_battle_transition(Buttons buttons, std::uint8_t mosaic_size, bool visible) {
    if (phase_ != Phase::stopped || stopped_ != FieldLoopBoundary::battle || !owned_.battle)
        throw std::logic_error("No suspended field battle transition");
    // Keep the live window strips and staged glyph transfers while the
    // main-loop dialogue timer is suspended for the transition.
    auto next = *this;
    next.publish_frame(false, mosaic_size);
    sample_input(next.owned_.input, next.owned_.settings, InputContext::field, buttons, 0);
    next.owned_.palette = next.display_.palette();
    next.owned_.third_phase = next.display_.third_phase();
    if (!visible) {
        RasterScene blank;
        blank.intensity.resize(blank.height);
        next.visible_ = std::move(blank);
    }
    *this = std::move(next);
}
bool FieldLoop::advance_external_timers() {
    bool expired = false;
    for (auto& timer : owned_.timers)
        if (!timer.pause_in_menu_battle) {
            if (timer.remaining)
                --timer.remaining;
            else if (timer.terminate_external)
                expired = true;
        }
    // C0/BB24 refreshes the shared field/battle timer flags on every external
    // update. In particular, a previous timeout must not leak into the next
    // encounter after its timer has been stopped. Keep unrelated story bits.
    auto& flags = owned_.state.battle_variables[8];
    flags = static_cast<std::uint8_t>((flags & 0x9fU) |
        (owned_.timers[0].visible_menu_battle ? 0x40U : 0U) | (expired ? 0x20U : 0U));
    return expired;
}
void FieldLoop::check_timers() {
    if (event_running())
        return;
    // CheckTimer tests the integer pixel's low nibble, not subpixel precision
    // or player-control mode. A busy script postpones dispatch, not countdown.
    if (!aligned(selected(owned_.state.field), false))
        return;
    for (auto& timer : owned_.timers) {
        if (timer.remaining || !timer.event)
            continue;
        // C0/BBF1 tests the leader ($0803), then uses the last object
        // visited by DrawObjSprites ($DA) before this frame's sort.
        // Leave the leader's normal movement and scroll decision intact.
        auto& actor = owned_.state.field.objects[last_field_frame_object(drawn_)];
        owned_.events.begin_object_event(timer.event);
        timer.event = 0;
        actor.saved_movement = actor.movement;
        actor.movement = {4, 0};
        close_map_title();
        return; // Lowest timer slot wins; other expirations remain pending.
    }
}
void FieldLoop::check_trigger() {
    if (owned_.transition.pending || event_running())
        return;
    auto& actor = owned_.state.field.objects[*owned_.state.field.update_order[0]];
    if (!aligned(actor, true) || actor.movement.mode != 2)
        return;
    for (const auto& trigger : assets_.triggers) {
        if (trigger.position != FieldTilePosition{owned_.actions.player_tile_position[0],
                                                  owned_.actions.player_tile_position[1]})
            continue;
        owned_.events.begin_object_event(trigger.event);
        actor.velocity_x = actor.velocity_y = 0;
        actor.move_direction = 0;
        owned_.player.effects.on_trigger = true;
        actor.saved_movement = actor.movement;
        actor.movement = {4, 0};
        const auto& camera = owned_.state.field.objects[FieldObjects::camera];
        update_field_scroll_rate(owned_.actions.scroll, owned_.actions.scroll_limits,
                                 assets_.map.parallax.multiplier,
                                 {owned_.actions.camera_locked,
                                  false,
                                  owned_.actions.player_tile_position,
                                  {0, 0},
                                  {camera.velocity_x, camera.velocity_y}});
        close_map_title();
        return;
    }
}
std::optional<FieldLoopBoundary> FieldLoop::check_handoffs() {
    if (owned_.transition.ready_to_load())
        return FieldLoopBoundary::map_load;
    if (owned_.battle)
        return FieldLoopBoundary::battle;
    if (event_running() || owned_.transition.pending)
        return {};
    const auto& actor = selected(owned_.state.field);
    const auto entrance = check_field_entrances(
        owned_.state.field, owned_.transition, owned_.travel, assets_.entrances,
        {{owned_.actions.player_tile_position[0], owned_.actions.player_tile_position[1]},
         owned_.actions.player_tile.flags,
         owned_.actions.player_terrain.level,
         false,
         owned_.player.effects.entrances_disabled,
         false,
         false,
         assets_.player.idle_event});
    if (entrance.matched())
        owned_.player.effects.on_trigger = true;
    // New ordinary maps rebuild special-NPC graphics counts and scroll bounds.
    // Their scratch writes do not affect this continuing pre-load scene.
    if (owned_.transition.pending)
        return {};
    // Encounter eligibility consumes the successful step once, even when its
    // probability draw does not select a battle.
    if (assets_.random_encounters && owned_.player.effects.encounters_enabled &&
        !owned_.player.effects.on_trigger && !owned_.state.flags.story[0x1cd] &&
        aligned(actor, true))
        (void)check_field_random_battle(owned_, assets_.battles, assets_.battle_background);
    return {};
}
FieldLoopResult FieldLoop::advance(Buttons first, Buttons second, std::size_t budget,
                                   bool audio_ready, bool music_finished,
                                   std::optional<std::uint8_t> music_position) {
    // Public boundaries are transactional, including a malformed event reached
    // after earlier owners have run. Share immutable assets later if profiling
    // establishes that this correctness-first copy is significant.
    auto next = *this;
    next.music_finished_ = music_finished;
    next.music_position_ = music_position;
    const auto result = next.advance_impl(first, second, budget, audio_ready);
    // Room scripts clear pressure plates and reset puzzles as well as
    // setting them. Carry both directions through the next map entry.
    if (next.owned_.advance && next.owned_.advance->requires_adventures) {
        auto& progress = *next.owned_.advance;
        const auto& events = next.owned_.events;
        for (unsigned i = 0; i < progress.den_dragons.size(); ++i)
            progress.den_dragons[i] = events.advance_flag(wrap8(i));
        progress.den_cleared = events.advance_flag(8);
        progress.shrine_cleared = next.owned_.state.flags.story[0x1e5];
        for (unsigned i = 0; i < progress.den_switches.size(); ++i) {
            const auto bit = wrap8(AdvanceProgress::den_flag(i));
            if (bit != 0x5e) progress.den_switches[i] = events.advance_flag(bit);
        }
        // Wagering the sword must not reopen its auction lot.
        if (next.assets_.advance_auction) {
            const auto flags = next.assets_.advance_auction->flags;
            progress.auction_unlocked |= events.advance_flag(flags.unlocked);
            progress.excalipoor_purchased |= events.advance_flag(flags.purchased);
            progress.gilgamesh_defeated |= events.advance_flag(flags.defeated);
        }
    }
    next.owned_.palette = next.display_.palette();
    next.owned_.third_phase = next.display_.third_phase();
    *this = std::move(next);
    return result;
}
bool FieldLoop::check_party_request() {
    if (!owned_.state.flags.story[0x1ce] || owned_.transition.pending ||
        owned_.actions.collision.stage != FieldCollision::Stage::none || event_running() ||
        !aligned(selected(owned_.state.field), true))
        return false;
    // This latch updates only after the eligibility gates. A press edge sampled
    // while walking cannot substitute for the original held-button behavior.
    if (!held(owned_.input.held, Button::y)) {
        owned_.party_switch_ready = true;
        return false;
    }
    return owned_.party_switch_ready;
}
bool FieldLoop::menu_requested() const {
    const auto& actor = selected(owned_.state.field);
    return held(owned_.input.held, Button::x) && !owned_.transition.pending &&
           !owned_.transition.fade.active() &&
           owned_.actions.collision.stage == FieldCollision::Stage::none && !event_running() &&
           actor.move_direction == 0 && aligned(actor, true) && !owned_.state.flags.story[0x1c2];
}
FieldLoopResult FieldLoop::advance_impl(Buttons first, Buttons second, std::size_t budget,
                                        bool audio_ready) {
    require(budget != 0, "Field loop needs a nonzero work budget");
    if (phase_ == Phase::stopped)
        return {stopped_};
    if (phase_ == Phase::audio_wait) {
        require(audio_resume_.has_value(), "Song wait lost its event continuation");
        if (*audio_resume_ == Phase::frame_events) {
            publish_frame(false);
            sample_field_input(first, second);
        }
        // Startup runs with field interrupts disabled. It waits without field
        // publication; the session still services audio using a blank display.
        if (!audio_ready)
            return {FieldLoopBoundary::audio_wait};
        FieldFlagAccess flags(owned_.state);
        owned_.events.complete_request(owned_.events.pending_request()->identity, flags);
        phase_ = *audio_resume_;
        audio_resume_.reset();
    }
    if (phase_ == Phase::frame_begin) {
        if (owned_.transition.ready_to_load()) {
            phase_ = Phase::stopped;
            stopped_ = FieldLoopBoundary::map_load;
            return {stopped_};
        }
        publish_frame();
        // UpdateShake runs once after the main field wait. Extra audio and
        // battle-entry waits display the retained offsets without drawing RNG.
        owned_.shake.advance((owned_.vblank & 1U) != 0, assets_.actions.random,
                             owned_.actions.random_index);
        sample_field_input(first, second);
        const auto& actor = selected(owned_.state.field);
        owned_.actions.player_tile_position = {wrap8(actor.x >> 12U), wrap8(actor.y >> 12U)};
        check_timers();
        check_trigger();
        for (auto& timer : owned_.timers)
            if (timer.remaining)
                --timer.remaining;
        begin_field_event_visit(owned_.state, owned_.transition.pending.has_value());
        phase_ = Phase::frame_events;
    } else if (phase_ == Phase::startup_begin) {
        begin_field_event_visit(owned_.state, owned_.transition.pending.has_value());
        phase_ = Phase::startup_events;
    }
    if (phase_ == Phase::startup_events || phase_ == Phase::startup_extra ||
        phase_ == Phase::frame_events) {
        if (!run_events(budget)) {
            if (phase_ == Phase::audio_wait)
                return {FieldLoopBoundary::audio_wait};
            return {owned_.events.pending_request() ? FieldLoopBoundary::event_request
                                                    : FieldLoopBoundary::budget};
        }
        if (phase_ == Phase::startup_extra) {
            finish_startup();
            return {FieldLoopBoundary::startup_visit};
        }
        if (phase_ == Phase::startup_events) {
            if (owned_.state.flags.story[0x1cf]) {
                run_actions(true);
                move_objects();
                updates_.prepare(assets_.map, field_map_centers(owned_.actions.scroll));
                updates_.publish();
                phase_ = Phase::startup_begin;
            } else if (owned_.events.returning_to(assets_.player.idle_event)) {
                begin_field_event_visit(owned_.state, owned_.transition.pending.has_value());
                phase_ = Phase::startup_extra;
                return budget == 0 ? FieldLoopResult{FieldLoopBoundary::budget}
                                   : advance_impl(first, second, budget, audio_ready);
            } else {
                finish_startup();
            }
            return {FieldLoopBoundary::startup_visit};
        }
        phase_ = Phase::after_events;
    }
    if (const auto handoff = check_handoffs()) {
        phase_ = Phase::stopped;
        stopped_ = *handoff;
        return {*handoff};
    }
    display_.refresh_text_color(owned_.font_color);
    FieldDialogueValues substitutions;
    for (std::size_t i = 0; i < substitutions.names.size(); ++i)
        substitutions.names[i] = assets_.actor_names(owned_.state.roster.characters[i]);
    substitutions.gil = owned_.player.treasure.message_gil;
    substitutions.item = owned_.player.treasure.message_item;
    const auto map = owned_.state.field.current_map;
    substitutions.in_advance_den =
        map >= advance_den_treasure_first_map && map <= advance_den_treasure_last_map;
    substitutions.spell = owned_.message_spell;
    owned_.dialogue.advance(assets_.dialogue, substitutions, owned_.input.held, music_position_);
    // UpdateDlgWindow changes live window bands after ExecEvent. Freezing them
    // with the preceding sprite/glyph publication delayed opening by a frame.
    compose_dialogue();
    if (owned_.dialogue.title_remaining() == 0)
        owned_.travel.placement.show_name = false;
    run_actions(false);
    updates_.notify_scroll(advance_field_scroll(owned_.actions.scroll));
    move_objects();
    updates_.prepare(assets_.map, field_map_centers(owned_.actions.scroll));
    updates_.prepare_scroll(assets_.map, owned_.actions.scroll);
    // DrawOverlaySprites (C0/CC95) uses the moving rate to align a positive
    // scroll at the tile boundary. Capture it before settling the camera.
    latch_field_object_poses(owned_.state.field);
    retain_drawing();
    drawing_ready_ = true;
    // A timer or contact can take the next player visit. Retire the last
    // step's camera velocity after preparing its scroll edges, even if the
    // normal stop command never runs. Scripted and background rates persist.
    if (owned_.actions.player_stride.finished() && !owned_.actions.camera_locked) {
        for (auto& layer : owned_.actions.scroll.layers)
            for (auto& axis : layer)
                axis.follow_rate = 0;
    }
    // C0/013A checks Y before CheckMenu at C0/0173. Once accepted,
    // ChangeParty starts a map load, which prevents X on this visit.
    if (check_party_request()) {
        phase_ = Phase::stopped;
        stopped_ = FieldLoopBoundary::party_switch;
        return {stopped_};
    }
    if (activate_field_contact(owned_.state, owned_.actions, owned_.events, assets_.actions.poses,
                               assets_.player.idle_event))
        close_map_title();
    if (menu_requested()) {
        phase_ = Phase::stopped;
        stopped_ = FieldLoopBoundary::menu;
        return {stopped_};
    }
    phase_ = Phase::frame_begin;
    return {FieldLoopBoundary::frame};
}
void FieldLoop::play_song(SongLoad song) {
    owned_.songs.select(song.identity);
    audio_.push_back(song);
}
void FieldLoop::stop_sound(PlaybackGroup group) {
    if (group != PlaybackGroup::effects) owned_.songs.select(std::nullopt);
    audio_.push_back(StopPlayback{group});
}
std::vector<FieldAudioCommand> FieldLoop::take_audio() {
    auto result = std::move(audio_);
    audio_.clear();
    return result;
}
void FieldLoop::complete_cutscene(std::uint64_t identity, EventCutscene expected, bool skipped) {
    const auto& request = owned_.events.pending_request();
    require(request && request->identity == identity &&
                (phase_ == Phase::frame_events || phase_ == Phase::startup_events ||
                 phase_ == Phase::startup_extra),
            "No retained cutscene event to resume");
    const auto* operation = std::get_if<EventRunCutscene>(&request->operation);
    require(operation && operation->scene == expected,
            "Cutscene completion does not own this event request");
    // PushDP/PopDP preserve the field visit and its input/timing/RNG owners.
    // Only the cutscene result and event continuation change here.
    FieldFlagAccess flags(owned_.state);
    owned_.events.complete_request(identity, flags, skipped);
}
void FieldLoop::close_map_title() {
    close_title_ = true;
    owned_.dialogue.close_map_title();
    owned_.travel.placement.show_name = false;
}
bool FieldLoop::take_close_map_title() {
    const bool result = close_title_;
    close_title_ = false;
    return result;
}
} // namespace ff6
