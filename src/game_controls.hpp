#pragma once
#include "ff6/pixel_dash.hpp"
#include "sdl_input.hpp"
#include <memory>
#include <string>
#include <string_view>

// Buffer quick taps until the session actually samples input. The keyboard
// and each controller own their own edges, even when both drive player one.
class GameControls {
    struct Source {
        ff6::Buttons taps{}, held{}, blocked{}, pressed{};
        bool joining = true;

        void edge(ff6::Button button, bool down) {
            const auto bit = ff6::button(button);
            if (!down) {
                blocked &= ~bit;
            } else if (!(blocked & bit)) {
                pressed |= bit;
            }
        }
        void sample(ff6::Buttons raw, bool active) {
            if (joining || !active) {
                held = taps = pressed = 0;
                blocked = raw;
                joining = false;
                return;
            }
            blocked &= raw;
            held = static_cast<ff6::Buttons>(raw & ~blocked);
            taps |= pressed;
        }
        void suppress() {
            blocked |= held;
            held = pressed = taps = 0;
        }
    };
    struct Pad {
        std::unique_ptr<SDL_Gamepad, decltype(&SDL_CloseGamepad)> handle{nullptr, SDL_CloseGamepad};
        SDL_JoystickID id{};
        std::string serial;
        Source buttons;
        bool stick_blocked = true;

        void remove() {
            handle.reset();
            id = 0;
            buttons = {};
        }
    };
    std::array<Pad, 2> pads_;
    Source keyboard_;
    bool name_entry_ = false, solo_shift_ = false;
    std::string name_keyboard_;
    static constexpr auto name_directions = ff6::button(ff6::Button::up) | ff6::button(ff6::Button::down) |
                                            ff6::button(ff6::Button::left) | ff6::button(ff6::Button::right);
    void push_name_key(char key) {
        // Enough for a pasted name and editing commands; bound stale host input.
        if (name_keyboard_.size() < 64) name_keyboard_.push_back(key);
    }
    void name_event(const SDL_Event& event) {
        if (event.type == SDL_EVENT_TEXT_INPUT) {
            if (!event.text.text) return;
            solo_shift_ = false;
            for (const char* p = event.text.text; *p; ++p)
                if (*p >= 32 && *p <= 126) push_name_key(*p);
            return;
        }
        if (event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_KEY_UP) return;
        const bool down = event.type == SDL_EVENT_KEY_DOWN;
        const auto key = event.key.scancode;
        if (key == SDL_SCANCODE_RSHIFT) {
            // Right Shift is normally Start. In naming, a standalone press and
            // release retains that shortcut, but capital-letter chords cannot
            // accidentally confirm a partly entered name.
            if (down && !event.key.repeat)
                solo_shift_ = !(event.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_LSHIFT));
            else if (!down) {
                if (solo_shift_) push_name_key('\t');
                solo_shift_ = false;
            }
            return;
        }
        if (down) {
            solo_shift_ = false;
            if (key == SDL_SCANCODE_BACKSPACE) push_name_key('\b');
            else if ((key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) && !event.key.repeat)
                push_name_key('\r');
        }
    }

    void add(SDL_JoystickID id) {
        Pad* slot = nullptr;
        for (auto& pad : pads_) {
            if (pad.id == id) return;
            if (!pad.handle && !slot) slot = &pad;
        }
        if (!slot) return;
        auto* handle = SDL_OpenGamepad(id);
        if (!handle) return;
        const auto* serial = SDL_GetGamepadSerial(handle);
        // Keep the other player's seat fixed. A serial, when available, also
        // lets two pads return in reverse order. Never persist or log it.
        if (serial && *serial)
            for (auto& pad : pads_)
                if (!pad.handle && pad.serial == serial) slot = &pad;
        slot->handle.reset(handle);
        slot->id = id;
        slot->serial = serial ? serial : "";
        slot->buttons = {};
    }

  public:
    void rescan() {
        for (auto& pad : pads_)
            if (pad.handle && !SDL_GamepadConnected(pad.handle.get())) pad.remove();
        int count = 0;
        auto* ids = SDL_GetGamepads(&count);
        if (ids) {
            for (int i = 0; i < count; ++i) add(ids[i]);
            SDL_free(ids);
        }
    }
    SDL_JoystickID device(std::size_t player) const { return pads_.at(player).id; }
    void set_name_entry(bool value) {
        if (value == name_entry_) return;
        name_entry_ = value;
        name_keyboard_.clear();
        solo_shift_ = false;
        // Keys already held across the boundary must be released before they
        // can act in the next scene, independently of each gamepad.
        keyboard_ = {};
    }
    bool name_entry() const { return name_entry_; }
    std::string_view name_keyboard() const { return name_keyboard_; }
    void begin_frame() {
        keyboard_.pressed = 0;
        for (auto& pad : pads_) pad.buttons.pressed = 0;
    }
    void handle(const SDL_Event& event) {
        switch (event.type) {
        case SDL_EVENT_GAMEPAD_ADDED:
            add(event.gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
        case SDL_EVENT_GAMEPAD_REMAPPED:
            for (auto& pad : pads_) {
                if (pad.id != event.gdevice.which) continue;
                if (event.type == SDL_EVENT_GAMEPAD_REMOVED) pad.remove();
                else pad.buttons = {};
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            for (auto& pad : pads_) {
                if (pad.id != event.gbutton.which) continue;
                for (const auto& binding : scene_bindings)
                    if (event.gbutton.button == binding.pad)
                        pad.buttons.edge(binding.button, event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
            }
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (name_entry_) name_event(event);
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (name_entry_) name_event(event);
            if (!event.key.repeat)
                for (const auto& binding : scene_bindings)
                    if (event.key.scancode == binding.key &&
                        (!name_entry_ || (ff6::button(binding.button) & name_directions)))
                        keyboard_.edge(binding.button, event.type == SDL_EVENT_KEY_DOWN);
            break;
        }
    }
    ff6::Buttons exploration_stick() const {
        const auto& pad = pads_[0];
        if (!pad.handle || pad.stick_blocked) return 0;
        return ff6::walk_stick(SDL_GetGamepadAxis(pad.handle.get(), SDL_GAMEPAD_AXIS_LEFTX),
                               SDL_GetGamepadAxis(pad.handle.get(), SDL_GAMEPAD_AXIS_LEFTY));
    }
    void sample(bool active) {
        auto keyboard = mapped_buttons(nullptr, scene_bindings);
        if (name_entry_) keyboard &= name_directions;
        keyboard_.sample(keyboard, active);
        if (!active) {
            name_keyboard_.clear();
            solo_shift_ = false;
        }
        for (auto& pad : pads_) {
            if (!active || pad.buttons.joining) pad.stick_blocked = true;
            if (active && pad.handle && pad.stick_blocked &&
                !ff6::walk_stick(SDL_GetGamepadAxis(pad.handle.get(), SDL_GAMEPAD_AXIS_LEFTX),
                                 SDL_GetGamepadAxis(pad.handle.get(), SDL_GAMEPAD_AXIS_LEFTY)))
                pad.stick_blocked = false;
            pad.buttons.sample(mapped_buttons(pad.handle.get(), scene_bindings, false), active);
        }
    }
    ff6::Buttons buttons(std::size_t player) const {
        const auto& pad = pads_.at(player).buttons;
        const auto keys = player ? 0 : keyboard_.held | keyboard_.taps;
        return static_cast<ff6::Buttons>(pad.held | pad.taps | keys);
    }
    ff6::Buttons fresh() const {
        return static_cast<ff6::Buttons>(keyboard_.pressed | pads_[0].buttons.pressed |
                                         pads_[1].buttons.pressed);
    }
    void consumed() {
        name_keyboard_.clear();
        keyboard_.taps = 0;
        for (auto& pad : pads_) pad.buttons.taps = 0;
    }
    void suppress_held() {
        name_keyboard_.clear();
        solo_shift_ = false;
        keyboard_.suppress();
        for (auto& pad : pads_) {
            pad.buttons.suppress();
            pad.stick_blocked = true;
        }
    }
};
