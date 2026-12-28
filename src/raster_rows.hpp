#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#endif

namespace ff6::detail {
// Divide only at logical row boundaries. A high-resolution pixel row may
// depend on the first subrow of its parent, never on a preceding band.
// All inputs must be ready before entry, and each band owns its scratch.
template<unsigned MaxBands = 16, class Draw>
void render_rows(unsigned width, unsigned height, unsigned scale, const Draw& draw) {
#ifdef __APPLE__
    static_assert(MaxBands > 0);
    constexpr unsigned min_pixels = 160 * 1024;
    if (std::size_t{width} * height * scale * scale >= min_pixels && height >= 16) {
        const auto bands = std::min(MaxBands, height / 4);
        std::array<std::exception_ptr, MaxBands> errors{};
        auto run = [&](std::size_t index) noexcept {
            const auto i = static_cast<unsigned>(index);
            try {
                draw(height * i / bands, height * (i + 1) / bands);
            } catch (...) {
                errors[i] = std::current_exception();
            }
        };
        // Synchronous dispatch inherits the caller's QoS. Never let a C++
        // exception cross the callback or expose a partially rendered frame.
        dispatch_apply_f(bands, nullptr, &run, [](void* context, std::size_t i) {
            (*static_cast<decltype(run)*>(context))(i);
        });
        for (const auto& error : errors)
            if (error) std::rethrow_exception(error);
        return;
    }
#else
    (void)width;
    (void)scale;
#endif
    draw(0, height);
}
} // namespace ff6::detail
