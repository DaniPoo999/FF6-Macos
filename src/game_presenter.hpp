#pragma once
#include "ff6/video.hpp"
#include "presentation.hpp"
#include <SDL3/SDL.h>
#include <memory>
#include <optional>

namespace presentation {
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
// (including untimed frames, missed deadlines and movie playback).
inline bool paced_display(double fastest, double slowest) {
    return fastest > 0 && fastest < 1.0 / 60.0 && fastest < slowest;
}
inline double presentation_delay(std::uint64_t next_tick_ns, std::uint64_t now_ns) {
    constexpr double period = 1.0 / 60.0;
    if (next_tick_ns <= now_ns)
        return 0;
    const auto left = static_cast<double>(next_tick_ns - now_ns) * 1e-9;
    return left <= period + 1e-9 ? left : 0;
}
class Backend {
  public:
    virtual ~Backend() = default;
    virtual void present(const ff6::FrameBuffer& frame, Settings settings,
                         std::uint64_t next_tick_ns) = 0;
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
    void present_movie(const ff6::FrameBuffer& frame);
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
    void render(const ff6::FrameBuffer& frame, Settings profile, std::uint64_t next_tick_ns = 0);
};
} // namespace presentation
