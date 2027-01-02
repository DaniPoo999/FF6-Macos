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

    // macOS can keep adjusting current headroom for several seconds
    // after HDR is disabled. Only an active HDR image depends on it.
    float render_headroom() const { return effective == Mode::hdr ? current : 1.0F; }
};
// On fast variable-refresh displays, target the next 60 Hz boundary.
// Use the SDL tick epoch for both timestamps. Zero means present ASAP
// (including untimed frames and missed deadlines).
inline bool paced_display(double fastest, double slowest) {
    return fastest > 0 && fastest < 1.0 / 60.0 && fastest < slowest;
}
inline constexpr double presentation_period = 1.0 / 60.0;
// ProMotion can report a fixed interval for one tick mid-scroll. Keep the
// last real range for that tick so we don't resize the drawable pool and
// discard the current deadline. A substituted reading never renews it.
struct RefreshRange {
    std::uint32_t display{};
    std::uint64_t measured_ns{};
    double minimum{}, maximum{};

    double observe(std::uint32_t id, std::uint64_t now_ns, double fastest, double slowest) {
        constexpr std::uint64_t grace_ns = 25'000'000; // 1.5 game ticks
        if (id && id == display && fastest == minimum && slowest == fastest &&
            now_ns >= measured_ns && now_ns - measured_ns <= grace_ns)
            return maximum;
        if (id && paced_display(fastest, slowest))
            *this = {id, now_ns, fastest, slowest};
        else
            *this = {};
        return slowest;
    }
};
// On fast variable-refresh displays a dormant layer can lose the first
// moving pictures. Reuse its last texture at 3 Hz while ticks are running.
inline bool idle_refresh_due(bool paced, std::uint64_t next_tick_ns, std::uint64_t last_tick_ns) {
    return paced && next_tick_ns > last_tick_ns && next_tick_ns - last_tick_ns >= 1'000'000'000 / 3;
}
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

// A 60 Hz deadline can slowly drift across a fast display's refresh
// boundary even when every picture is ready. If several presentations
// land right on that edge, spend half the handoff margin once. Keep the
// game clock as the reference so display jitter never feeds back into it.
struct PresentationPhase {
    double previous{}, sampled{};
    unsigned consecutive{};
    bool delayed{};
    static constexpr unsigned threshold = 4;
    double advance(double target) {
        const double delta = target - previous;
        if (target <= 0 || delta < presentation_period * 0.9 || delta > presentation_period * 1.1) {
            consecutive = 0;
            sampled = target - presentation_period / 2;
        }
        previous = target;
        return consecutive == threshold ? presentation_period / 16 : 0;
    }
    void displayed(double target, double shown) {
        if (previous <= 0 || target <= sampled || target > previous ||
            previous - target > 2.5 * presentation_period || consecutive == threshold) return;
        if (target - sampled > 1.5 * presentation_period) consecutive = 0;
        sampled = target;
        constexpr double edge = presentation_period / 32;
        // On the 120 Hz path a queued picture can land on the same
        // refresh boundary one or two slots later. An isolated late
        // frame must still break a run of on-time observations.
        const auto near = [&](double offset) {
            return shown > 0 && shown >= target + offset - edge && shown <= target + offset + edge;
        };
        const bool queued = near(presentation_period / 2) || near(presentation_period);
        if (queued != delayed) consecutive = 0;
        delayed = queued;
        consecutive = queued || near(0) ? consecutive + 1 : 0;
    }
};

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
    bool settings_unsaved() const { return settings_unsaved_; }
    void present(const ff6::FrameBuffer& frame, const std::string& notice = {},
                 std::uint64_t next_tick_ns = 0, bool menu_composite=false);
    void present_movie(const ff6::FrameBuffer& frame, std::uint64_t next_refresh_ns = 0,
                       bool new_sample = false, const std::string& notice = {});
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
    bool settings_unsaved_ = false;
    std::uint64_t settings_notice_until_{};
    std::uint64_t notice_until_{};
    std::string failure_;
    void fallback(const std::string& error);
    void update_notice(const std::string& notice, bool movie);
    void render(const ff6::FrameBuffer& frame, Settings profile, std::uint64_t next_tick_ns,
                bool new_movie_sample);
};
} // namespace presentation
