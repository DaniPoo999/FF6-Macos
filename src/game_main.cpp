#include "ff6/content.hpp"
#include "ff6/io.hpp"
#include "ff6/video.hpp"
#include "game_activity.hpp"
#include "game_cursor.hpp"
#include "game_diagnostics.hpp"
#include "game_presenter.hpp"
#include "menu_backdrop_session.hpp"
#ifdef __APPLE__
#include "macos_settings.hpp"
#include "movie_player.hpp"
#include "ps1_movies.hpp"
#include "ff6/playback_music.hpp"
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
        bool cycle_crt = false, force_adaptive = false, force_smoothness = false, force_blurred_menus=false;
        unsigned force_world_resolution=0;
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
            else if (option == "--adaptive")
                force_adaptive = true;
            else if (option == "--improved-smoothness")
                force_smoothness = true;
            else if(option=="--blurred-field-menus")
                force_blurred_menus=true;
            else if (option == "--world-resolution" && i+1<argc){
                const std::string_view value(argv[++i]);
                if(value.size()!=1||value[0]<'1'||value[0]>'4')throw std::invalid_argument("World resolution must be 1–4");
                force_world_resolution=static_cast<unsigned>(value[0]-'0');
            }else if (option == "--smoke-cycle-crt")
                cycle_crt = true;
            else
                throw std::invalid_argument("Usage: ff6-game [--smoke-test] [--save-folder PATH] "
                    "[--preferences-folder PATH] [--crt off|sdr|hdr] [--adaptive] [--improved-smoothness] [--blurred-field-menus] [--world-resolution 1|2|3|4] [--smoke-cycle-crt]");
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
        const auto installed = ff6::decode_pack(ff6::read_file(
            base / "content.ff6pack"));
        ff6::verify_canonical(installed);
        bool music_warning_pending = false;
        Uint64 music_notice_until = 0;
        std::shared_ptr<const ff6::StreamedMusicSource> soundtrack;
#ifdef __APPLE__
        const auto music_warning = [&](std::string_view reason) {
            std::cerr << "Using SNES music: " << reason << '\n';
            if (!music_notice_until) music_warning_pending = true;
        };
        const ff6::PlaybackMusic playback(installed, base / "PixelMusic", music_warning);
        soundtrack = playback.source;
        const auto& pack = playback.native_captions ? *playback.native_captions : installed;
#else
        const auto& pack = installed;
#endif
        if (!save_folder.empty() && preferences_folder.empty())
            preferences_folder = save_folder.string() + ".preferences";
        if (save_folder.empty() || preferences_folder.empty()) {
#if defined(FF6_ADAPTIVE_EXPERIMENT)
            char* path = SDL_GetPrefPath("FFVI Native", "Final Fantasy VI Adaptive Experiment");
#else
            char* path = SDL_GetPrefPath("FFVI Native", "Final Fantasy VI");
#endif
            check(path != nullptr);
            if (save_folder.empty()) save_folder = std::filesystem::path(path) / "Saves";
            if (preferences_folder.empty()) preferences_folder = path;
            SDL_free(path);
        }
#if defined(FF6_ADAPTIVE_EXPERIMENT)
        if(interactive && !crt_mode && !std::filesystem::exists(preferences_folder/"presentation.cfg")) {
            force_adaptive=true;
            // Preserve the experimental preview's first-launch experience.
            force_smoothness=true;
        }
#endif
        const bool start_wide = force_adaptive || (interactive && presentation::load_settings(preferences_folder).adaptive);
        SDL_Window* raw_window = SDL_CreateWindow("Final Fantasy VI",start_wide?1280:768,start_wide?720:672,
            SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        check(raw_window != nullptr);
        std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(raw_window, SDL_DestroyWindow);
        presentation::GamePresenter presenter(window.get(),base/"crt.metallib",
                                               preferences_folder,crt_mode,interactive);
        if (force_adaptive || force_smoothness || force_world_resolution || force_blurred_menus) {
            auto profile = presenter.settings();
            if (force_adaptive) {
                profile.adaptive = true;
                // Preserve unfiltered --adaptive smoke runs unless a filter is requested.
                if (!interactive && !crt_mode) profile.set_mode(presentation::Mode::off);
            }
            if(force_smoothness)profile.improved_smoothness=true;
            if(force_blurred_menus)profile.blurred_menu=true;
            if(force_world_resolution)profile.world_resolution=force_world_resolution;
            presenter.configure(profile,false);
        }
#ifdef __APPLE__
        auto settings = presentation::make_settings_window(presenter);
        auto power = make_power_monitor();
#endif
        const auto window_id = SDL_GetWindowID(window.get());
        GameActivity activity(window_id);
        GameCursor cursor(window_id);
        auto host = std::make_unique<FieldSessionHost>(pack, std::nullopt, soundtrack);
        host->diagnostic_settings = [&installed, &base, &presenter] {
            return presentation::game_diagnostics(installed, base, presenter.settings(), presenter.status());
        };
        host->set_save_folder(save_folder);
#ifdef __APPLE__
        const auto movies = base / ff6::movie_directory;
        std::unique_ptr<ff6::MoviePlayer> movie;
        ff6::FieldPacer movie_refresh;
        std::string movie_notice;
        Uint64 movie_notice_until = 0;
        bool ending_movie = false;
        const auto report_movie = [&](ff6::MovieIssue issue) {
            if (issue == ff6::MovieIssue::none) return;
            movie_notice = ending_movie ? "Ending movie " : "Opening movie ";
            if (issue == ff6::MovieIssue::damaged)
                movie_notice += "files missing or damaged.\nRebuild the game to restore them.";
            else if (issue == ff6::MovieIssue::stalled)
                movie_notice += "stalled. Resuming the game.";
            else movie_notice += "couldn't play. Resuming the game.";
            movie_notice_until = SDL_GetTicks() + 7000;
        };
        const auto start_movie = [&](bool ending) {
            ending_movie = ending;
            ff6::MovieIssue issue{};
            movie = ff6::open_movie(movies / (ending ? ff6::ending_movie : ff6::opening_movie), &issue);
            report_movie(issue);
        };
        const auto finish_movie = [&] {
            report_movie(movie->issue());
            activity.controls.suppress_held();
            movie.reset();
            host->output.finish_movie();
        };
        if (interactive) start_movie(false);
#endif
        ff6::FrameBuffer frame(256, 224, 0x000000ffU);
        presentation::FieldMenuPresentation menu_presentation;
        bool menu_composite=false, prior_blurred=presenter.settings().blurred_menu;
        std::uint16_t prior_width = 256, prior_height=224, widest_frame = 256;
        bool prior_smoothness=presenter.settings().improved_smoothness;
        unsigned prior_world_resolution=presenter.settings().world_resolution;
        std::string adaptive_notice;
        std::string current_title;
        bool running = true;
        while (running) {
            const auto input_flags = SDL_GetWindowFlags(window.get());
            const auto& naming = host->session.name_menu();
            const bool name_entry = interactive && naming &&
                naming->phase() != ff6::NameMenuPhase::complete && !host->paused && !host->halted() &&
                (input_flags & SDL_WINDOW_INPUT_FOCUS) &&
                !(input_flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED));
            if (name_entry != activity.controls.name_entry()) {
                activity.controls.set_name_entry(name_entry);
                if (name_entry) SDL_StartTextInput(window.get());
                else SDL_StopTextInput(window.get());
            }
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
            if (!running) break;
            if (activity.quit) {
#ifdef __APPLE__
                if (!activity.confirm_quit(*host, [&](bool clear_pending) {
                        // A skip in its release interval has already committed.
                        // Dispose of it before the native modal takes over.
                        if (movie && !movie->update(false, host->output.muted())) finish_movie();
                        return presentation::confirm_game_quit(clear_pending);
                    }))
                    continue;
#endif
                break;
            }
            if (interactive)
                cursor.update(SDL_GetTicks(), flags, power_change.sleeping || power_change.woke);
#ifdef __APPLE__
            const auto action = activity.controls.fresh();
            const auto& end = host->session.the_end();
            const bool starting = !movie && active && end && !host->session.save_menu() &&
                                  ff6::play_after_credits(end->phase(), action);
            if (starting) start_movie(true);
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
                    finish_movie();
                } else if (movie->skipping()) {
                    // Retain the last picture and pump events through the
                    // short release, independent of display refresh.
                    SDL_Delay(2);
                    continue;
                } else if (!power_change.sleeping) {
                    presenter.present_movie(movie->frame(), deadline, movie->new_sample(), host->logging_notice());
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
                host->session.exploration_stick(activity.controls.exploration_stick());
                host->session.quick_field_menu_fade(presenter.settings().blurred_menu);
                if (host->tick(pack, activity.controls.buttons(0), activity.controls.buttons(1),
                               activity.controls.name_keyboard())) {
                    host->clock.consume();
                    ++completed;
                }
                // Capture the request publication before a catch-up loop can
                // advance into the original fade or replace it with a menu.
                try {
                    const auto settings=presenter.settings();
                    auto width=prior_width;auto height=prior_height;
                    if(host->session.field_menu_fade()==15){
                        int w{},h{};SDL_GetWindowSizeInPixels(window.get(),&w,&h);
                        width=settings.adaptive?presentation::adaptive_width(w,h):std::uint16_t{256};
                        height=settings.adaptive?presentation::adaptive_height(w,h):std::uint16_t{224};
                    }
                    menu_presentation.observe(host->session,settings,width,height);
                }
                catch(const std::exception&){menu_presentation.clear();}
                if (host->input_sampled) activity.controls.consumed();
                if (host->halted() || (!interactive && host->session.ticks() >= 420))
                    break;
            }
            host->activate(active);
            if (!interactive && host->halted())
                throw std::runtime_error(host->notice());
            // Metal still receives the current picture while the game is
            // paused. Only a completed game tick can publish a new image.
            if (cycle_crt)
                presenter.select(static_cast<presentation::Mode>((host->session.ticks()/70U)%3U));
            int drawable_w{}, drawable_h{};
            SDL_GetWindowSizeInPixels(window.get(),&drawable_w,&drawable_h);
            const auto profile=presenter.settings();
            const auto wanted=profile.adaptive ?
                presentation::adaptive_width(drawable_w,drawable_h) : std::uint16_t{256};
            const auto wanted_height=profile.adaptive?
                presentation::adaptive_height(drawable_w,drawable_h):std::uint16_t{224};
            const auto world_resolution=profile.world_resolution;
            if (completed || wanted != prior_width || wanted_height!=prior_height || profile.improved_smoothness != prior_smoothness || world_resolution!=prior_world_resolution || profile.blurred_menu!=prior_blurred) {
                prior_blurred=profile.blurred_menu;
                menu_composite=false;
                prior_width=wanted;prior_height=wanted_height;
                prior_smoothness=profile.improved_smoothness;
                prior_world_resolution=world_resolution;
                adaptive_notice.clear();
                try{
                    if(auto composed=menu_presentation.compose(host->session,profile,wanted,wanted_height)){
                        frame=std::move(*composed);menu_composite=true;
                        widest_frame=std::max(widest_frame,static_cast<std::uint16_t>(frame.width));
                    }
                }catch(const std::exception& e){menu_presentation.clear();adaptive_notice=std::string("Menu backdrop fallback: ")+e.what();}
                if(!menu_composite){
                    std::optional<ff6::CanonicalFrame> expanded;
                    if (profile.adaptive || profile.improved_smoothness || world_resolution>1) {
                        try {
                            if (profile.improved_smoothness) {
                                expanded=host->session.responsive_field_picture(wanted,wanted_height);
                                if (!expanded)
                                    expanded=host->session.responsive_battle_picture(wanted,wanted_height);
                            }
                            if (!expanded)
                                expanded=host->session.adaptive_picture(wanted,profile.improved_smoothness,world_resolution,wanted_height);
                        }
                        catch (const std::exception& e) { adaptive_notice=std::string("Adaptive scene fallback: ")+e.what(); }
                    }
                    const auto& visible=expanded ? expanded : host->session.visible();
                    if (visible) {
                        if (frame.width != visible->width || frame.height != visible->height)
                            frame=ff6::FrameBuffer(visible->width,visible->height,0);
                        presentation::copy_game_pixels(*visible,frame);
                        widest_frame=std::max(widest_frame,visible->width);
                    } else {
                        frame=ff6::FrameBuffer(256,224,0x000000ffU);
                    }
                }
            }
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
#ifdef __APPLE__
            if (!host->halted() && SDL_GetTicks() < movie_notice_until)
                overlay += (overlay.empty() ? "" : "\n") + movie_notice;
#endif
            if (!adaptive_notice.empty()) overlay += (overlay.empty() ? "" : "\n") + adaptive_notice;
            if (const auto logging = host->logging_notice(); !logging.empty())
                overlay += (overlay.empty() ? "" : "\n") + logging;
            const auto now_ns = SDL_GetTicksNS();
            const auto remaining = completed ? host->clock.time_until_tick(now_ns) : 0;
            presenter.present(frame, overlay, remaining ? now_ns + remaining : 0,menu_composite);
            if (!interactive && host->session.ticks() >= 420)
                running = false;
            else if (!active || host->halted())
                SDL_Delay(8);
            else if (const auto wait = host->clock.time_until_tick(SDL_GetTicksNS()))
                SDL_DelayPrecise(wait);
        }
        if (!interactive) {
            std::cout << "Widest rendered frame: " << widest_frame << "\n";
            if(force_adaptive && widest_frame<=256) throw std::runtime_error("Adaptive smoke did not render a wide scene");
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
