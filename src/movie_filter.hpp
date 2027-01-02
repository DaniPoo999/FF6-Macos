#pragma once

#include "ff6/video.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// The Suite CT4F checkpoint is trained for one complete PS1 picture per tile.
namespace ff6::fmv {
inline constexpr int width = 320, height = 240, pixels = width * height;
inline constexpr int cell = 4, columns = width / cell, rows = height / cell;
inline constexpr int missing = 32767;
using Plane = std::vector<float>;
struct Motion { int x, y; };
struct Picture {
    Plane light, dots;
    Picture(const std::uint8_t* bgra, std::size_t stride);
};
using Window = std::array<std::shared_ptr<const Picture>, 5>;

void smooth(float* plane, unsigned w, unsigned h);
void align(const Picture& center, const Picture& other, Motion* motion, float* warped);

class Filter {
    Plane luma_, chroma_, confidence_;
    std::array<std::vector<Motion>, 4> motion_;
    std::array<Plane, 4> warped_;
    Plane base_;
  public:
    Filter();
    // NHWC. Output channels may be padded to the accelerator's alignment.
    void prepare(const Window& pictures, float* input);
    std::shared_ptr<FrameBuffer> finish(const float* input, const float* prediction,
                                        std::size_t pixel_stride, std::size_t row_stride);
};
} // namespace ff6::fmv
