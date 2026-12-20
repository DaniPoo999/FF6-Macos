#pragma once
#include "ff6/raster.hpp"
#include "ff6/video.hpp"
#include "presentation.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <memory>
#include <optional>

namespace presentation {
void copy_game_pixels(const ff6::CanonicalFrame& source, ff6::FrameBuffer& output);

struct Status {
    bool metal{};
    Mode requested{}, effective{};
    float potential{1}, current{1};
    std::uint64_t presented{}, coalesced{};
    double gpu_p95_ms{};
    std::string error;
};
// On fast variable-refresh displays, target the next 60 Hz boundary.
// Use the SDL tick epoch for both timestamps. Zero means present ASAP
// (including untimed frames and missed deadlines).
inline bool paced_display(double fastest, double slowest) {
    return fastest > 0 && fastest < 1.0 / 60.0 && fastest < slowest;
}
inline constexpr double presentation_period = 1.0 / 60.0;
inline double presentation_delay(std::uint64_t next_tick_ns, std::uint64_t now_ns,
                                 double fastest, double slowest) {
    if (!paced_display(fastest, slowest) || next_tick_ns <= now_ns)
        return 0;
    const auto left = static_cast<double>(next_tick_ns - now_ns) * 1e-9;
    if (left > presentation_period + 1e-9) return 0;
    // A picture finishing just before the tick can still miss the compositor
    // cutoff. Reserve a quarter refresh (at most 1/8 tick) for that handoff.
    // Always offset the game deadline, never the preceding presentation.
    return left + std::min(fastest / 4, presentation_period / 8);
}

// All timestamps are seconds on Metal's host clock. Re-space the three
// drawable slots after a miss, then allow up to two buffers to drain.
struct PresentationCadence {
    enum class Timing { immediate, absolute, relative, draining };
    double recover_until{};
    double last_target{}, last_shown{};

    void completed(Timing scheduled, double target, double gpu_end) {
        // A minimum-duration presentation did not request the absolute
        // deadline. Counting it as late keeps a full queue in recovery.
        if (scheduled == Timing::absolute && target > 0 && gpu_end > target)
            recover_until = gpu_end + 3 * presentation_period;
    }
    void displayed(double target, double shown) {
        // Only recovery drawables report back. Zero means the picture never
        // appeared. Ignore stale feedback, including from earlier recoveries.
        if (target > last_target && shown > last_shown &&
            target > recover_until - 3 * presentation_period) {
            last_target = target;
            last_shown = shown;
        }
    }
    Timing timing(double target, double now) const {
        if (target <= now) return Timing::immediate;
        if (now < recover_until) return Timing::relative;
        // Within half a tick of the deadline the normal schedule already
        // leaves that much space. A short minimum could pull the next frame
        // forward and create a second hitch when absolute scheduling resumes.
        const bool caught_up = last_target > recover_until - 3 * presentation_period &&
                               last_shown - last_target <= presentation_period / 2;
        if (!caught_up && recover_until > 0 && now < recover_until + 2 * presentation_period)
            return Timing::draining;
        return Timing::absolute;
    }
};
class Backend {
  public:
    virtual ~Backend() = default;
    // Seconds on the display's host clock. Immediate backends have no target.
    virtual double presentation_time(std::uint64_t) const { return 0; }
    virtual void present(const ff6::FrameBuffer& frame, Settings settings,
                         std::uint64_t next_tick_ns, bool new_movie_sample) = 0;
    virtual void overlay(const std::string& text) = 0;
    virtual Status status() const = 0;
};
#ifdef __APPLE__
std::unique_ptr<Backend> make_metal_backend(SDL_Window* window,
                                          const std::filesystem::path& library);
#endif
class GamePresenter {
  public:
    GamePresenter(SDL_Window* window, const std::filesystem::path& library,
                  std::filesystem::path preferences, std::optional<Mode> initial = {},
                  bool persist = true, std::unique_ptr<Backend> backend = {});
    ~GamePresenter();
    void select(Mode mode, bool save = false);
    Settings settings() const { return settings_; }
    void configure(Settings settings, bool save = true);
    void present(const ff6::FrameBuffer& frame, const std::string& notice = {},
                 std::uint64_t next_tick_ns = 0);
    void present_movie(const ff6::FrameBuffer& frame, std::uint64_t next_refresh_ns = 0,
                       bool new_sample = false);
    double movie_presentation_time(std::uint64_t next_refresh_ns) const {
        return next_refresh_ns ? backend_->presentation_time(next_refresh_ns) : 0;
    }
    Status status() const;
  private:
    SDL_Window* window_;
    std::filesystem::path preferences_;
    std::unique_ptr<Backend> backend_;
    Settings settings_;
    Mode requested_{}, effective_{};
    bool persist_;
    std::uint64_t notice_until_{};
    std::string failure_;
    void fallback(const std::string& error);
    void render(const ff6::FrameBuffer& frame, Settings profile, std::uint64_t next_tick_ns,
                bool new_movie_sample);
};
} // namespace presentation
