#pragma once
#include "sdl_input.hpp"
#include <memory>
#include <string>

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

        void remove() {
            handle.reset();
            id = 0;
            buttons = {};
        }
    };
    std::array<Pad, 2> pads_;
    Source keyboard_;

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
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (!event.key.repeat)
                for (const auto& binding : scene_bindings)
                    if (event.key.scancode == binding.key)
                        keyboard_.edge(binding.button, event.type == SDL_EVENT_KEY_DOWN);
            break;
        }
    }
    void sample(bool active) {
        keyboard_.sample(mapped_buttons(nullptr, scene_bindings), active);
        for (auto& pad : pads_)
            pad.buttons.sample(mapped_buttons(pad.handle.get(), scene_bindings, false), active);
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
        keyboard_.taps = 0;
        for (auto& pad : pads_) pad.buttons.taps = 0;
    }
    void suppress_held() {
        keyboard_.suppress();
        for (auto& pad : pads_) pad.buttons.suppress();
    }
};
