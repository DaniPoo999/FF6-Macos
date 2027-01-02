#pragma once

#include "movie_filter.hpp"
#include <filesystem>

namespace ff6::fmv {
// One instance per clip. AVPlayer owns the clock, audio and native fallback.
class Enhancer {
    struct State;
    std::shared_ptr<State> state_;
  public:
    explicit Enhancer(const std::filesystem::path& movie);
    ~Enhancer();
    Enhancer(const Enhancer&) = delete;
    Enhancer& operator=(const Enhancer&) = delete;
    bool pending() const;
    std::shared_ptr<const FrameBuffer> take(std::int64_t sample);
};
} // namespace ff6::fmv
