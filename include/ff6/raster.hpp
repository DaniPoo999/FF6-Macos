#pragma once
#include "ff6/video.hpp"
#include <optional>
#include <memory>

namespace ff6 {
// Canonical colors precede display scaling and RGB8 conversion. Bit 15 is invalid.
using Rgb555 = std::uint16_t;
enum class ColorBlend { none, add, subtract, average, half_difference };
Rgb555 blend_color(Rgb555 base, Rgb555 operand, ColorBlend operation);
// Optional linear five-bit projection used by the Mesen comparison profile.
// Keep this separate: other display profiles retain more brightness precision.
Rgb555 quantize_intensity_rgb555(Rgb555 color, std::uint8_t intensity);

// Resolve the operand plane before blending. Absence is distinct from black.
struct CompositeBlend {
    ColorBlend covered = ColorBlend::none, uncovered = ColorBlend::none;
    bool operator==(const CompositeBlend&) const = default;
};
// With an absent secondary image, use full-strength color math. A fixed
// operand remains present even where no secondary image covers the pixel.
constexpr CompositeBlend composite_blend(bool subtract, bool halve, bool fixed_operand) {
    const auto full = subtract ? ColorBlend::subtract : ColorBlend::add;
    const auto half = subtract ? ColorBlend::half_difference : ColorBlend::average;
    return {halve ? half : full, halve && fixed_operand ? half : full};
}
struct RasterCoverage {
    bool visible = true, operand = false;
};
// Signed remainders in 1/256 pixel units. The integer anchor, including
// the original rounding of each separate term, remains authoritative.
struct SpriteMotion {
    std::int16_t x = 0, y = 0;
    bool operator==(const SpriteMotion&) const = default;
};
struct RasterLine {
    std::int32_t offset_x = 0, offset_y = 0;
    std::uint16_t left = 0, right = 256; // Half-open destination clip.
    ColorBlend blend = ColorBlend::none;
    Rgb555 operand = 0;
    bool enabled = true; // Suppress both visible and operand coverage for this row.
    std::optional<RasterCoverage> coverage = std::nullopt; // Absent inherits the layer's coverage.
    // Hold a source row and repeat horizontally sampled texels before clipping,
    // priority and color math. Coordinates remain in destination space before
    // adding this row's scroll offsets; objects have independent sampling.
    std::uint8_t sample_width = 1;
    std::optional<std::int32_t> sample_row = std::nullopt;
    std::optional<std::array<std::int16_t,2>> adaptive_clip{}; // actual signed effect aperture
    // Signed source offsets, opposite to sprite movement. They do not
    // change the destination clip or the authored integer sample.
    SpriteMotion battle_scroll{};
    bool battle_page_edge = false; // Both pages exchange this row when scrolling up a source pixel.
};
struct RasterCell {
    std::uint32_t tile = 0, palette = 0;
    std::uint16_t depth = 1; // Larger depth wins; first submitted wins ties.
    bool flip_x = false, flip_y = false;
    // A retained resource may not have an owner yet. Reject when sampled;
    // keeping an off-screen unknown is distinct from inventing a blank tile.
    bool available = true;
};
// A genuine next palette anchor with a fractional phase (1/128). Only
// presentation reads this metadata; the native indexed color stays intact.
struct PaletteTween {
    std::array<Rgb555,16> next{};
    std::uint8_t weight=0;
};
struct ColorTween { Rgb555 next=0; std::uint8_t weight=0; };
// Alternate glyphs for one meter in a battle text canvas. The native
// cells stay intact. The two samples differ only at the moving edge.
struct BattleGaugeTiles {
    unsigned first = 0;
    std::array<std::uint8_t, 6> lower{}, upper{};
    std::uint8_t palette = 0, fraction = 0; // 1/256 of a pixel
    std::uint8_t length = 6; // A complete readout or just the changing command glyph.
};
enum class AdaptiveTileMode { none, clipped, continued, mirrored, mirrored_full, periodic_full, finite_effect };
// Optional presentation-only terrain assembled from locally decoded scene art.
// Center starts at column 16; the ordinary 256-wide source stays authoritative.
struct AdaptiveGroundArt {
    std::vector<RasterCell> cells; // 64 x 32
    std::vector<Tile> tiles;
    bool laid_floor=false;
    bool enemy_side=false; // Side-only copied-monster cells in a signed 512-dot page.
};
struct TileLayer {
    std::uint16_t columns = 0, rows = 0;
    std::vector<RasterCell> cells;
    std::vector<Tile> tiles;
    std::vector<std::array<Rgb555, 16>> palettes;
    std::vector<RasterLine> lines;
    bool wrap_x = true, wrap_y = true;
    bool visible = true, operand = false;
    bool clip_operand = true; // False keeps operand coverage outside visible row clips.
    CompositeBlend mix;
    // Presentation-only horizontal remapping. Original renderer uses none.
    AdaptiveTileMode adaptive_mode = AdaptiveTileMode::none;
    int adaptive_margin = 0;
    std::optional<std::array<std::uint8_t,16>> adaptive_menu_pattern;
    std::optional<AdaptiveTileMode> adaptive_battle_preference{};
    std::optional<std::uint8_t> adaptive_battle_ground{};
    std::shared_ptr<const AdaptiveGroundArt> adaptive_ground_art{};
    // Optional fraction of one vertical texel, in 1/128 steps. Only the
    // opening town requests this. The alternate composite is presented at
    // RGB8 precision, so palette index zero and color math stay correct.
    std::uint8_t adaptive_vertical_fraction = 0;
    std::optional<std::vector<std::array<Rgb555,16>>> adaptive_next_palettes{}; // actual next caption palette
    std::vector<PaletteTween> presentation_palettes{};
    std::uint8_t presentation_horizontal_fraction=0;
    std::uint8_t presentation_x=0,presentation_y=0;
    std::int8_t presentation_dx=1,presentation_dy=1;
    // Group these with the small presentation fields to keep the layer compact.
    bool adaptive_aperture_fill=false; // 240 painted dots aligned to the original battle clip
    // End of a densely painted battle surface in source pixels. The rest of
    // the retained map may be empty even when the picture fills the field.
    std::uint16_t adaptive_surface_height=0;
    std::optional<std::vector<RasterCell>> presentation_next_cells{};
    std::vector<BattleGaugeTiles> battle_gauges{};
};
// Signed remainder after rounding a fractional turn to the native ray.
// Units are 1/256 of a coefficient unit, relative to sample_origin_x.
struct AffineRemainder {
    std::int8_t x = 0, y = 0, dx = 0, dy = 0;
};
struct AffineLine {
    // Source position at destination x=0, followed by the per-pixel increment.
    // All four values have eight fractional bits. Negative fractions floor.
    std::int32_t source_x = 0, source_y = 0, step_x = 256, step_y = 0;
    std::uint16_t left = 0, right = 256;
    bool enabled = true;
    std::optional<RasterCoverage> coverage = std::nullopt;
    std::uint8_t sample_width = 1;
    std::int32_t sample_origin_x = 0; // Preserve original mosaic phase in a wider viewport.
    // Optional midpoint between two actual affine source rows, used only
    // for the held 60 Hz interval of adaptive Mode 7 credits.
    std::optional<std::array<std::int32_t,2>> adaptive_vertical_blend_y{};
    // HD terrain can use the full turn precision. A change of projection
    // origin breaks vertical interpolation even when coverage stays constant.
    std::optional<AffineRemainder> presentation_turn{};
    bool projection_break_before = false;
};
struct AffineLayer {
    // Ordinary row-major tile identities and eight-bit indexed texels. Neither
    // the layout nor the tile pool is a device memory image.
    std::uint16_t columns = 0, rows = 0, depth = 1;
    std::vector<std::uint32_t> cells;
    std::vector<Tile> tiles;
    std::array<Rgb555, 256> colors{};
    std::vector<AffineLine> lines;
    bool wrap_x = true, wrap_y = true;
    bool visible = true, operand = false, clip_operand = true;
    CompositeBlend mix;
    bool adaptive_battle_effect=false;
    std::array<PaletteTween,16> presentation_palettes{};
    // Translation of the already published camera only; never filter static
    // subtexel projection coefficients. A genuine neighboring source sample.
    std::uint8_t presentation_x=0,presentation_y=0;
    std::int8_t presentation_dx=1,presentation_dy=1;
    std::optional<std::array<std::uint8_t,16>> presentation_water_phase{};
};
struct ParticleMotion {
    std::uint16_t x=0,y=0,dx=0,dy=0; // original 8.8 coordinates and per-visit velocity
};
// Render-only escape trajectory. The native object coordinate still wraps
// at its nine-bit boundary. The shared displacement and bounds describe the
// complete fleeing participant, including its armor/shadow.
struct AdaptiveEscapeMotion {
    std::int32_t unwrapped_x=0, displacement=0, initial_left=0, initial_right=0;
    std::uint16_t native_distance=0;
};
struct RasterSprite {
    std::int32_t x = 0, y = 0;
    std::uint16_t width = 0, height = 0, depth = 1;
    Bytes pixels; // Row-major palette indices, zero transparent.
    std::array<Rgb555, 16> colors{};
    bool flip_x = false, flip_y = false;
    CompositeBlend mix;
    bool allow_color_effect = true;
    std::optional<Bytes> adaptive_pixels{}; // uncut horizontally, presentation only
    std::uint16_t adaptive_repeat_x=0; // environmental particle period; zero for finite artwork
    std::optional<ParticleMotion> adaptive_particle_motion{};
    std::optional<AdaptiveEscapeMotion> adaptive_escape{};
    PaletteTween presentation_palette{};
    std::uint8_t presentation_x=0,presentation_y=0;
    std::int8_t presentation_dx=1,presentation_dy=1;
    SpriteMotion battle_motion{};
    // Retain the origin used to place each piece, including mounted actors.
    // Screen-space objects such as the event timer have no field plane.
    std::uint8_t field_plane = 0, field_fraction_x = 0, field_fraction_y = 0;
    bool field_stride = false; // Pieces of the manually moving leader.
};
// Replace ordinary layer/composite blending with a fixed color effect on a
// completed row. Transparent backdrop participation is explicitly selected.
struct RasterColorEffect {
    Rgb555 operand = 0;
    ColorBlend operation = ColorBlend::none;
    bool include_backdrop = false;
};
struct SpriteLine {
    std::uint16_t left = 0, right = 256;
    bool enabled = true;
    std::optional<RasterCoverage> coverage = std::nullopt;
};
struct SpriteLayer {
    // First opaque sprite wins the object plane, independently of its depth
    // against backgrounds. Depth must never reorder overlapping objects.
    std::vector<RasterSprite> sprites;
    std::vector<SpriteLine> lines;
    bool visible = true, operand = false, clip_operand = true;
    // Keep the fixed foreground (e.g. credit text) in publication order.
    // Moving scenery can continue beyond its original horizontal clip.
    struct ExtendedCast {
        std::size_t first = 0;
        std::vector<RasterSprite> sprites;
    };
    std::optional<ExtendedCast> extended_cast{};
};
struct RasterScene {
    std::uint16_t width = 256, height = 224;
    Rgb555 backdrop = 0;
    std::vector<TileLayer> layers;
    std::vector<std::uint8_t> intensity; // Exactly one 0..15 value per output row.
    Rgb555 operand_fallback = 0;
    CompositeBlend backdrop_mix;
    std::optional<SpriteLayer> objects;
    // An empty vector inherits each winning pixel's blend. Otherwise one
    // optional override per row, including backdrop pixels and the side clips.
    std::vector<std::optional<CompositeBlend>> blend_rows{};
    // Tile layers precede affine layers on equal depth. Within each collection,
    // first submitted wins ties; objects retain their separate ordering rule.
    std::vector<AffineLayer> affine_layers{};
    // Optional fixed operand per output row. Covered operand pixels still win;
    // absence continues to use operand_fallback for the entire scene.
    std::vector<Rgb555> operand_fallback_rows{};
    // Optional half-open region on each row where color blending is allowed.
    // Visibility and operand coverage remain independent of this effect mask.
    std::vector<std::array<std::uint16_t, 2>> blend_spans{};
    std::vector<std::optional<RasterColorEffect>> color_effect_rows{};
    // Optional high-precision brightness (0..240, sixteen steps per
    // canonical level) requested only by enhanced presentation.
    std::vector<std::uint8_t> presentation_intensity{};
    ColorTween presentation_backdrop{};
    // Only the battle entrance owns this scanline reveal. Extra battlefield
    // art must follow the reveal's screen row, not reflected texture rows.
    bool adaptive_battle_opening=false;
    // Original horizontal aperture, including the backdrop. Adaptive
    // removes this mask only for scenes that extend their picture.
    std::uint16_t cinematic_inset = 0;
    bool field_motion = false;
};
struct PresentationBlend {
    std::uint8_t weight = 0; // 1..127 of 128, prefix rows only
    std::vector<Rgb555> next;
    std::uint8_t palette_weight=0; // separately held native text fade
    std::vector<Rgb555> palette_next{};
    std::vector<Rgb555> combined_next{};
    std::vector<std::uint32_t> next_precise{},palette_next_precise{},combined_next_precise{};
    unsigned scale=128;
    // Two independently moving planes can divide a pixel into more than
    // four regions. Keep only the non-base composites in that case. Resolve
    // brightness at presentation time, just like the ordinary four corners.
    struct Region {
        unsigned area; // out of 256 * 256
        std::vector<Rgb555> colors;
        std::vector<std::uint32_t> precise;
    };
    std::vector<Region> regions{};
    FieldGrid field_grid{};
};
struct CanonicalFrame {
    std::uint16_t width, height;
    std::vector<Rgb555> colors;
    std::vector<std::uint8_t> intensity;
    std::optional<PresentationBlend> presentation_blend{};
    std::vector<std::uint8_t> presentation_intensity{};
    // Fully composed RGB8 precise pixels; zero means use canonical color.
    std::vector<std::uint32_t> presentation_rgba{};
    // Independent horizontal boundaries per logical row, zero fraction
    // for unused entries. The RGB8 image retains area coverage.
    std::vector<HorizontalEdgeRow> edges{};
};
// Semantic layers/coordinates/effects only. No register or device-memory inputs.
// Palette index zero is transparent; backdrop is explicit. Validate before drawing.
CanonicalFrame render_scene(const RasterScene& scene);
// Explicit opt-in. Ordinary rendering ignores retained battle remainders.
bool has_battle_motion(const RasterScene& scene);
CanonicalFrame render_smooth_battle(const RasterScene& scene, unsigned scale = 1);
// As above, plus the exact visible layer/sprite ownership (before backdrop).
CanonicalFrame render_scene_with_coverage(const RasterScene& scene, std::vector<std::uint8_t>& coverage);
} // namespace ff6
