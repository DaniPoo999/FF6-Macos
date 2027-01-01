#pragma once
#include "ff6/field_boot.hpp"
#include "ff6/field_session.hpp"
#include "ff6/failure_log.hpp"
#include "game_audio_output.hpp"
#include <functional>
#include <memory>
#include <vector>

// SDL transport for the native session. Kept separate from the older isolated
// layer/actor study; that study is a useful diagnostic, not the gameplay owner.
class FieldSessionHost {
  public:
    ff6::FieldSession session;
    ff6::MusicPlayer music;
    GameAudioOutput output;
    ff6::FieldPacer clock;
    ff6::Buttons taps = 0, second_taps = 0;
    bool paused = false, input_sampled = false;
    bool initial_start = false;
    // The host can report presentation details without passing them into the simulation.
    std::function<std::string()> diagnostic_settings;
    std::uint64_t audio_frames = 0, commands = 0;
    FieldSessionHost(const ff6::ContentPack& pack, std::optional<std::uint16_t> map,
                     std::shared_ptr<const ff6::StreamedMusicSource> soundtrack = {})
        : session(map ? ff6::make_development_field_session(pack, *map)
                      : ff6::make_initial_field_session(pack)),
          music(pack, 0, soundtrack, ff6::MusicOutput::playback),
          output(music.output_rate()), initial_start(!map),
          soundtrack_(std::move(soundtrack)), block_(music.output_rate() / ff6::field_session_rate) {
        static_assert(ff6::recorded_music_rate % ff6::field_session_rate == 0);
    }
    bool halted() const {
        return session.stopped() || !session_error_.empty();
    }
    const std::string& notice() const {
        return session_error_.empty() ? session.notice() : session_error_;
    }
    void set_save_folder(const std::filesystem::path& folder) {
        session.set_save_folder(folder);
        failure_log_.emplace(folder.parent_path() / "Diagnostics");
    }
    bool logging_enabled() const { return failure_log_ && failure_log_->enabled(); }
    std::string logging_notice() const {
        return SDL_GetTicks() < logging_notice_until_ ? logging_notice_ : "";
    }
    void toggle_logging() {
        if (!failure_log_) return;
        try {
            failure_log_->set_enabled(!failure_log_->enabled());
            logging_notice_ = logging_enabled() ? "Failure logging: ON (F10 to disable)"
                                               : "Failure logging: OFF (F10 to enable)";
            failure_report_attempted_ = false;
            report_failure(); // Enabling after a stop captures the current failure too.
        } catch (const std::exception& error) {
            logging_notice_ = std::string("Could not change failure logging: ") + error.what();
        }
        logging_notice_until_ = SDL_GetTicks() + 5000;
    }
    bool tick(const ff6::ContentPack& pack, ff6::Buttons buttons, ff6::Buttons second = 0,
              std::string_view name_keyboard = {}) {
        input_sampled = false;
        if (halted())
            return false;
        try {
            const auto result = session.advance(pack, buttons | taps, 1024, music.commands_ready(),
                                                second | second_taps, music.music_finished(),
                                                music.music_position(), name_keyboard);
            if (session.stopped()) {
                report_failure();
                activate(false);
                return false;
            }
            input_sampled = result.input_sampled;
            if (input_sampled)
                taps = second_taps = 0;
            if (!result.complete) {
                report_failure();
                return false;
            }
            for (const auto& command : result.audio) {
                music.schedule(music.rendered_frames(), command);
                ++commands;
            }
            music.render(block_);
            // Keep the mixer and event clock advancing even without a sink.
            output.submit(block_);
            audio_frames += block_.size();
            if (soundtrack_) prepare_destination(pack);
            return true;
        } catch (const std::exception& error) {
            session_error_ = error.what();
            report_failure();
            activate(false);
            return false;
        }
    }
    void activate(bool active) {
        output.activate(active && !paused && !halted());
    }
    void toggle_mute() { output.set_muted(!output.muted()); }

  private:
    std::shared_ptr<const ff6::StreamedMusicSource> soundtrack_;
    std::optional<std::uint16_t> preparing_map_;
    std::optional<std::uint8_t> preparing_song_;
    // Ordinary doors and walking exits announce their destination before
    // fading out. Do not start a song here or anticipate script overrides.
    void prepare_destination(const ff6::ContentPack& pack) {
        const auto& plan = session.pending_map();
        if (!plan) {
            preparing_map_.reset();
            // Warm the selected decoder during the animation. The session
            // still issues the song command at the actual handoff.
            std::optional<std::uint8_t> song;
            // The silent title load is followed by a forced restart. Its
            // decoder must begin at zero even though the song ID is unchanged.
            const bool restart = session.title() &&
                session.title()->phase() == ff6::TitlePresentationPhase::loading;
            if (restart)
                song = music.playing_song();
            else if (const auto& slots = session.save_menu();
                     slots && slots->mode() == ff6::SaveMenuMode::load && !slots->importing() &&
                     slots->choice() && !slots->choice()->new_game &&
                     (slots->phase() == ff6::SaveMenuPhase::confirm ||
                      slots->phase() == ff6::SaveMenuPhase::leaving))
                // The user can still cancel. The load command alone selects playback.
                song = slots->selected_game().map_song;
            else if (session.title() &&
                     (session.title()->phase() == ff6::TitlePresentationPhase::restarting ||
                      session.title()->phase() == ff6::TitlePresentationPhase::stopping))
                song = 3; // Narration, after the title decoder has been consumed.
            else if (music.playing_song() == 3)
                song = 4; // Opening march.
            else if (session.credits() && music.playing_song() == 4)
                song = 2; // The unattended opening returns to the title.
            else if (const auto& menus = session.battle_menus())
                song = menus->pending_victory_song();
            else if (const auto& entrance = session.battle_entrance();
                     entrance && entrance->phase() == ff6::BattleEntrancePhase::start)
                song = entrance->scene_seed().song;
            else if (session.world())
                song = session.pending_airship_song();
            if (song == preparing_song_) return;
            preparing_song_ = song;
            try {
                if (song && *song && (restart || *song != music.playing_song()))
                    soundtrack_->prepare(*song);
            } catch (const std::exception&) {
                // A failed hint must leave the real song command in charge.
            }
            return;
        }
        preparing_song_.reset();
        if (preparing_map_ == plan->map) return;
        preparing_map_ = plan->map;
        const auto& flags = session.scene().state().state.flags.story;
        if (plan->advance_scene || plan->reload_same_map || flags[0x1cc]) return;
        try {
            std::uint8_t song = 0;
            if (plan->dispatch_world) {
                const auto* arrival = std::get_if<ff6::WorldMapArrival>(&plan->arrival);
                if (!arrival || arrival->vehicle || plan->map >= 2 || flags[0x1bb]) return;
                const auto songs = pack.get("world_foot_songs");
                if (songs.size() != 4) return;
                song = songs[2U * plan->map + unsigned{flags[0x1b8]}];
            } else if (plan->map >= 3 && plan->map < 415) {
                const auto records = pack.get("field_structure_map_prop_bin");
                song = ff6::decode_field_map_definition(
                    ff6::slice(records, std::size_t{plan->map} * 33, 33)).song;
            }
            if (song && song != music.playing_song()) soundtrack_->prepare(song);
        } catch (const std::exception&) {
            // Speculation is optional. The actual entry and song request
            // still validate their resources at the normal point in time.
        }
    }
    std::vector<ff6::StereoFrame> block_;
    std::string session_error_;
    std::optional<ff6::FailureLog> failure_log_;
    bool failure_report_attempted_ = false;
    std::string logging_notice_;
    std::uint64_t logging_notice_until_ = 0;
    void report_failure() {
        if (!halted() || !logging_enabled() || failure_report_attempted_) return;
        failure_report_attempted_ = true;
        try {
            auto report = ff6::describe_session_failure(session, notice());
            if (diagnostic_settings) {
                try {
                    report += diagnostic_settings();
                } catch (const std::exception&) {
                    report += "settings=unavailable\n";
                }
            }
            report += "audio_frames=" + std::to_string(audio_frames) +
                      " max_queued_bytes=" + std::to_string(output.stats().max_queued_bytes) +
                      " paused=" + std::to_string(paused) + '\n';
            failure_log_->record(report);
        } catch (const std::exception& error) {
            // Preserve the actual stop reason even if diagnostics are unwritable.
            logging_notice_ = std::string("Could not write failure log: ") + error.what();
            logging_notice_until_ = SDL_GetTicks() + 5000;
        }
    }
};
