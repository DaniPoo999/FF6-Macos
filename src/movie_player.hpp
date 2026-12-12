#pragma once
#include "ff6/ending_finale.hpp"
#include "ff6/input.hpp"
#include "ff6/video.hpp"
#include <filesystem>
#include <memory>

namespace ff6 {
// The credits and final song finish before the silent card and starfield.
// Take only fresh presses from the host, never the field's retained taps.
constexpr bool play_after_credits(TheEndPhase phase, Buttons pressed) {
    return (phase == TheEndPhase::silence || phase == TheEndPhase::stars ||
            phase == TheEndPhase::hold) &&
           (held(pressed, Button::a) || held(pressed, Button::start));
}
constexpr bool skip_movie(Buttons pressed) {
    return held(pressed, Button::a) || held(pressed, Button::b) || held(pressed, Button::start);
}
class MoviePlayer {
  public:
    virtual ~MoviePlayer() = default;
    // Return false on end or failure so a movie can never block game startup.
    virtual bool update(bool active, bool muted) = 0;
    virtual const FrameBuffer& frame() const = 0;
};
std::unique_ptr<MoviePlayer> open_movie(const std::filesystem::path& path);
} // namespace ff6
