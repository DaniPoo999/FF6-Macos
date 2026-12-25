#include "ff6/content.hpp"
#include "ff6/io.hpp"
#include "ff6/video.hpp"
#include "game_activity.hpp"
#include "game_cursor.hpp"
#include "game_presenter.hpp"
#ifdef __APPLE__
#include "macos_settings.hpp"
#include "movie_player.hpp"
#include "ps1_movies.hpp"
#include "ff6/pixel_music.hpp"
#include "ff6/optional_mods.hpp"
#endif
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <memory>

namespace {
void check(bool ok) {
    if (!ok)
        throw std::runtime_error(SDL_GetError());
}
}

// A gameplay-only host for the same native session as the inspector's F7 mode.
// No content studies, development map entries or page-switching controls live here.
int main(int argc, char** argv) {
    bool interactive = true;
    try {
        std::filesystem::path save_folder;
        std::filesystem::path preferences_folder;
        std::optional<presentation::Mode> crt_mode;
        bool cycle_crt = false;
        for (int i = 1; i < argc; ++i) {
            const std::string_view option(argv[i]);
            if (option == "--smoke-test")
                interactive = false;
            else if (option == "--save-folder" && i + 1 < argc)
                save_folder = argv[++i];
            else if (option == "--preferences-folder" && i + 1 < argc)
                preferences_folder = argv[++i];
            else if (option == "--crt" && i + 1 < argc)
                crt_mode = presentation::parse(argv[++i]);
            else if (option == "--smoke-cycle-crt")
                cycle_crt = true;
            else
                throw std::invalid_argument("Usage: ff6-game [--smoke-test] [--save-folder PATH] "
                    "[--preferences-folder PATH] [--crt off|sdr|hdr] [--smoke-cycle-crt]");
        }
        if (!interactive && save_folder.empty())
            throw std::invalid_argument("Smoke tests require an isolated --save-folder");
        if (cycle_crt && interactive)
            throw std::invalid_argument("--smoke-cycle-crt requires --smoke-test");
#ifdef __APPLE__
        // Explicit command-line launches (including isolated smoke tests)
        // keep their arguments, output streams and process lifetime.
        if (argc == 1 && presentation::launch_power_host()) return 0;
#endif
        check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
        struct Quit { ~Quit() { SDL_Quit(); } } quit;
        const auto* local = SDL_GetBasePath();
        check(local != nullptr);
#ifdef __APPLE__
        const auto base = presentation::game_resources(local);
#else
        const std::filesystem::path base(local);
#endif
        const auto pack = ff6::decode_pack(ff6::read_file(
            base / "content.ff6pack"));
        ff6::verify_canonical(pack);
        bool music_warning_pending = false;
        Uint64 music_notice_until = 0;
        std::shared_ptr<const ff6::StreamedMusicSource> soundtrack;
#ifdef __APPLE__
        const auto music_warning = [&](std::string_view reason) {
            std::cerr << "Using SNES music: " << reason << '\n';
            if (!music_notice_until) music_warning_pending = true;
        };
        try {
            soundtrack = ff6::load_pixel_music_source(base / "PixelMusic", music_warning);
            if (!soundtrack && !ff6::pixel_opera(pack).empty())
                music_warning("Missing Pixel Remaster music index");
        } catch (const std::runtime_error& error) {
            // Without a verified index use the original sequencer for both
            // music and event timing. Never try unverified recordings.
            music_warning(error.what());
        }
#endif
        if (!save_folder.empty() && preferences_folder.empty())
            preferences_folder = save_folder.string() + ".preferences";
        if (save_folder.empty() || preferences_folder.empty()) {
            char* path = SDL_GetPrefPath("FFVI Native", "Final Fantasy VI");
            check(path != nullptr);
            if (save_folder.empty()) save_folder = std::filesystem::path(path) / "Saves";
            if (preferences_folder.empty()) preferences_folder = path;
            SDL_free(path);
        }
        SDL_Window* raw_window = SDL_CreateWindow("Final Fantasy VI",768,672,
            SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        check(raw_window != nullptr);
        std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(raw_window, SDL_DestroyWindow);
        presentation::GamePresenter presenter(window.get(),base/"crt.metallib",
                                               preferences_folder,crt_mode,interactive);
#ifdef __APPLE__
        auto settings = presentation::make_settings_window(presenter);
        auto power = make_power_monitor();
#endif
        const auto window_id = SDL_GetWindowID(window.get());
        GameActivity activity(window_id);
        GameCursor cursor(window_id);
        auto host = std::make_unique<FieldSessionHost>(pack, std::nullopt, soundtrack);
        host->set_save_folder(save_folder);
#ifdef __APPLE__
        const auto movies = base / ff6::movie_directory;
        std::unique_ptr<ff6::MoviePlayer> movie;
        ff6::FieldPacer movie_refresh;
        if (interactive) movie = ff6::open_movie(movies / ff6::opening_movie);
#endif
        ff6::FrameBuffer frame(256, 224, 0x000000ffU);
        std::string current_title;
        bool running = true;
        while (running) {
            activity.begin_frame();
            SDL_Event event{};
            while (SDL_PollEvent(&event)) {
                host->output.handle_event(event);
                if (interactive) {
                    activity.handle(event);
                    cursor.handle(event);
                }
                else if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    running = false;
            }
            PowerChange power_change;
#ifdef __APPLE__
            power_change = power->poll();
#endif
            const auto flags = SDL_GetWindowFlags(window.get());
            const bool active = !interactive || activity.update(*host, flags, power_change);
            if (!running || activity.quit) break;
            if (interactive)
                cursor.update(SDL_GetTicks(), flags, power_change.sleeping || power_change.woke);
#ifdef __APPLE__
            const auto action = activity.controls.fresh();
            const auto& end = host->session.the_end();
            const bool starting = !movie && active && end && !host->session.save_menu() &&
                                  ff6::play_after_credits(end->phase(), action);
            if (starting) movie = ff6::open_movie(movies / ff6::ending_movie);
            if (movie) {
                // AVPlayer owns the media clock. Refresh HDR at the normal
                // host cadence, dropping expired refreshes without advancing
                // gameplay or replaying stale movie frames.
                const auto now = SDL_GetTicksNS();
                host->clock.update(now, false);
                movie_refresh.update(now, active);
                while (movie_refresh.due()) movie_refresh.consume();
                host->output.suspend_for_movie();
                activity.controls.consumed();
                // Select and submit against the same refresh. Decoding can use
                // part of this interval, but must never move its deadline.
                const auto remaining = movie_refresh.time_until_tick(now);
                const auto deadline = remaining ? now + remaining : 0;
                const bool skip = !starting && active && ff6::skip_movie(action);
                if (!movie->update(active, host->output.muted(), presenter.movie_presentation_time(deadline), skip)) {
                    // The button used to skip must be released before it can
                    // also dismiss the title or select something in the game.
                    activity.controls.suppress_held();
                    movie.reset();
                    host->output.finish_movie();
                } else if (movie->skipping()) {
                    // Retain the last picture and pump events through the
                    // short release, independent of display refresh.
                    SDL_Delay(2);
                    continue;
                } else if (!power_change.sleeping) {
                    presenter.present_movie(movie->frame(), deadline, movie->new_sample());
                }
                if (!active)
                    SDL_Delay(8);
                else if (movie) {
                    if (const auto wait = movie_refresh.time_until_tick(SDL_GetTicksNS()))
                        SDL_DelayPrecise(wait);
                }
                continue;
            }
#endif
            if (interactive && power_change.sleeping) {
                SDL_Delay(32);
                continue;
            }
            host->clock.update(SDL_GetTicksNS(), active);
            unsigned completed = 0;
            for (unsigned work = 0;
                 active && work < 64 && completed < 8 && host->clock.due(); ++work) {
                if (host->tick(pack, activity.controls.buttons(0), activity.controls.buttons(1))) {
                    host->clock.consume();
                    ++completed;
                }
                if (host->input_sampled) activity.controls.consumed();
                if (host->halted() || (!interactive && host->session.ticks() >= 420))
                    break;
            }
            host->activate(active);
            if (!interactive && host->halted())
                throw std::runtime_error(host->notice());
            // Metal still receives the current picture while the game is
            // paused. Only a completed game tick can publish a new image.
            if (completed) {
                if (const auto& visible = host->session.visible()) {
                    presentation::copy_game_pixels(*visible, frame);
                } else {
                    std::ranges::fill(frame.rgba, 0x000000ffU);
                }
            }
            if (cycle_crt)
                presenter.select(static_cast<presentation::Mode>((host->session.ticks()/70U)%3U));
            const auto title = host->halted() ? "Final Fantasy VI — stopped"
                : host->paused ? "Final Fantasy VI — paused"
                : !host->output.device() ? "Final Fantasy VI — retrying audio" : "Final Fantasy VI";
            if (current_title != title) {
                check(SDL_SetWindowTitle(window.get(), title));
                current_title = title;
            }
            std::string overlay = host->halted() ? "The game stopped.\n" + host->notice() : "";
            if (music_warning_pending) {
                music_notice_until = SDL_GetTicks() + 7000;
                music_warning_pending = false;
            }
            if (!host->halted() && music_notice_until && SDL_GetTicks() < music_notice_until)
                overlay = "Some tracks need SNES music.\nRebuild the app to restore them.";
            if (const auto logging = host->logging_notice(); !logging.empty())
                overlay += (overlay.empty() ? "" : "\n") + logging;
            const auto now_ns = SDL_GetTicksNS();
            const auto remaining = completed ? host->clock.time_until_tick(now_ns) : 0;
            presenter.present(frame, overlay, remaining ? now_ns + remaining : 0);
            if (!interactive && host->session.ticks() >= 420)
                running = false;
            else if (!active || host->halted())
                SDL_Delay(8);
            else if (const auto wait = host->clock.time_until_tick(SDL_GetTicksNS()))
                SDL_DelayPrecise(wait);
        }
        if (!interactive) {
            if (host->session.ticks() != 420)
                throw std::runtime_error("Game smoke test interrupted before completion");
            std::cout << "Game startup: ticks=" << host->session.ticks()
                      << " audio_frames=" << host->audio_frames << '\n';
            const auto& output = host->output.stats();
            std::cout << "Audio output: opens=" << output.opens << " resyncs=" << output.resyncs
                      << " skipped_frames=" << output.skipped_frames
                      << " max_queued_bytes=" << output.max_queued_bytes << '\n';
            const auto status = presenter.status();
            std::cout << "Presentation: metal=" << status.metal
                      << " requested=" << presentation::name(status.requested)
                      << " effective=" << presentation::name(status.effective)
                      << " potential=" << status.potential << " current=" << status.current
                      << " frames=" << status.presented << " gpu_p95_ms=" << status.gpu_p95_ms
                      << " error=" << status.error << '\n';
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Final Fantasy VI: " << error.what() << '\n';
        if (interactive)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Final Fantasy VI", error.what(), nullptr);
        return 1;
    }
}
