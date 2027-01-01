#pragma once
#include "field_session_host.hpp"
#include "game_controls.hpp"
#include "game_power.hpp"

// Gameplay and both movie players share one decision about when to run.
// A transition consumes one inactive frame even if loss and regain were
// delivered together. This also resets the movie player's stall deadline.
class GameActivity {
    const SDL_WindowID window_;
    bool focused_ = false, interrupted_ = false;
    bool pause_ = false, mute_ = false, logging_ = false, escape_ = false;

  public:
    GameControls controls;
    bool quit = false;
    explicit GameActivity(SDL_WindowID window) : window_(window) {}

    void begin_frame() {
        controls.begin_frame();
        interrupted_ = pause_ = mute_ = logging_ = escape_ = false;
    }
    void handle(const SDL_Event& event) {
        if (event.type == SDL_EVENT_QUIT ||
            (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == window_))
            quit = true;
        if ((event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WINDOW_FOCUS_GAINED ||
             event.type == SDL_EVENT_WINDOW_MINIMIZED || event.type == SDL_EVENT_WINDOW_RESTORED ||
             event.type == SDL_EVENT_WINDOW_HIDDEN) && event.window.windowID == window_)
            interrupted_ = true;
        if (event.type == SDL_EVENT_TEXT_INPUT && event.text.windowID != window_) return;
        if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
            if (event.key.windowID != window_) return;
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                switch (event.key.key) {
                case SDLK_ESCAPE: escape_ = true; break;
                // P and M are ordinary letters in a name. Use Cmd/Ctrl plus
                // the shortcut while typing; unmodified shortcuts are unchanged
                // elsewhere. Escape and F10 work in either context.
                case SDLK_P:
                    if (!controls.name_entry() || (event.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)))
                        pause_ = !pause_;
                    break;
                case SDLK_M:
                    if (!controls.name_entry() || (event.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)))
                        mute_ = !mute_;
                    break;
                case SDLK_F10: logging_ = !logging_; break;
                }
            }
        }
        controls.handle(event);
    }
    bool update(FieldSessionHost& host, SDL_WindowFlags flags, PowerChange power) {
        const bool focused = (flags & SDL_WINDOW_INPUT_FOCUS) &&
                             !(flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) && !power.sleeping;
        const bool boundary = interrupted_ || power.woke || focused_ != focused;
        focused_ = focused;
        if (power.woke) host.output.after_wake();
        if (focused && boundary) controls.rescan();
        if (focused && !boundary) {
            if (escape_) quit = true;
            if (pause_) host.paused = !host.paused;
            if (mute_) host.toggle_mute();
            if (logging_) host.toggle_logging();
        }
        const bool active = focused && !boundary && !quit && !pause_ && !host.paused && !host.halted();
        controls.sample(active);
        if (!active) {
            host.clock.update(SDL_GetTicksNS(), false);
            host.activate(false);
        }
        return active;
    }
    // A native modal runs its own event loop. Treat resuming as a focus
    // boundary so its input and elapsed time cannot reach the save menu.
    template<class Confirm>
    bool confirm_quit(FieldSessionHost& host, Confirm confirm) {
        const bool clear = host.session.clear_save_pending();
        if (!quit || (!escape_ && !clear))
            return quit;
        host.activate(false);
        host.clock.update(SDL_GetTicksNS(), false);
        host.taps = host.second_taps = 0;
        controls.suppress_held();
        focused_ = false;
        quit = confirm(clear);
        return quit;
    }
};
