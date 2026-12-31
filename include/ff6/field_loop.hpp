#pragma once
#include "ff6/field_adaptive.hpp"
#include "ff6/advance_auction.hpp"
#include "ff6/advance_events.hpp"
#include "ff6/actor_names.hpp"
#include "ff6/advance_progress.hpp"
#include "ff6/battle_commands.hpp"
#include "ff6/driver_loading.hpp"
#include "ff6/field_battle.hpp"
#include "ff6/event_timer.hpp"
#include "ff6/field_contact.hpp"
#include "ff6/field_dialogue.hpp"
#include "ff6/field_display.hpp"
#include "ff6/field_entrances.hpp"
#include "ff6/field_map_startup.hpp"
#include "ff6/field_map_transition.hpp"
#include "ff6/field_map_updates.hpp"
#include "ff6/field_object_view.hpp"
#include "ff6/field_player.hpp"
#include "ff6/game_menu_state.hpp"
#include "ff6/menu_items.hpp"
#include "ff6/music_player.hpp"
#include "ff6/original_sram.hpp"
#include "ff6/world_map.hpp"

namespace ff6 {
struct FieldLoopAssets {
    FieldMap map;
    FieldAnimationAssets animation;
    FieldObjectViewAssets objects;
    FieldActionData actions;
    FieldPlayerData player;
    PartyData party;
    EquipmentData equipment;
    MenuItemData menu_items;
    FieldDialogueAssets dialogue;
    FieldBattleData battles;
    EventTimerGraphics timer_graphics;
    std::array<std::uint8_t, 256> window_sine{};
    std::vector<FieldTileEvent> triggers;
    FieldEntrances entrances;
    std::uint8_t map_title = 0;
    std::uint8_t battle_background = 0;
    bool random_encounters = false;
    std::uint8_t menu_permissions = 0;
    ActorNames actor_names{};
    PixelDash dash{};
    bool diagonal = false;
    std::vector<AdvanceEvents::Award> advance_awards;
    std::optional<AdvanceAuction> advance_auction;
    FieldScrollWaves waves{};
    bool spotlights = false;
};
FieldLoopAssets load_field_loop_assets(const ContentPack& pack, std::uint16_t map,
                                       const FieldMap* previous_display = nullptr);
// A zero default retains music; the story override explicitly requests even
// retained song zero. The existing native player owns duplicate-song handling.
std::optional<SongLoad> field_map_song(std::uint8_t map_song, bool override_song,
                                       std::uint8_t& retained_song);

// C5/04FA and C5/05C7 retain the last displaced song for field F3.
// This is transient command history, independent of both the map default
// and the driver's optional paused playback position.
struct SongHistory {
    std::optional<std::uint8_t> current;
    std::uint8_t previous = 0;

    void select(std::optional<std::uint8_t> next) {
        if (current == next) return;
        if (current) previous = *current;
        current = next;
    }
};

struct FieldMenuMemory {
    // Palette identities, not the shifted attribute bits stored in original SRAM.
    std::array<std::uint8_t, 16> character_palettes{};
    FieldTilePosition scroll, party;
    std::uint8_t leader = 0, facing = 0;
    bool operator==(const FieldMenuMemory&) const = default;
};
struct FieldEventTimer {
    std::uint16_t remaining = 0;
    std::uint32_t event = 0; // Zero is disarmed; expiration clears only this owner.
    bool pause_in_menu_battle = false;
    bool visible_field = false, visible_menu_battle = false, terminate_external = false;
    bool operator==(const FieldEventTimer&) const = default;
};
// Explicit already-loaded entry, not a new-game initializer or a saved RAM image.
// Caller completes placement, equipment, actor/animation initialization and
// occupancy/colors, retaining the old player cache for startup.
struct FieldLoopSeed {
    explicit FieldLoopSeed(FieldEventRunner runner) : events(std::move(runner)) {}
    FieldState state{};
    std::optional<WorldState> world;
    std::optional<FieldTilePosition> parked_airship;
    std::optional<WorldFlightResume> airship_resume;
    bool world_minimap = true;
    FieldActionContext actions{};
    FieldPlayerContext player{};
    FieldEventRunner events;
    // Persistent countdowns/callbacks: C3/PushTimers and PopTimers retain all
    // four across save/load. Native schemas before 10 had no timer records.
    std::array<FieldEventTimer, 4> timers{};
    FieldMapTransition transition;
    FieldEntranceMemory travel;
    InputState input;
    InputSettings settings;
    GameMenuState menu;
    FieldMenuMemory menu_return;
    FieldBattleRandom battle_random;
    std::uint16_t encounter_counter = 0;
    // Persistent conditional-formation switches. Cold new-game setup clears
    // them; event mutation and saved restoration remain explicit pending work.
    std::bitset<16> battle_conditions;
    BattleCommandRules battle_command_rules;
    std::uint16_t saved_doom_gaze_hp = 0;
    std::optional<FieldBattleRequest> battle;
    std::optional<ColosseumSelection> colosseum; // Runtime event-menu selection; never serialized.
    // A selected random encounter belongs to its field event until command 4E.
    // It must not interrupt the party regrouping by entering battle immediately.
    std::optional<FieldBattleRequest> selected_encounter;
    FieldPaletteState palette{};
    FieldShake shake;
    FieldColorEffect flash;
    FieldFlashlight flashlight;
    FieldPyramid pyramid;
    FieldSpotlights spotlights;
    // E7 selects a portrait; map entry owns its publication. Fade bars are
    // likewise latched by LoadMap, not toggled by subsequent flag writes.
    std::uint8_t portrait = 0;
    bool ending_bars = false;
    std::array<std::array<Rgb555, 16>, 8> object_colors{}, object_base_colors{};
    Rgb555 font_color = 0x7fff;
    // User colors are separate from the map's animated palettes. Absent uses
    // the extracted default for window_skin when preparing a destination.
    std::optional<WindowPalettes> window_colors;
    FieldDialogue dialogue;
    std::uint8_t window_skin = 0, message_spell = 0;
    std::uint8_t map_song = 0;
    SongHistory songs;
    std::uint8_t vblank = 0;
    bool third_phase = false;
    // LoadMap starts the arrival fade only after releasing startup control.
    bool fade_in = false;
    bool party_switch_ready = false;
    std::array<std::uint8_t, 4> party_levels{1, 1, 1, 1};
    // Absent means InitZLevel and initial object publication are already due.
    std::optional<std::uint32_t> startup;
    // A real destination finishes music/title after startup. Earlier prepared
    // development fixtures explicitly omit these entry operations.
    bool map_presentation_pending = false;
    // Absent for unmodified gameplay. Lives with the party across scene loads.
    std::optional<AdvanceProgress> advance;
};
enum class FieldLoopBoundary {
    startup_visit,
    frame,
    audio_wait,
    budget,
    event_request,
    map_load,
    encounter,
    battle,
    menu,
    party_switch
};
struct FieldLoopResult {
    FieldLoopBoundary boundary;
    bool operator==(const FieldLoopResult&) const = default;
};
struct FieldSoundEffect {
    std::uint8_t effect, pan = 128;
    bool operator==(const FieldSoundEffect&) const = default;
};
using FieldAudioCommand =
    std::variant<SongLoad, FieldSoundEffect, PlaybackVolumeRamp, EffectPanRamp, MusicTempoRamp,
                 MusicPitchRamp, MusicCue, StopPlayback>;
// A retained ordinary field scene with an explicit one-logic-visit-per-display
// profile. A song wait permits display work while retaining the event visit;
// audio_ready comes from the native player's rendered command completion.
// Blank startup has no field display clock. Missing owners stay pending.
class FieldLoop {
  public:
    FieldLoop(FieldLoopAssets assets, FieldLoopSeed seed);
    FieldLoopResult advance(Buttons first = 0, Buttons second = 0,
                            std::size_t command_budget = 1024, bool audio_ready = false,
                            bool music_finished = false,
                            std::optional<std::uint8_t> music_position = std::nullopt);
    // Valid only at the map-load boundary. All decoding/initialization succeeds
    // before returning a replacement; failure leaves this scene and plan intact.
    FieldLoop load_destination(const ContentPack& pack) const;
    const FieldLoopSeed& state() const {
        return owned_;
    }
    const FieldMap& map() const {
        return assets_.map;
    }
    const FieldMapUpdates& updates() const {
        return updates_;
    }
    const FieldMapTransition& transition() const {
        return owned_.transition;
    }
    const std::optional<RasterScene>& visible() const {
        return visible_ ? visible_ : dialogue_underlay_;
    }
    std::optional<RasterScene> adaptive_scene(const RasterScene& canonical, std::uint16_t width,
                                              std::uint16_t height=224, bool smooth=false) const;
    std::optional<RasterScene> adaptive_tall_scene(const RasterScene& canonical, std::uint16_t height,
                                                   bool smooth=false) const;
    bool smooth_parallax(RasterScene& scene) const;
    FieldOrigin published_field_origin() const { return published_origins_[0]; }
    std::uint8_t published_field_brightness() const { return published_brightness_; }
    std::uint64_t frames() const {
        return frames_;
    }
    // Preserve event/startup order across effects and map-song selection.
    std::vector<FieldAudioCommand> take_audio();
    // Presentation intent retained until the caller consumes it.
    bool take_close_map_title();
    // Menu/battle pictures decrement eligible counters, but only the field
    // loop can dispatch an expired event after current script/movement ends.
    // Returns the shared battle-expiry signal sampled before decrement.
    bool advance_external_timers();

  private:
    friend class FieldSession;
    Buttons walk_stick_ = 0;
    bool field_confirm_consumed_ = false;
    void sample_field_input(Buttons first, Buttons second);
    void check_timers();
    void play_song(SongLoad song);
    void stop_sound(PlaybackGroup group);
    void complete_cutscene(std::uint64_t identity, EventCutscene expected, bool skipped);
    bool complete_load_without_save(OriginalSram& storage);
    void publish_battle_transition(Buttons buttons, std::uint8_t mosaic_size, bool visible);
    enum class Phase {
        startup_begin,
        startup_events,
        startup_extra,
        frame_begin,
        frame_events,
        audio_wait,
        after_events,
        stopped
    };
    FieldLoopAssets assets_;
    FieldLoopSeed owned_;
    FieldMapUpdates updates_;
    FieldDisplay display_;
    FieldSpritePublication publication_;
    // DrawObjSprites precedes contact activation. The next display must not
    // render the newly selected party/facing with the previous draw positions.
    FieldObjects drawn_;
    FieldPlayerTerrain drawn_terrain_;
    FieldOverlayState drawn_overlay_;
    FieldScroll drawn_scroll_;
    bool drawn_camera_locked_ = false;
    std::uint8_t drawn_vblank_ = 0;
    // A diagonal takes longer than one straight footfall. Keep the
    // visual phase independent of tile timing and of preview rendering.
    struct WalkCycle {
        std::uint8_t actor, facing, phase;
        bool paired;
    };
    std::optional<WalkCycle> walk_cycle_;
    std::optional<std::uint8_t> drawn_stride_pose_;
    // Display only. A change between free diagonal and straight travel
    // carries the previous endpoint's gap (pixels) into the new stride.
    std::optional<std::uint8_t> turn_gap_;
    std::array<std::int16_t, 2> drawn_stride_lag_{}; // Signed 8.8 preview offsets.
    // A separate composition is only needed for a window, bars or forced blank.
    std::optional<RasterScene> visible_;
    // Published field pixels are retained independently of the live dialogue
    // window. Opening/closing bands can change in the current field visit;
    // glyph transfers and actor drawing retain their existing publication.
    std::optional<RasterScene> dialogue_underlay_;
    // Expanded object list at the same publication boundary as the canonical
    // field. Drawn poses/scroll mutate during the following event visit.
    std::optional<SpriteLayer> adaptive_object_publication_;
    std::optional<RasterScene> adaptive_unmasked_field_;
    bool published_field_timer_=false;
    std::array<FieldOrigin, 3> published_origins_{};
    AdaptiveRoomFocus published_room_focus_;
    AdaptiveFieldViewport published_field_viewport(std::uint16_t width) const;
    FieldObjectMask adaptive_room_exclusions(FieldOverlaySprites& terrain) const;
    AdaptiveCastlePhase published_castle_phase_=AdaptiveCastlePhase::left_wing;
    using LayerPhase = std::array<std::uint8_t, 2>;
    using LayerPhases = std::array<LayerPhase, 3>;
    LayerPhases published_fraction_{};
    bool can_smooth_parallax(const RasterScene& scene) const;
    bool smooth_parallax(RasterScene& scene, const LayerPhases& phases) const;
    FieldRowScroll published_scroll_{};
    std::uint8_t transition_clock_ = 0;
    FieldColorEffect published_flash_;
    FieldWindowMask published_window_;
    std::uint8_t published_mosaic_ = 1, published_brightness_ = 0;
    bool dialogue_backgrounds_ = false;
    std::vector<FieldAudioCommand> audio_;
    bool close_title_ = false, drawing_ready_ = false;
    Phase phase_ = Phase::frame_begin;
    std::optional<Phase> audio_resume_;
    FieldLoopBoundary stopped_ = FieldLoopBoundary::frame;
    std::uint64_t frames_ = 0;
    bool music_finished_ = false;
    std::optional<std::uint8_t> music_position_;
    bool event_running() const;
    FieldLoopResult advance_impl(Buttons first, Buttons second, std::size_t command_budget,
                                 bool audio_ready);
    bool run_events(std::size_t& budget);
    void run_actions(bool startup);
    void run_action_pass(FieldActionPass pass, bool startup);
    void advance_player_stride();
    void move_objects();
    void finish_startup();
    void retain_drawing();
    void smooth_player_stride();
    void publish_frame(bool advance_palette = true,
                       std::optional<std::uint8_t> battle_mosaic = std::nullopt);
    void compose_dialogue();
    void check_trigger();
    void close_map_title();
    bool check_party_request();
    bool menu_requested() const;
    std::optional<FieldLoopBoundary> check_handoffs();
};
} // namespace ff6
