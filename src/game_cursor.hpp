#pragma once
#include <SDL3/SDL.h>

// SDL cursor visibility is process-wide. Only take ownership while the
// pointer is over the focused game window, and always release it on exit.
class GameCursor {
    const SDL_WindowID window_;
    Uint64 last_activity_ = 0;
    bool reset_ = true;
    bool hidden_ = false;

    void show() {
        if (hidden_ && SDL_ShowCursor()) hidden_ = false;
    }

  public:
    static constexpr Uint64 idle_ms = 2000;
    explicit GameCursor(SDL_WindowID window) : window_(window) {}
    GameCursor(const GameCursor&) = delete;
    GameCursor& operator=(const GameCursor&) = delete;
    ~GameCursor() { show(); }

    void handle(const SDL_Event& event) {
        switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION:
            if (event.motion.windowID == window_ && event.motion.which != SDL_TOUCH_MOUSEID)
                reset_ = true;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.windowID == window_ && event.button.which != SDL_TOUCH_MOUSEID)
                reset_ = true;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (event.wheel.windowID == window_ && event.wheel.which != SDL_TOUCH_MOUSEID)
                reset_ = true;
            break;
        case SDL_EVENT_WINDOW_MOUSE_ENTER:
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        case SDL_EVENT_WINDOW_MINIMIZED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_HIDDEN:
            if (event.window.windowID == window_) reset_ = true;
            break;
        }
    }

    void update(Uint64 now, SDL_WindowFlags flags, bool suspended = false) {
        constexpr auto focus = SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MOUSE_FOCUS;
        if (suspended || (flags & focus) != focus ||
            (flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED))) {
            reset_ = true;
            show();
            return;
        }
        if (reset_) {
            reset_ = false;
            last_activity_ = now;
            show();
        } else if (now - last_activity_ >= idle_ms) {
            if (!hidden_) hidden_ = SDL_HideCursor();
        } else {
            show();
        }
    }
};
