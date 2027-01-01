#pragma once
#include "ff6/battle_entrance.hpp"
#include "ff6/advance_encounters.hpp"
#include "ff6/battle_formation.hpp"
#include "ff6/battle_menu_session.hpp"
#include "ff6/battle_party.hpp"
#include "ff6/battle_state.hpp"
#include "ff6/battle_submission.hpp"
#include "ff6/field_map_entry.hpp"
#include "ff6/field_menu.hpp"
#include "ff6/music_player.hpp"
#include "ff6/mine_cart.hpp"
#include "ff6/floating_continent.hpp"
#include "ff6/world_ruin.hpp"
#include "ff6/ending_book.hpp"
#include "ff6/ending_characters.hpp"
#include "ff6/ending_flight.hpp"
#include "ff6/ending_finale.hpp"
#include "ff6/name_menu.hpp"
#include "ff6/opening_presentation.hpp"
#include "ff6/save_menu.hpp"
#include "ff6/shop.hpp"
#include "ff6/colosseum_menu.hpp"
#include "ff6/party_selection.hpp"
#include "ff6/final_order.hpp"
#include "ff6/title_presentation.hpp"

namespace ff6 {
// Current ordinary-field profile: display/audio at 60 Hz. This is explicit
// development pacing, not a claim to recover original interrupt/slowdown timing.
inline constexpr unsigned field_session_rate = 60;
inline constexpr unsigned field_session_samples = music_sample_rate / field_session_rate;
static_assert(music_sample_rate % field_session_rate == 0);
struct FieldSessionTick {
    bool complete = false, input_sampled = false;
    std::vector<MusicPlayerCommand> audio;
};
// Host-independent continuation and scene replacement. A completed display tick
// owns one field_session_samples audio interval. Song waits retain the event
// visit while display/audio progress. Work-budget continuations never tick.
class FieldSession {
  public:
    explicit FieldSession(FieldLoop scene, OriginalSram storage = {})
        : scene_(std::move(scene)), storage_(std::move(storage)) {}
    // Explicit development replay profile; ordinary F7 always runs live combat.
    void use_single_action_study() { single_action_study_ = true; }
    void set_save_folder(std::filesystem::path folder, std::optional<unsigned> loaded_slot = {}) {
        if (loaded_slot && *loaded_slot >= 3)
            throw std::invalid_argument("Invalid loaded save slot");
        const auto& advance = scene_.state().advance;
        save_store_.emplace(std::move(folder), advance ? SaveBank::advance : SaveBank::vanilla,
                            advance && advance->requires_adventures);
        restart_.reset();
        if (loaded_slot) {
            auto slot = save_store_->read().at(*loaded_slot);
            if (slot.game) restart_.emplace(*loaded_slot, std::move(*slot.game));
        }
    }
    std::uint64_t game_over_restarts() const {
        return game_over_restarts_;
    }
    const std::optional<SaveMenu>& save_menu() const {
        return save_menu_;
    }
    // The victory snapshot survives the ending and the menu fade. A successful
    // save or explicit Skip settles the decision at the start of that fade.
    bool clear_save_pending() const {
        return pending_clear_ && !(save_menu_ && save_menu_->clearing() &&
            (save_menu_->phase() == SaveMenuPhase::leaving ||
             save_menu_->phase() == SaveMenuPhase::complete));
    }
    FieldSessionTick advance(const ContentPack& pack, Buttons buttons, std::size_t budget = 1024,
                             bool audio_ready = false, Buttons second = 0,
                             bool music_finished = false,
                             std::optional<std::uint8_t> music_position = std::nullopt,
                             std::string_view name_keyboard = {});
    const std::optional<WorldState>& world() const { return scene_.state().world; }
    std::optional<std::uint8_t> pending_airship_song() const;
    const std::optional<FieldMapLoadPlan>& pending_map() const {
        return world_exit_ ? world_exit_ : scene_.transition().pending;
    }
    bool world_transition_pending() const { return world_exit_.has_value() || world_script_.has_value(); }
    const WorldAssets* world_assets() const { return world_assets_ ? &*world_assets_ : nullptr; }
    const FieldLoop& scene() const {
        return scene_;
    }
    // The Classic view of the last publication. World and terrain cinematic
    // views (including credits) are rasterized on first use or HD fallback.
    const std::optional<CanonicalFrame>& visible() const;
    // Read-only reconstruction of the last published picture, never a game tick.
    std::optional<CanonicalFrame> adaptive_picture(std::uint16_t width, bool improved_smoothness = true, unsigned world_resolution=1) const;
    std::optional<CanonicalFrame> adaptive_picture(std::uint16_t width,bool improved_smoothness,unsigned world_resolution,std::uint16_t height) const;
    // Present already-prepared field motion one publication earlier. Never
    // advance the live session or predict a new input/event visit.
    std::optional<CanonicalFrame> responsive_field_picture(std::uint16_t width, std::uint16_t height=224) const;
    std::optional<CanonicalFrame> responsive_battle_picture(std::uint16_t width, std::uint16_t height=224) const;
    struct MenuOverlay {
        CanonicalFrame picture;
        std::vector<std::uint8_t> opacity;
    };
    // Presentation observers only; native menu logic and timers remain unchanged.
    std::optional<MenuOverlay> field_menu_overlay(std::uint16_t width) const;
    // Own the request tick's scene so a later window resize can render it
    // without borrowing the live world, its water clock or its assets.
    struct WorldView {
        RasterScene scene;
        unsigned resolution, terrain_count;
        CanonicalFrame render() const;
    };
    std::optional<WorldView> menu_resize_world(bool smooth,unsigned resolution) const;
    // Keep a split field visit on the same input sample as the digital pad.
    void exploration_stick(Buttons value) {
        if (!pending_tick_) scene_.walk_stick_ = value;
    }
    // The enhanced menu may use a shorter UI fade, without changing exploration
    // movement, map loading, authored fades, or simulation tick frequency.
    void quick_field_menu_fade(bool value) { quick_menu_fade_=value; }
    // Render the actual returning publication at full brightness, bypassing
    // only its global menu-return dimming. Never edit the published scene.
    std::optional<CanonicalFrame> menu_return_picture(std::uint16_t width,bool smooth,unsigned resolution) const;
    std::optional<CanonicalFrame> menu_return_picture(std::uint16_t width,bool smooth,unsigned resolution,std::uint16_t height) const;
    std::uint8_t field_menu_fade() const { return menu_fade_; }
    bool field_menu_normal_return() const { return menu_normal_return_; }
    bool exploration_picture() const;
    // Middle row of the published scene, zero outside exploration.
    std::uint8_t exploration_brightness() const;
    int exploration_anchor(std::uint16_t width) const;
    std::uint64_t ticks() const {
        return ticks_;
    }
    std::uint64_t maps_loaded() const {
        return maps_loaded_;
    }
    bool stopped() const {
        return stopped_;
    }
    const std::string& notice() const {
        return notice_;
    }
    FieldLoopBoundary boundary() const {
        return boundary_;
    }
    const std::optional<TitlePresentation>& title() const {
        return title_;
    }
    std::optional<bool> last_title_skipped() const {
        return last_title_skipped_;
    }
    const std::optional<OpeningPresentation>& credits() const {
        return credits_;
    }
    const std::optional<MineCartRide>& mine_cart() const { return mine_cart_; }
    const std::optional<FloatingContinentRise>& continent_rise() const { return continent_rise_; }
    const std::optional<NameMenu>& name_menu() const { return name_menu_; }
    const std::optional<FinalOrderMenu>& final_order_menu() const { return final_order_menu_; }
    const std::optional<TheEnd>& the_end() const { return the_end_; }
    const std::optional<PartySelectionMenu>& party_menu() const { return party_menu_; }
    const std::optional<ColosseumMenu>& colosseum_menu() const { return colosseum_menu_; }
    const std::optional<ShopMenu>& shop_menu() const {
        return shop_menu_;
    }
    const std::optional<FieldMenu>& field_menu() const {
        return field_menu_;
    }
    std::optional<bool> last_credits_skipped() const {
        return last_credits_skipped_;
    }
    const OriginalSram& original_sram() const {
        return storage_;
    }
    std::uint64_t new_game_entries() const {
        return new_game_entries_;
    }
    const std::optional<FieldBattleTransition>& battle_transition() const {
        return battle_transition_;
    }
    const std::optional<FieldBattleEntry>& battle_entry() const {
        return battle_entry_;
    }
    const std::optional<BattleFormationEntry>& battle_formation() const {
        return battle_formation_;
    }
    const std::optional<BattleParty>& battle_party() const {
        return battle_party_;
    }
    const BattleCharacters* battle_characters() const {
        return battle_preparation_ ? &battle_preparation_->characters : nullptr;
    }
    const std::optional<BattlePreparation>& battle_preparation() const {
        return battle_preparation_;
    }
    // Entry snapshots are immutable evidence; battle_state owns subsequent changes.
    const std::optional<BattleStatusState>& battle_status() const {
        return battle_status_;
    }
    const std::optional<BattleEntrance>& battle_entrance() const {
        return battle_entrance_;
    }
    const std::optional<BattleMenuPreview>& battle_menus() const {
        return battle_menus_;
    }
    const std::optional<BattleState>& battle_state() const {
        return battle_state_;
    }

  private:
    FieldSessionTick advance_tick(const ContentPack& pack, Buttons buttons, std::size_t budget,
                                  bool audio_ready, Buttons second, bool music_finished,
                                  std::optional<std::uint8_t> music_position,
                                  std::string_view name_keyboard);
    bool fractional_field_fade(bool smooth) const;
    FieldLoop scene_;
    std::optional<WorldAssets> world_assets_;
    std::optional<AdvanceEvents> advance_events_;
    std::optional<AdvanceEncounter> advance_encounter_;
    void begin_advance_scene(const AdvanceSceneEntry& encounter);
    std::uint8_t world_brightness_ = 0, world_battle_zoom_ = 0;
    // Only the water renderer observes this; gameplay/song clock and saves
    // retain the original native reload behavior.
    std::uint16_t world_water_phase_offset_ = 0;
    DoomGazeLocations doom_gaze_locations_{};
    bool doom_gaze_encounter_ = false;
    std::optional<FieldMapLoadPlan> world_exit_;
    WorldExitFade world_exit_fade_ = WorldExitFade::event;
    void queue_world_exit(FieldMapLoadPlan plan, WorldExitFade fade);
    void advance_world_exit(const ContentPack& pack);
    std::optional<WorldScriptState> world_script_;
    void enter_world(const ContentPack& pack, const FieldMapLoadPlan& plan);
    FieldSessionTick advance_world(const ContentPack& pack, Buttons buttons);
    void reload_world(const ContentPack& pack);
    void begin_world_event(const ContentPack& pack, FieldEventRunner& events, std::uint32_t entry);
    RasterScene world_scene() const;
    void clear_battle();
    OriginalSram storage_;
    std::uint64_t new_game_entries_ = 0;
    mutable std::optional<CanonicalFrame> cached_visible_;
    enum class PictureKind { classic, field, world, battle, menu, title, opening, terrain_cinematic, cast_cinematic, book, end, cinematic };
    PictureKind picture_kind_ = PictureKind::classic;
    std::uint64_t published_field_frame_ = 0;
    std::optional<RasterScene> published_picture_;
    struct PublishedWorld {
        WorldState state;
        WorldPresentation presentation;
        std::uint8_t graphics, palette, brightness;
        std::uint16_t camera_scale = 0x9000;
        bool hide_objects=false;
        bool free_motion=false;
    };
    std::optional<PublishedWorld> published_world_;
    WorldView published_world_view(std::uint16_t width, std::uint16_t height,
        bool smooth, unsigned resolution, std::uint8_t brightness) const;
    void publish_picture(RasterScene image, PictureKind kind = PictureKind::classic);
    void publish_world_picture(std::optional<std::uint8_t> brightness_override=std::nullopt);
    std::uint64_t observed_frames_ = 0, ticks_ = 0, maps_loaded_ = 1;
    Buttons sampled_ = 0, sampled_second_ = 0;
    bool pending_tick_ = false, loading_ = false, stopped_ = false;
    FieldLoopBoundary boundary_ = FieldLoopBoundary::startup_visit;
    std::string notice_;
    std::optional<TitlePresentation> title_;
    std::optional<OpeningPresentation> credits_;
    std::optional<MineCartRide> mine_cart_;
    std::optional<FloatingContinentRise> continent_rise_;
    std::optional<WorldRuin> world_ruin_;
    std::optional<EndingBook> ending_book_;
    std::optional<EndingCharacters> ending_characters_;
    std::optional<EndingFlight> ending_flight_;
    std::optional<EndingAirship> ending_airship_;
    std::optional<TheEnd> the_end_;
    // Captured after combat commit, before the ending alters story actors.
    std::shared_ptr<const SavedGame> pending_clear_;
    FieldSessionTick advance_mine_cart(const ContentPack& pack);
    std::optional<NameMenu> name_menu_;
    std::optional<NameMenuAssets> name_assets_;
    InputState name_input_;
    std::optional<FieldMenu> field_menu_;
    std::optional<ShopMenu> shop_menu_;
    std::optional<ColosseumMenu> colosseum_menu_;
    std::optional<FinalOrderMenu> final_order_menu_;
    std::optional<std::array<std::optional<std::uint8_t>, 12>> final_order_;
    std::optional<PartySelectionMenu> party_menu_;
    std::optional<SaveStore> save_store_;
    // Keep the accepted file and its cursor together. A slot number alone
    // can name another campaign after a concurrent save or backup recovery.
    struct RestartPoint {
        unsigned slot;
        SavedGame game;
    };
    std::optional<RestartPoint> restart_;
    std::optional<unsigned> last_slot() const {
        return restart_ ? std::optional{restart_->slot} : std::nullopt;
    }
    std::uint64_t game_over_restarts_ = 0;
    std::optional<SaveMenu> save_menu_;
    std::shared_ptr<const FieldLoop> loaded_scene_;
    SavedGame menu_save_snapshot() const;
    FieldSessionTick advance_save_menu(const ContentPack& pack, Buttons buttons);
    FieldSessionTick restart_after_game_over(const ContentPack& pack);
    std::uint8_t menu_fade_ = 0;
    bool quick_menu_fade_=false;
    bool menu_normal_return_=false; // visual-only classification of item handoffs
    std::uint8_t named_character_ = 0;
    std::uint64_t cutscene_request_ = 0;
    std::optional<bool> last_title_skipped_;
    std::optional<bool> last_credits_skipped_;
    std::optional<FieldBattleTransition> battle_transition_;
    std::optional<FieldBattleEntry> battle_entry_;
    std::optional<BattleFormationEntry> battle_formation_;
    std::optional<BattleParty> battle_party_;
    std::optional<BattlePreparation> battle_preparation_;
    std::optional<BattleStatusState> battle_status_;
    std::optional<BattleState> battle_state_;
    BattleEventTimerDisplay battle_timer_display_;
    std::optional<BattleFinalTransition> final_transition_;
    std::optional<BattleEntrance> battle_entrance_;
    std::optional<BattleMenuPreview> battle_menus_;
    BattleSubmissionData battle_submission_data_;
    void append_field_audio(std::vector<MusicPlayerCommand>& target);
    void enter_battle(const ContentPack& pack);
    void change_battle(const ContentPack& pack);
    void advance_final_tier(const ContentPack& pack);
    void resume_field(PreparedFieldMapEntry&& entry, bool retain_framing);
    void return_from_battle(const ContentPack& pack);
    void return_from_name_menu(const ContentPack& pack);
    void return_from_event_menu(const ContentPack& pack, bool fade_in);
    void enter_field_menu(const ContentPack& pack, Buttons buttons);
    void return_from_field_menu(const ContentPack& pack);
    bool rewards_applied_ = false, single_action_study_ = false;
    BattleEntranceResources preparing_battle_;
};
// Explicit one-character test entry; all content comes from this project's
// extracted package. This is not original new-game initialization or a save.
FieldSession make_development_field_session(const ContentPack& pack, std::uint16_t map);

// Integer host-time accumulator. Catch-up is bounded by the caller but debt is
// retained. Inactive time and >=250ms suspension gaps rebase without game ticks.
class FieldPacer {
  public:
    void update(std::uint64_t now_ns, bool active);
    std::uint64_t time_until_tick(std::uint64_t now_ns) const;
    bool due() const {
        return fraction_ >= 1000000000U;
    }
    void consume();

  private:
    std::optional<std::uint64_t> previous_;
    std::uint64_t fraction_ = 0;
};
} // namespace ff6
