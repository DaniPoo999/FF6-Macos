#pragma once
#include "ff6/ending_finale.hpp"
#include "ff6/input.hpp"
#include "ff6/video.hpp"
#include <cstdint>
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

// Both films are about 10 dB louder than the title and Prelude in either
// soundtrack. Keep the disc dynamics, including their authored silent tails.
inline constexpr float movie_gain = 0.3125f;
// A manual cut can land on any sample. Ease out on host time, independent
// of the 15 Hz picture cadence, then allow one short interval at silence.
inline constexpr std::uint64_t movie_release_ms = 40;
inline constexpr std::uint64_t movie_skip_ms = movie_release_ms + 10;
constexpr float movie_skip_gain(std::uint64_t elapsed_ms) {
    if (elapsed_ms >= movie_release_ms) return 0.0f;
    const float t = static_cast<float>(elapsed_ms) / movie_release_ms;
    return movie_gain * (1.0f - t) * (1.0f - t) * (1.0f + 2.0f * t);
}
enum class MovieIssue { none, damaged, playback, stalled };
class MoviePlayer {
  public:
    virtual ~MoviePlayer() = default;
    // Return false on end or failure so a movie can never block game startup.
    // Zero uses the current media position for immediate presentation.
    virtual bool update(bool active, bool muted, double display_time = 0, bool skip = false) = 0;
    virtual bool skipping() const = 0;
    virtual MovieIssue issue() const = 0;
    // Consecutive samples may have identical pixels, especially during fades.
    virtual bool new_sample() const = 0;
    virtual const FrameBuffer& frame() const = 0;
};
std::unique_ptr<MoviePlayer> open_movie(const std::filesystem::path& path, MovieIssue* issue = nullptr);
} // namespace ff6
