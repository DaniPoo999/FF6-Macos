#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace presentation {
enum class Mode : std::uint32_t { off, sdr, hdr };
Mode next(Mode mode);
Mode parse(std::string_view text);
const char* name(Mode mode);
struct Settings {
    bool enabled{true};
    Mode shader{Mode::hdr};
    bool curvature{true};
    bool aspect_4_3{true};
    float curvature_strength{0.25F}, sharpness{0.6F}, scanlines{0.85F};
    float phosphor_size{1}, phosphor_strength{0.85F}, glow{0.04F}, brightness{1};
    bool adaptive{false}; // Scene framing is independent of the CRT filter.
    bool improved_smoothness{false}; // Independent visual interpolation, any display mode.
    bool blurred_menu{false};
    // Classic CRT keeps its original raster and native menu transitions.
    bool supports_hd_and_blur() const { return adaptive || !enabled; }
    bool effective_blurred_menu() const { return blurred_menu && supports_hd_and_blur(); }
    unsigned world_resolution{1}; // 1× original, 2–4× genuine terrain render resolution.
    unsigned effective_world_resolution() const { return supports_hd_and_blur() ? world_resolution : 1U; }
    Mode mode() const { return enabled ? shader : Mode::off; }
    void set_mode(Mode value) {
        enabled = value != Mode::off;
        if (enabled) shader = value;
    }
    bool operator==(const Settings&) const = default;
};
Settings sanitized(Settings settings);
Settings load_settings(const std::filesystem::path& folder);
void save_settings(const std::filesystem::path& folder, Settings settings);
Mode load_preference(const std::filesystem::path& folder);
void save_preference(const std::filesystem::path& folder, Mode mode);

struct Viewport { float x{}, y{}, width{}, height{}; };
Viewport fit(int width, int height, bool aspect_4_3 = false);
// The original 4:3 image has non-square logical pixels (7:6).
std::uint16_t adaptive_width(int width, int height);
std::uint16_t adaptive_height(int width, int height);
Viewport fit_frame(int width, int height, Settings profile, int source_width, int source_height);
// A menu can supply 2× even over a 1× field. Measure the actual publication,
// never the requested terrain resolution. Logical heights 224–262 at 1–4×
// occupy disjoint ranges. The 240-line movie stays at 1×.
constexpr unsigned raster_scale(unsigned height) {
    const unsigned scale = height / 224;
    return scale >= 2 && scale <= 4 && height % scale == 0 && height / scale <= 262 ? scale : 1;
}
inline float crt_display_scale(Viewport viewport, unsigned height) {
    return height ? viewport.height / static_cast<float>(height / raster_scale(height)) : 0.F;
}
float detail(float scale);
float headroom(float value);
Mode effective(Mode requested, bool metal, float potential, float current);
float target_gain(float scale, float current, Settings settings = {});
float hdr_detail(float scale, float gain, Settings settings = {});
float approach_gain(float previous, float target, float seconds);
std::vector<std::uint8_t> unpack(std::span<const std::uint32_t> pixels);

// Explicitly matches Metal's constant buffer (all offsets are 32-bit scalars).
struct alignas(16) Uniforms {
    Viewport viewport;
    std::uint32_t mode{};
    float gain{1}, headroom{1}, detail{1};
    float curvature{}, sharpness{0.6F}, scanlines{0.85F}, phosphor_size{1};
    float phosphor_strength{0.85F}, glow{0.04F}, brightness{1}, edge_scale{};
    std::uint32_t edge_start{}, edge_count{};
    float grille_width{}; // Source pixels per 480 triads at 1×. Zero uses the full image.
    float raster_scale{1};
};
static_assert(sizeof(Uniforms) == 80);
Uniforms uniforms(Viewport viewport, Mode mode, float current, float gain, Settings settings,
                  unsigned source_height = 224);
using RGB = std::array<float, 3>;
float srgb_to_linear(float signal);
// Independent scalar reference for GPU tests and white-field calibration.
RGB reference_pixel(std::span<const std::uint32_t> source, float x, float y,
                    const Uniforms& uniforms, int width = 256, int height = 224);
} // namespace presentation
