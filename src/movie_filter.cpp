// Fixed 320x240 CT4F path adapted from Video Enhancement Suite, engine/native/net.hpp.
#include "movie_filter.hpp"
#include <dispatch/dispatch.h>
#include <algorithm>
#include <cmath>
#include <exception>

namespace ff6::fmv {
namespace {
int bound(int n, int size) { return std::clamp(n, 0, size - 1); }

// Chroma samples are centered between their four luma samples.
Plane enlarge(const Plane& color, int w, int h) {
    Plane result(static_cast<std::size_t>(w * h * 8));
    auto* dest = result.data();
    const auto* src = color.data();
    for (int y = 0; y < 2 * h; ++y) {
        const int row = y / 2 * w, near = bound(y / 2 + (y % 2 ? 1 : -1), h) * w;
        for (int x = 0; x < 2 * w; ++x) {
            const int a = x / 2, b = bound(a + (x % 2 ? 1 : -1), w);
            for (int c = 0; c < 2; ++c)
                *dest++ = .5625f * src[2*(row+a)+c] + .1875f * (src[2*(row+b)+c] +
                          src[2*(near+a)+c]) + .0625f * src[2*(near+b)+c];
        }
    }
    return result;
}

// Sum absolute local means across channels, with replicated edges. A mean
// of absolute differences would reject useful history around fine texture.
Plane local_error(const float* image, int channels, int radius) {
    const int stride = width + 2 * radius + 1, size = 2 * radius + 1;
    std::vector<double> table(static_cast<std::size_t>(stride * (height + size)));
    auto* t = table.data();
    Plane result(pixels);
    for (int c = 0; c < channels; ++c) {
        for (int y = 0; y < height + 2 * radius; ++y) {
            double sum = 0;
            const auto* row = image + bound(y - radius, height) * width * channels;
            for (int x = 0; x < stride - 1; ++x) {
                sum += row[bound(x - radius, width) * channels + c];
                t[(y+1)*stride+x+1] = t[y*stride+x+1] + sum;
            }
        }
        for (int y = 0; y < height; ++y) {
            const auto* top = t + y * stride;
            const auto* bottom = top + size * stride;
            for (int x = 0; x < width; ++x)
                result.data()[y*width+x] += static_cast<float>(std::abs(bottom[x+size] -
                    top[x+size] - bottom[x] + top[x]) / (size * size));
        }
    }
    return result;
}

Plane continuity(const Motion* motion) {
    Plane mask(pixels, 1);
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            const auto a = motion[y * columns + x];
            bool differs = false;
            int moving = 0;
            for (int j = -1; j <= 1; ++j) {
                for (int i = -1; i <= 1; ++i) {
                    const auto b = motion[bound(y+j, rows) * columns + bound(x+i, columns)];
                    differs |= a.x != b.x || a.y != b.y;
                    const int distance = std::max(std::abs(b.x), std::abs(b.y));
                    if (distance > 0 && distance <= 4) ++moving;
                }
            }
            if (differs && (a.x || a.y || moving >= 3))
                for (int j = 0; j < cell; ++j)
                    std::fill_n(mask.data() + (y * cell + j) * width + x * cell, cell, 0.f);
        }
    }
    const auto average = local_error(mask.data(), 1, 2);
    for (std::size_t i = 0; i < pixels; ++i)
        mask[i] *= std::max(2 * average[i] - 1, 0.f);
    return mask;
}
} // namespace

Picture::Picture(const std::uint8_t* bgra, std::size_t stride) : light(pixels), dots(pixels * 4) {
    Plane blue(pixels / 4), red(pixels / 4);
    for (std::size_t y = 0; y < height; ++y) {
        auto* p = bgra + stride * y;
        for (std::size_t x = 0; x < width; ++x, p += 4) {
            const auto i = y * width + x, j = y / 2 * (width / 2) + x / 2;
            const float value = .299f * p[2] + .587f * p[1] + .114f * p[0];
            light[i] = value;
            dots[4*i] = value / 255;
            blue[j] += (p[0] - value) / (4 * 1.772f);
            red[j] += (p[2] - value) / (4 * 1.402f);
        }
    }
    smooth(light.data(), width, height);
    smooth(blue.data(), width / 2, height / 2);
    smooth(red.data(), width / 2, height / 2);
    Plane color(pixels / 2);
    for (std::size_t j = 0; j < pixels / 4; ++j) {
        color[2*j] = blue[j];
        color[2*j+1] = red[j];
    }
    color = enlarge(color, width / 2, height / 2);
    for (std::size_t i = 0; i < pixels; ++i) {
        dots[4*i+1] = light[i] / 255;
        dots[4*i+2] = color[2*i] / 255;
        dots[4*i+3] = color[2*i+1] / 255;
    }
}

Filter::Filter() : base_(pixels * 2) {
    for (auto& m : motion_) m.resize(columns * rows);
    for (auto& s : warped_) s.resize(pixels * 4);
}

void Filter::prepare(const Window& pictures, float* input) {
    const auto& center = *pictures[2];
    // Each search has private scratch. Never unwind through libdispatch.
    struct Job {
        Filter* filter;
        const Window& frames;
        std::array<std::exception_ptr, 4> errors;
    } job{this, pictures, {}};
    dispatch_apply_f(4, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), &job, [](void* context, std::size_t i) {
        auto& work = *static_cast<Job*>(context);
        constexpr std::size_t order[] = {1, 3, 0, 4};
        try {
            align(*work.frames[2], *work.frames[order[i]], work.filter->motion_[i].data(),
                  work.filter->warped_[i].data());
        } catch (...) { work.errors[i] = std::current_exception(); }
    });
    for (const auto& error : job.errors) if (error) std::rethrow_exception(error);

    const auto& prev = motion_[0];
    const auto lost = std::count_if(prev.begin(), prev.end(), [](Motion v) { return v.x == missing; });
    double difference = 0;
    for (std::size_t i = 0; i < pixels; ++i)
        difference += std::abs(center.light[i] - pictures[1]->light[i]);
    const bool cut = lost > columns * rows * 68 / 100 && difference > pixels * 28;
    const auto whole = continuity(prev.data());
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int i = y * width + x;
            float* p = input + i * 48;
            std::copy_n(center.dots.data() + 4*i, 4, p);
            for (std::size_t j = 0; j < 4; ++j)
                std::copy_n(warped_[j].data() + 4*i, 4, p + 4 + 4*j);
            std::copy_n(p + 2, 2, base_.data() + 2*i);
            const auto v = prev.data()[y/cell * columns + x/cell];
            const bool use = !cut && !luma_.empty() && v.x != missing;
            // Channels 20..47 carry the previous 4x4 luma, 2x2 chroma and counts.
            for (int j = 0; j < 16; ++j)
                p[20+j] = use ? luma_.data()[bound(4*y + j/4 + v.y, height*4) * width*4 +
                    bound(4*x + j%4 + v.x, width*4)] : p[1];
            for (int j = 0; j < 4; ++j) {
                const int at = bound(2*y + j/2 + ((v.y+1)>>1), height*2) * width*2 +
                               bound(2*x + j%2 + ((v.x+1)>>1), width*2);
                for (int c = 0; c < 2; ++c)
                    p[36+2*j+c] = use ? chroma_.data()[2*at+c] : p[2+c];
                p[44+j] = use ? whole.data()[i] * confidence_.data()[at] / 16 : 0;
            }
        }
    }
}

std::shared_ptr<FrameBuffer> Filter::finish(const float* input, const float* prediction,
                                           std::size_t step, std::size_t stride) {
    const auto even = enlarge(base_, width, height);
    auto output = [=](std::size_t i) { return prediction + i / width * stride + i % width * step; };
    auto index = [](std::size_t i, std::size_t j) {
        return (i / width * 2 + j / 2) * width * 2 + i % width * 2 + j % 2;
    };
    Plane delta(pixels * 3), slip(pixels * 3);
    for (std::size_t i = 0; i < pixels; ++i) {
        const auto* p = input + 48*i;
        const auto* q = output(i);
        for (std::size_t c = 0; c < 3; ++c) delta[3*i+c] = p[5+c] - p[1+c];
        for (int j = 0; j < 16; ++j) slip[3*i] += (p[20+j] - q[j]) / 16;
        for (std::size_t j = 0; j < 4; ++j)
            for (std::size_t c = 0; c < 2; ++c)
                slip[3*i+c+1] += (p[36+2*j+c] - q[16+2*j+c] - even[2*index(i,j)+c]) / 4;
    }
    const auto a = local_error(delta.data(), 3, 2), b = local_error(slip.data(), 3, 1);
    luma_.resize(pixels * 16);
    chroma_.resize(pixels * 8);
    confidence_.resize(pixels * 4);
    for (std::size_t i = 0; i < pixels; ++i) {
        const auto* p = input + 48*i;
        const auto* q = output(i);
        const float sure = 20 * std::clamp(1 - 255 * std::max(a[i]/4, b[i]/6), -1.f, 1.f);
        const float hold = .5f + .5f * sure / (1 + std::abs(sure));
        for (std::size_t j = 0; j < 4; ++j) {
            const auto at = index(i, j);
            const float count = hold * 16 * p[44+j], stay = count / (count + 1);
            confidence_[at] = std::min(count + 1, 16.f);
            for (std::size_t c = 0; c < 2; ++c) {
                const float now = even[2*at+c] + q[16+2*j+c];
                chroma_[2*at+c] = now + stay * (p[36+2*j+c] - now);
            }
            for (std::size_t s = 0; s < 4; ++s) {
                const auto y = j/2*2 + s/2, x = j%2*2 + s%2, k = y*4+x;
                const auto n = (i/width*4 + y)*width*4 + i%width*4 + x;
                luma_[n] = q[k] + stay * (p[20+k] - q[k]);
            }
        }
    }
    auto frame = std::make_shared<FrameBuffer>(4 * width, 4 * height, 0);
    const auto color = enlarge(chroma_, 2 * width, 2 * height);
    auto byte = [](float v) {
        if (!std::isfinite(v)) throw std::runtime_error("Invalid movie prediction");
        return static_cast<std::uint32_t>(std::nearbyint(std::clamp(v, 0.f, 255.f)));
    };
    for (std::size_t i = 0; i < pixels * 16; ++i) {
        const float y = 255 * luma_[i], cb = 255 * color[2*i], cr = 255 * color[2*i+1];
        frame->rgba[i] = (byte(y + 1.402f * cr) << 24) |
            (byte(y - .3437f * cb - .7143f * cr) << 16) | (byte(y + 1.772f * cb) << 8) | 255U;
    }
    return frame;
}
} // namespace ff6::fmv
