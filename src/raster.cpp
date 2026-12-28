#include "ff6/raster.hpp"
#include "affine_hd.hpp"
#include "raster_color.hpp"
#include "raster_rows.hpp"
#include <algorithm>
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#include <exception>
#endif

namespace ff6 {
namespace {
void valid_color(Rgb555 color) {
    if (color > 0x7fff)
        throw std::runtime_error("Canonical color exceeds RGB555");
}
void valid_blend(ColorBlend operation) {
    switch (operation) {
    case ColorBlend::none:
    case ColorBlend::add:
    case ColorBlend::subtract:
    case ColorBlend::average:
    case ColorBlend::half_difference:
        return;
    }
    throw std::runtime_error("Invalid color blend operation");
}
int component(int first, int second, ColorBlend operation) {
    switch (operation) {
    case ColorBlend::none:
        return first;
    case ColorBlend::add:
        return std::min(31, first + second);
    case ColorBlend::subtract:
        return std::max(0, first - second);
    case ColorBlend::average:
        // Divide before saturation: bright operands must not saturate to 31 first.
        return (first + second) / 2;
    case ColorBlend::half_difference:
        return std::max(0, first - second) / 2;
    }
    throw std::runtime_error("Invalid color blend operation");
}
std::int64_t coordinate(std::int64_t value, std::int64_t extent, bool wrap) {
    if (!wrap)
        return value >= 0 && value < extent ? value : -1;
    const auto residue = value % extent;
    return residue < 0 ? residue + extent : residue;
}
std::int64_t whole_texel(std::int64_t fixed) {
    // C++ division truncates toward zero. Sampling requires floor, including
    // the interval [-255,-1], which belongs to texel -1 rather than texel 0.
    return fixed / 256 - (fixed % 256 < 0 ? 1 : 0);
}
void validate(const RasterScene& scene) {
    if (scene.width == 0 || scene.height == 0 || scene.width > 4096 || scene.height > 4096 ||
        scene.layers.size() > 512 || scene.affine_layers.size() > 512 ||
        scene.layers.size() + scene.affine_layers.size() > 512 ||
        scene.cinematic_inset > scene.width / 2 || scene.intensity.size() != scene.height)
        throw std::runtime_error("Invalid raster scene dimensions");
    if(!scene.presentation_intensity.empty()&&
       (scene.presentation_intensity.size()!=scene.height||
        std::ranges::any_of(scene.presentation_intensity,[](auto level){return level>240;})))
        throw std::runtime_error("Invalid fractional intensity extent");
    valid_color(scene.backdrop);
    valid_color(scene.operand_fallback);
    if (!scene.color_effect_rows.empty() && scene.color_effect_rows.size() != scene.height)
        throw std::runtime_error("Invalid raster color-effect extent");
    for (const auto& effect : scene.color_effect_rows)
        if (effect) {
            valid_color(effect->operand);
            valid_blend(effect->operation);
        }
    if (!scene.operand_fallback_rows.empty() && scene.operand_fallback_rows.size() != scene.height)
        throw std::runtime_error("Invalid raster row operand extent");
    for (auto color : scene.operand_fallback_rows)
        valid_color(color);
    valid_blend(scene.backdrop_mix.covered);
    valid_blend(scene.backdrop_mix.uncovered);
    if (!scene.blend_rows.empty() && scene.blend_rows.size() != scene.height)
        throw std::runtime_error("Invalid raster row blend extent");
    if (!scene.blend_spans.empty() && scene.blend_spans.size() != scene.height)
        throw std::runtime_error("Invalid raster blend-mask extent");
    for (const auto span : scene.blend_spans)
        if (span[0] > span[1] || span[1] > scene.width)
            throw std::runtime_error("Invalid raster blend-mask interval");
    for (const auto& blend : scene.blend_rows)
        if (blend) {
            valid_blend(blend->covered);
            valid_blend(blend->uncovered);
        }
    for (auto intensity : scene.intensity)
        if (intensity > 15)
            throw std::runtime_error("Invalid raster intensity");
    for (const auto& layer : scene.affine_layers) {
        if (layer.columns == 0 || layer.rows == 0 || layer.columns > 512 || layer.rows > 512 ||
            layer.cells.size() != std::size_t{layer.columns} * layer.rows ||
            layer.lines.size() != scene.height || layer.tiles.empty() || layer.depth == 0)
            throw std::runtime_error("Invalid affine layer dimensions or depth");
        for (const auto tile : layer.cells)
            if (tile >= layer.tiles.size())
                throw std::runtime_error("Invalid affine tile reference");
        for (const auto color : layer.colors)
            valid_color(color);
        for (const auto& line : layer.lines)
            if (line.left > line.right || line.right > scene.width || line.sample_width == 0 || line.sample_width > 16)
                throw std::runtime_error("Invalid affine clip or sample width");
        valid_blend(layer.mix.covered);
        valid_blend(layer.mix.uncovered);
    }
    if (scene.objects) {
        const auto& layer = *scene.objects;
        if (layer.sprites.size() > (scene.width > 256 ? 1024U : 512U) || layer.lines.size() != scene.height)
            throw std::runtime_error("Invalid sprite layer dimensions");
        for (const auto& line : layer.lines)
            if (line.left > line.right || line.right > scene.width)
                throw std::runtime_error("Invalid sprite clip");
        for (const auto& sprite : layer.sprites) {
            if (sprite.width == 0 || sprite.height == 0 || sprite.width > 64 ||
                sprite.height > 64 ||
                sprite.pixels.size() != std::size_t{sprite.width} * sprite.height ||
                sprite.depth == 0)
                throw std::runtime_error("Invalid sprite dimensions or depth");
            for (auto pixel : sprite.pixels)
                if (pixel > 15)
                    throw std::runtime_error("Invalid sprite palette index");
            for (auto color : sprite.colors)
                valid_color(color);
            valid_blend(sprite.mix.covered);
            valid_blend(sprite.mix.uncovered);
        }
    }
    for (const auto& layer : scene.layers) {
        valid_blend(layer.mix.covered);
        valid_blend(layer.mix.uncovered);
        if (layer.columns == 0 || layer.rows == 0 || layer.columns > 512 || layer.rows > 512 ||
            layer.cells.size() != std::size_t{layer.columns} * layer.rows ||
            layer.lines.size() != scene.height || layer.tiles.empty() || layer.palettes.empty())
            throw std::runtime_error("Invalid tile layer dimensions");
        for (const auto& cell : layer.cells)
            if (cell.tile >= layer.tiles.size() || cell.palette >= layer.palettes.size() ||
                cell.depth == 0)
                throw std::runtime_error("Invalid tile layer reference");
        for (const auto& tile : layer.tiles)
            for (auto index : tile)
                if (index > 15)
                    throw std::runtime_error("Raster tile needs a four-bit palette index");
        for (const auto& palette : layer.palettes)
            for (auto color : palette)
                valid_color(color);
        for (const auto& line : layer.lines) {
            if (line.left > line.right || line.right > scene.width)
                throw std::runtime_error("Invalid raster clip");
            if (line.sample_width == 0 || line.sample_width > 16)
                throw std::runtime_error("Invalid raster sample width");
            valid_color(line.operand);
            valid_blend(line.blend);
        }
    }
}
} // namespace

Rgb555 blend_color(Rgb555 base, Rgb555 operand, ColorBlend operation) {
    valid_color(base);
    valid_color(operand);
    valid_blend(operation);
    std::uint32_t result = 0;
    for (unsigned shift = 0; shift < 15; shift += 5) {
        const auto channel = component((base >> shift) & 31, (operand >> shift) & 31, operation);
        result |= static_cast<std::uint32_t>(channel) << shift;
    }
    return static_cast<Rgb555>(result);
}
Rgb555 quantize_intensity_rgb555(Rgb555 color, std::uint8_t intensity) {
    valid_color(color);
    if (intensity > 15)
        throw std::runtime_error("Invalid raster intensity");
    std::uint32_t result = 0;
    for (unsigned shift = 0; shift < 15; shift += 5)
        result |= ((((std::uint32_t{color} >> shift) & 31U) * intensity) / 15U) << shift;
    return static_cast<Rgb555>(result);
}
#include "raster_hd_impl.hpp"
static CanonicalFrame render_scene_scaled(const RasterScene& scene, unsigned scale,
                                          std::vector<std::uint8_t>* coverage = nullptr);

// Compose one fully resolved picture. The caller validates the source before
// any motion samples begin. They differ only in their sampling coordinates.
static CanonicalFrame compose_sample(const RasterScene& scene, unsigned scale,
                                     std::vector<std::uint8_t>* coverage = nullptr,
                                     bool smooth_objects = false,
                                     const HdMotionSample& reuse = {}) {
    const BattleTileSamples tiles(scene, smooth_objects);
    const auto tile_rows = scene.height + tiles.extra.size();
    const auto count = std::size_t{scene.width} * tile_rows;
    CanonicalFrame output{scene.width, scene.height, std::vector<Rgb555>(count, scene.backdrop),
                          scene.intensity};
    output.presentation_intensity=scene.presentation_intensity;
    std::vector<std::uint16_t> depths(count, 0), operand_depths(count, 0);
    std::vector<Rgb555> operands(count, scene.operand_fallback);
    for (std::size_t y = 0; y < scene.operand_fallback_rows.size(); ++y)
        std::fill_n(operands.begin() + static_cast<std::ptrdiff_t>(y * scene.width), scene.width,
                    scene.operand_fallback_rows[y]);
    if (!scene.operand_fallback_rows.empty())
        for (std::size_t i = 0; i < tiles.extra.size(); ++i)
            std::fill_n(operands.data() + (scene.height + i) * scene.width, scene.width,
                        scene.operand_fallback_rows[tiles.extra[i].y]);
    std::vector<CompositeBlend> mixes(count, scene.backdrop_mix);
    std::vector<bool> effect_allowed(count, true);
    const bool precise=scene.presentation_backdrop.weight||
        std::ranges::any_of(scene.layers,[](const auto& layer){return std::ranges::any_of(layer.presentation_palettes,[](const auto& p){return p.weight;});})||
        std::ranges::any_of(scene.affine_layers,[](const auto& layer){return layer.presentation_water_phase.has_value()||std::ranges::any_of(layer.presentation_palettes,[](const auto& p){return p.weight;});})||
        (scene.objects&&std::ranges::any_of(scene.objects->sprites,[](const auto& sprite){return sprite.presentation_palette.weight;}));
    std::vector<ColorTween> main_tween,operand_tween;
    if(precise){main_tween.assign(count,scene.presentation_backdrop);operand_tween.resize(count);}
    const auto select=[](const PaletteTween& p,unsigned index){return ColorTween{p.next[index],p.weight};};
    const auto tile_tween=[&](const TileLayer& layer,unsigned group,unsigned index,ColorBlend blend,Rgb555 operand){
        if(group>=layer.presentation_palettes.size())return ColorTween{};
        auto t=select(layer.presentation_palettes[group],index);
        if(t.weight&&blend!=ColorBlend::none)t.next=blend_color(t.next,operand,blend);
        return t;
    };
    for (const auto& layer : scene.layers) {
        const std::int64_t width = std::int64_t{layer.columns} * 8;
        const std::int64_t height = std::int64_t{layer.rows} * 8;
        // A periodic large-tile effect is selected only when exactly one
        // horizontal page is populated. Small shakes can cross its seam.
        // A displaced scanline can deliberately expose the vacant page.
        std::optional<std::int64_t> periodic_page;
        if(layer.adaptive_mode==AdaptiveTileMode::periodic_full &&
           layer.columns==64 && !layer.adaptive_battle_ground){
            for(std::size_t i=0;i<layer.cells.size();++i){
                const auto& cell=layer.cells[i];
                if(cell.available&&std::ranges::any_of(layer.tiles[cell.tile],[](auto pixel){return pixel!=0;})){
                    periodic_page=(i%64>=32)?256:0;break;
                }
            }
        }
        for (std::size_t dest = 0; dest < tile_rows; ++dest) {
            const auto* extra = dest < scene.height ? nullptr : &tiles.extra[dest - scene.height];
            const unsigned y = extra ? extra->y : static_cast<unsigned>(dest);
            const auto& line = layer.lines[y];
            const int dy = extra ? BattleTileSamples::displacement(extra->fy, line.battle_scroll.y) : 0;
            const bool exchange_pages = line.battle_page_edge && dy < 0;
            if (exchange_pages ? line.enabled : !line.enabled)
                continue;
            const auto offset_x = std::int64_t{line.offset_x} +
                (extra ? BattleTileSamples::displacement(extra->fx, line.battle_scroll.x) : 0);
            const auto sy =
                coordinate(std::int64_t{line.sample_row.value_or(static_cast<std::int32_t>(y))} +
                               line.offset_y + dy,
                           height, layer.wrap_y);
            if (sy < 0)
                continue;
            const auto coverage =
                line.coverage.value_or(RasterCoverage{layer.visible, layer.operand});
            const unsigned left = coverage.operand && !layer.clip_operand ? 0 : line.left;
            const unsigned right =
                coverage.operand && !layer.clip_operand ? scene.width : line.right;
            if (left == right || (!coverage.visible && !coverage.operand))
                continue;
            const auto row = dest * scene.width;
            const auto* cells = extra && extra->owner == &layer ? extra->cells.data() :
                layer.cells.data() + static_cast<std::size_t>(sy / 8) * layer.columns;
            const auto ty = static_cast<std::size_t>(sy % 8);
            const auto blend = scene.color_effect_rows.empty() || !scene.color_effect_rows[y]
                                   ? line.blend : ColorBlend::none;
            // Normal rows advance to the next tile edge. Mosaic rows hold one
            // texel to the next screen-aligned block edge, even if the clip
            // starts partway through a block. Scroll follows sampling.
            const unsigned block = line.sample_width;
            if (layer.adaptive_mode != AdaptiveTileMode::none) {
                const auto mod = [](std::int64_t n, std::int64_t d) { const auto r=n%d; return r<0?r+d:r; };
                const int period=layer.adaptive_aperture_fill?240:256;
                const auto shift=mod(offset_x-periodic_page.value_or(0)+256,512)-256;
                const bool displaced=periodic_page &&
                    (layer.adaptive_aperture_fill?shift!=-8:std::abs(shift)>24);
                const bool finite=layer.adaptive_mode==AdaptiveTileMode::finite_effect;
                const auto near=mod(std::int64_t{offset_x}+128,256)-128;
                const auto offset=finite&&std::abs(near)<=24?near:offset_x;
                // Move the reflection boundary with the terrain. Reflecting
                // first and then scrolling can wrap a strip of the opposite
                // edge into both sides of the fold. Use up to the eight
                // hidden dots on each side before reflecting. Larger shifts
                // retain the same wrap as the adjacent battlefield pixel.
                const auto fold = layer.adaptive_battle_ground && width == 256 &&
                                          layer.adaptive_mode == AdaptiveTileMode::mirrored_full
                                      ? std::clamp<std::int64_t>(near, -8, 8) : 0;
                for (unsigned x=left;x<right;++x) {
                    const auto logical=std::int64_t{x}-layer.adaptive_margin;
                    if (layer.adaptive_mode==AdaptiveTileMode::clipped && (logical<0 || logical>=256)) continue;
                    const bool outside=logical<8||logical>=248;
                    const auto shift_before_fold = outside ? fold : 0;
                    auto sample=logical-mod(logical,block)+shift_before_fold;
                    if(layer.adaptive_mode==AdaptiveTileMode::mirrored && (sample<8 || sample>=248)) {
                        const auto reflected=mod(sample-8,480);
                        sample=8+(reflected<240?reflected:479-reflected);
                    }
                    // Decorative exclusions are applied only in overscan.
                    // Reflect the locally decoded scenery strip instead of
                    // repeating a unique tree, statue, or cart into the sides.
                    if(sample<0 || sample>=256) {
                        auto mode=layer.adaptive_mode;
                        const auto id=layer.adaptive_battle_ground;
                        const auto source_row=static_cast<unsigned>(sy/8);
                        if(id && *id==44 && source_row>=11 && mode==AdaptiveTileMode::periodic_full)
                            mode=AdaptiveTileMode::mirrored_full;
                        if(mode==AdaptiveTileMode::periodic_full&&!periodic_page)sample=mod(sample,256);
                        if(mode==AdaptiveTileMode::mirrored_full) {
                            const auto reflect=[&](std::int64_t n,std::int64_t size) {
                                const auto r=mod(n,2*size);
                                return r<size?r:2*size-1-r;
                            };
                            // Strip extents calibrated to original tile rows:
                            // field tree (6), final statues (51-53), town (36).
                            if(id && sample<0){
                                const auto past=-sample-1;
                                switch(*id){
                                case 6: sample=reflect(past,source_row>=4&&source_row<9?8:256);break;
                                case 36: sample=mod(sample,256);break;
                                case 51: sample=reflect(past+(source_row<11?136:240),256);break;
                                case 52: sample=reflect(past+208,256);break;
                                case 53: sample=reflect(past,48);break;
                                default:sample=reflect(sample,256);break;
                                }
                            }else if(id && *id==52 && sample>=320){
                                // Rightmost light strip, without the central figure.
                                sample=192+mod(sample-320,64);
                            }else sample=reflect(sample,256);
                        }
                    }
                    // Inside the original aperture even a small picture can
                    // wrap during a per-row distortion. Only suppress the
                    // second copy in the newly exposed space.
                    sample -= shift_before_fold;
                    const auto sx=periodic_page&&!displaced?*periodic_page+mod(sample+shift,period):
                        finite&&outside?mod(sample+offset,512):coordinate(sample+offset,width,layer.wrap_x);
                    if(sx<0 || sx>=width)continue;
                    const auto& cell=cells[static_cast<std::size_t>(sx/8)];
                    if(!cell.available) {
                        if(logical>=8 && logical<248) throw std::runtime_error("Adaptive centre samples unavailable retained tile");
                        continue;
                    }
                    const auto tx=static_cast<unsigned>(sx%8);
                    const auto index=layer.tiles[cell.tile][(cell.flip_y?7-ty:ty)*8+(cell.flip_x?7-tx:tx)];
                    if(!index)continue;
                    const auto target=row+x;
                    const bool visible=coverage.visible && x>=line.left && x<line.right && cell.depth>depths[target];
                    const bool operand=coverage.operand && cell.depth>operand_depths[target];
                    if(!visible&&!operand)continue;
                    auto color=layer.palettes[cell.palette][index];
                    if(blend!=ColorBlend::none && (scene.blend_spans.empty() || (x>=scene.blend_spans[y][0]&&x<scene.blend_spans[y][1])))
                        color=blend_color(color,line.operand,blend);
                    if(precise){
                        const auto t=tile_tween(layer,cell.palette,index,
                            (scene.blend_spans.empty()||(x>=scene.blend_spans[y][0]&&x<scene.blend_spans[y][1]))?blend:ColorBlend::none,line.operand);
                        if(visible)main_tween[target]=t;
                        if(operand)operand_tween[target]=t;
                    }
                    if(visible){output.colors[target]=color;depths[target]=cell.depth;mixes[target]=layer.mix;}
                    if(operand){operands[target]=color;operand_depths[target]=cell.depth;}
                }
                continue;
            }
            unsigned sample = left - left % block;
            std::int64_t sx = std::int64_t{sample} + offset_x;
            if (layer.wrap_x)
                sx = coordinate(sx, width, true);
            for (unsigned x = left; x < right;) {
                if (sx < 0 || sx >= width) {
                    if (sx >= width)
                        break;
                    sx += block;
                    sample += block;
                    x = sample;
                    continue;
                }
                const auto& cell = cells[static_cast<std::size_t>(sx / 8)];
                const auto tx = static_cast<unsigned>(sx % 8);
                const unsigned step = block == 1 ? 8 - tx : block;
                const auto end = std::min(right, sample + step);
                const auto* pixels = layer.tiles[cell.tile].data() + (cell.flip_y ? 7 - ty : ty) * 8;
                const auto& palette = layer.palettes[cell.palette];
                const auto held = pixels[cell.flip_x ? 7 - tx : tx];
                if (cell.available && block != 1 && !held)
                    x = end;
                for (; x < end; ++x) {
                    const auto target = row + x;
                    const bool visible = coverage.visible && x >= line.left && x < line.right &&
                                         cell.depth > depths[target];
                    const bool operand = coverage.operand && cell.depth > operand_depths[target];
                    if (!visible && !operand)
                        continue;
                    const unsigned offset = block == 1 ? x - sample : 0;
                    if (!cell.available)
                        throw std::runtime_error("Raster sample needs an unowned retained tile at " +
                                                 std::to_string(sx + offset) + "," + std::to_string(sy) +
                                                 " (output " + std::to_string(x) + "," +
                                                 std::to_string(y) + ")");
                    const auto column = tx + offset;
                    const auto index = block == 1 ? pixels[cell.flip_x ? 7 - column : column] : held;
                    if (index == 0)
                        continue;
                    auto color = palette[index];
                    if (blend != ColorBlend::none && (scene.blend_spans.empty() ||
                            (x >= scene.blend_spans[y][0] && x < scene.blend_spans[y][1])))
                        color = blend_color(color, line.operand, blend);
                    if(precise){
                        const auto t=tile_tween(layer,cell.palette,index,
                            (scene.blend_spans.empty()||(x>=scene.blend_spans[y][0]&&x<scene.blend_spans[y][1]))?blend:ColorBlend::none,line.operand);
                        if(visible)main_tween[target]=t;
                        if(operand)operand_tween[target]=t;
                    }
                    if (visible) {
                        output.colors[target] = color;
                        depths[target] = cell.depth;
                        mixes[target] = layer.mix;
                    }
                    if (operand) {
                        operands[target] = color;
                        operand_depths[target] = cell.depth;
                    }
                }
                sample += step;
                sx += step;
                // The narrowest surface is eight pixels, the largest step sixteen.
                while (layer.wrap_x && sx >= width)
                    sx -= width;
            }
        }
    }
    if (scale > 1 || smooth_objects) {
        const auto draw = [&]<unsigned Scale>() {
            compose_hd<Scale>(scene, output, depths, operand_depths, operands, mixes,
                              effect_allowed, main_tween, operand_tween, precise, smooth_objects, tiles, reuse);
        };
        switch (scale) {
        case 1: draw.template operator()<1>(); break;
        case 2: draw.template operator()<2>(); break;
        case 3: draw.template operator()<3>(); break;
        case 4: draw.template operator()<4>(); break;
        }
    }else{
    for (const auto& layer : scene.affine_layers) {
        const std::int64_t width = std::int64_t{layer.columns} * 8;
        const std::int64_t height = std::int64_t{layer.rows} * 8;
        for (unsigned y = 0; y < scene.height; ++y) {
            const auto& line = layer.lines[y];
            if (!line.enabled)
                continue;
            const auto coverage =
                line.coverage.value_or(RasterCoverage{layer.visible, layer.operand});
            const unsigned left = coverage.operand && !layer.clip_operand ? 0 : line.left;
            const unsigned right =
                coverage.operand && !layer.clip_operand ? scene.width : line.right;
            for (unsigned x = left; x < right; ++x) {
                const auto relative = std::int64_t{x} - line.sample_origin_x;
                const auto remainder = ((relative % line.sample_width) + line.sample_width) % line.sample_width;
                const auto sample = std::int64_t{x} - remainder;
                const auto sx = coordinate(
                    whole_texel(std::int64_t{line.source_x} + sample * line.step_x), width,
                    layer.wrap_x);
                if(sx<0)continue;
                unsigned sampled_index=0;
                ColorTween water{};
                const auto color_at=[&](std::int32_t origin)->std::optional<Rgb555>{
                    const auto sy=coordinate(whole_texel(std::int64_t{origin}+sample*line.step_y),
                                             height,layer.wrap_y);
                    if(sy<0)return std::nullopt;
                    const auto cell=static_cast<std::size_t>(sy/8)*layer.columns+
                                    static_cast<std::size_t>(sx/8);
                    const auto texel=static_cast<std::size_t>(sy%8)*8+static_cast<std::size_t>(sx%8);
                    const auto tile=layer.cells[cell];
                    const auto index=layer.tiles[tile][texel];
                    sampled_index=index;
                    if(layer.presentation_water_phase&&(tile==68||tile==69||tile==84||tile==85)){
                        const unsigned first=tile<84?68U:84U,py=static_cast<unsigned>(sy%8),
                            px=(tile-first)*8U+static_cast<unsigned>(sx%8),nx=(px+1U)%16U;
                        const unsigned next=layer.tiles[first+nx/8U][py*8U+nx%8U];
                        // Both authored water samples are opaque. If a custom
                        // asset uses index zero here, retain its native edge.
                        if(index&&next)water={layer.colors[next],static_cast<std::uint8_t>((*layer.presentation_water_phase)[(tile<84?0U:8U)+py]/2U)};
                    }
                    return index?std::optional<Rgb555>{layer.colors[index]}:std::nullopt;
                };
                auto color=color_at(line.source_y);
                if(line.adaptive_vertical_blend_y){
                    const auto& samples=*line.adaptive_vertical_blend_y;
                    const auto a=color_at(samples[0]),b=color_at(samples[1]);
                    if(a||b)color=blend_color(a.value_or(scene.backdrop),b.value_or(scene.backdrop),ColorBlend::average);
                    else color.reset();
                }
                if(!color)continue;
                const auto target = std::size_t{y} * scene.width + x;
                if (coverage.visible && x >= line.left && x < line.right &&
                    layer.depth > depths[target]) {
                    if(precise)main_tween[target]=water.weight?water:select(layer.presentation_palettes[sampled_index/16U],sampled_index%16U);
                    output.colors[target] = *color;
                    depths[target] = layer.depth;
                    mixes[target] = layer.mix;
                }
                if (coverage.operand && layer.depth > operand_depths[target]) {
                    if(precise)operand_tween[target]=water.weight?water:select(layer.presentation_palettes[sampled_index/16U],sampled_index%16U);
                    operands[target] = *color;
                    operand_depths[target] = layer.depth;
                }
            }
        }
    }
    if (scene.objects) {
        const auto& layer = *scene.objects;
        std::vector<bool> claimed(count, false);
        for (const auto& sprite : layer.sprites) {
            // Widen before adding dimensions, including hostile INT32 endpoints.
            const auto left = std::max<std::int64_t>(0, sprite.x);
            const auto right =
                std::min<std::int64_t>(scene.width, std::int64_t{sprite.x} + sprite.width);
            const auto top = std::max<std::int64_t>(0, sprite.y);
            const auto bottom =
                std::min<std::int64_t>(scene.height, std::int64_t{sprite.y} + sprite.height);
            for (auto y = top; y < bottom; ++y) {
                const auto& line = layer.lines[static_cast<std::size_t>(y)];
                if (!line.enabled)
                    continue;
                const auto coverage =
                    line.coverage.value_or(RasterCoverage{layer.visible, layer.operand});
                for (auto x = left; x < right; ++x) {
                    const auto target =
                        static_cast<std::size_t>(y) * scene.width + static_cast<std::size_t>(x);
                    if (claimed[target])
                        continue;
                    const auto sx = static_cast<std::size_t>(x - sprite.x);
                    const auto sy = static_cast<std::size_t>(y - sprite.y);
                    const auto tx = sprite.flip_x ? sprite.width - 1U - sx : sx;
                    const auto ty = sprite.flip_y ? sprite.height - 1U - sy : sy;
                    const auto index = sprite.pixels[ty * sprite.width + tx];
                    if (index == 0)
                        continue;
                    claimed[target] = true;
                    const bool in_clip = x >= line.left && x < line.right;
                    if (coverage.visible && in_clip && sprite.depth > depths[target]) {
                        if(precise)main_tween[target]=select(sprite.presentation_palette,index);
                        output.colors[target] = sprite.colors[index];
                        depths[target] = sprite.depth;
                        mixes[target] = sprite.mix;
                        effect_allowed[target] = sprite.allow_color_effect;
                    }
                    if (coverage.operand && (!layer.clip_operand || in_clip) &&
                        sprite.depth > operand_depths[target]) {
                        if(precise)operand_tween[target]=select(sprite.presentation_palette,index);
                        operands[target] = sprite.colors[index];
                        operand_depths[target] = sprite.depth;
                    }
                }
            }
        }
    }
    if(coverage){
        coverage->resize(count);
        for(std::size_t i=0;i<count;++i)(*coverage)[i]=depths[i]?255:0;
    }
    if(precise){
        output.presentation_rgba.resize(count);
        const auto expand=[](Rgb555 color,unsigned brightness,unsigned shift){
            const auto v=(color>>shift)&31U;
            const auto channel=[&](unsigned level){const unsigned n=v*level/15U;return (n<<3U)|(n>>2U);};
            const unsigned lo=brightness/16U,phase=brightness%16U;
            return (channel(lo)*(16U-phase)+channel(std::min(15U,lo+1U))*phase+8U)/16U;
        };
        for(unsigned y=0;y<scene.height;++y){
            const unsigned brightness=scene.presentation_intensity.empty()?unsigned{scene.intensity[y]}*16U:scene.presentation_intensity[y];
            for(unsigned x=0;x<scene.width;++x){
                const auto i=std::size_t{y}*scene.width+x;
                const auto main=main_tween[i];auto sub=operand_tween[i];
                if(!main.weight&&!sub.weight)continue;
                ColorBlend op=ColorBlend::none;auto operand=operands[i];
                if(scene.blend_spans.empty()||(x>=scene.blend_spans[y][0]&&x<scene.blend_spans[y][1])){
                    if(!scene.color_effect_rows.empty()&&scene.color_effect_rows[y]){
                        const auto& effect=*scene.color_effect_rows[y];
                        if(effect_allowed[i]&&(depths[i]||effect.include_backdrop)){op=effect.operation;operand=effect.operand;}
                        sub={};
                    }else{
                        const auto mix=scene.blend_rows.empty()?mixes[i]:scene.blend_rows[y].value_or(mixes[i]);
                        op=operand_depths[i]?mix.covered:mix.uncovered;
                    }
                }
                if(op==ColorBlend::none)sub={};
                if(!main.weight&&!sub.weight)continue;
                const auto color=output.colors[i];
                const auto a=main.weight?main.next:color,b=sub.weight?sub.next:operand;
                const auto c0=blend_color(color,operand,op),c1=blend_color(a,operand,op),
                           c2=blend_color(color,b,op),c3=blend_color(a,b,op);
                const unsigned wx=main.weight,wy=sub.weight;
                const auto mix=[&](unsigned shift){return (expand(c0,brightness,shift)*(128U-wx)*(128U-wy)+
                    expand(c1,brightness,shift)*wx*(128U-wy)+expand(c2,brightness,shift)*(128U-wx)*wy+
                    expand(c3,brightness,shift)*wx*wy+8192U)/16384U;};
                output.presentation_rgba[i]=(mix(0)<<24U)|(mix(5)<<16U)|(mix(10)<<8U)|255U;
            }
        }
    }
    for (unsigned y = 0; y < scene.height; ++y) {
        const auto row = std::size_t{y} * scene.width;
        const auto first = row + (scene.blend_spans.empty() ? 0U : scene.blend_spans[y][0]);
        const auto end = row + (scene.blend_spans.empty() ? scene.width : scene.blend_spans[y][1]);
        if (!scene.color_effect_rows.empty() && scene.color_effect_rows[y]) {
            const auto& effect = *scene.color_effect_rows[y];
            for (auto i = first; i < end; ++i)
                if (effect_allowed[i] && (depths[i] || effect.include_backdrop))
                    output.colors[i] = blend_color(output.colors[i], effect.operand, effect.operation);
            continue;
        }
        const auto override_mix = scene.blend_rows.empty() ? std::nullopt : scene.blend_rows[y];
        if (override_mix == CompositeBlend{})
            continue;
        for (auto i = first; i < end; ++i) {
            const auto mix = override_mix.value_or(mixes[i]);
            const auto operation = operand_depths[i] ? mix.covered : mix.uncovered;
            if (operation != ColorBlend::none)
                output.colors[i] = blend_color(output.colors[i], operands[i], operation);
        }
    }
    }
    // Two independent presentation axes: fractional town displacement and
    // the actual next credit-text palette. Render only their affected rows.
    // When both are active use all four complete composites so transparency,
    // layer priorities and SNES additive/subtractive color math remain exact.
    const auto fractional=std::ranges::find_if(scene.layers,[](const auto& layer){
        return layer.adaptive_vertical_fraction!=0||layer.presentation_horizontal_fraction!=0;
    });
    const auto palette=std::ranges::find_if(scene.layers,[](const auto& layer){
        return layer.adaptive_next_palettes.has_value();
    });
    const bool spatial=fractional!=scene.layers.end(), caption=palette!=scene.layers.end();
    if(spatial||caption){
        const unsigned weight=spatial?std::max(fractional->adaptive_vertical_fraction,fractional->presentation_horizontal_fraction):0;
        if(weight>=128)throw std::runtime_error("Invalid subpixel blend weight");
        unsigned rows=0;
        const auto inspect=[&](const TileLayer& layer){
            for(unsigned y=0;y<scene.height;++y)if(layer.lines[y].enabled)rows=std::max(rows,y+1);
        };
        if(spatial)inspect(*fractional);
        if(caption)inspect(*palette);
        if(rows){
            auto next=scene;
            next.height=static_cast<std::uint16_t>(rows);
            const auto crop=[&](auto& vector){if(!vector.empty())vector.resize(rows);};
            crop(next.intensity);crop(next.blend_rows);crop(next.blend_spans);
            crop(next.color_effect_rows);crop(next.operand_fallback_rows);crop(next.presentation_intensity);
            for(auto& layer:next.layers){
                crop(layer.lines);layer.adaptive_vertical_fraction=0;layer.presentation_horizontal_fraction=0;layer.adaptive_next_palettes.reset();layer.presentation_next_cells.reset();
            }
            for(auto& layer:next.affine_layers)crop(layer.lines);
            std::erase_if(next.affine_layers,[](const auto& layer){
                return std::ranges::none_of(layer.lines,[](const auto& row){return row.enabled;});
            });
            if(next.objects)crop(next.objects->lines);
            const auto spatial_index=static_cast<std::size_t>(fractional-scene.layers.begin());
            const auto palette_index=static_cast<std::size_t>(palette-scene.layers.begin());
            const auto offset=[&](int delta){
                for(auto& row:next.layers[spatial_index].lines){
                    if(fractional->presentation_horizontal_fraction)row.offset_x+=delta;
                    else row.offset_y+=delta;
                }
                if(fractional->presentation_next_cells)next.layers[spatial_index].cells=delta>0?*fractional->presentation_next_cells:fractional->cells;
            };
            PresentationBlend result;
            if(spatial){
                result.weight=static_cast<std::uint8_t>(weight);
                offset(1); auto endpoint=render_scene_scaled(next,scale);result.next=std::move(endpoint.colors);
                result.next_precise=std::move(endpoint.presentation_rgba);offset(-1);
            }
            if(caption){
                result.palette_weight=64;
                next.layers[palette_index].palettes=*palette->adaptive_next_palettes;
                result.palette_next=render_scene_scaled(next,scale).colors;
                if(spatial){offset(1);result.combined_next=render_scene_scaled(next,scale).colors;}
            }
            output.presentation_blend=std::move(result);
        }
    }
    if (scene.cinematic_inset) {
        const auto inset = static_cast<std::size_t>(scene.cinematic_inset) * scale;
        const auto mask = [&](auto& pixels) {
            if (pixels.empty()) return;
            for (unsigned y = 0; y < output.height; ++y) {
                auto* row = pixels.data() + std::size_t{y} * output.width;
                std::fill_n(row, inset, 0);
                std::fill_n(row + output.width - inset, inset, 0);
            }
        };
        mask(output.colors);
        mask(output.presentation_rgba);
        if (coverage) mask(*coverage);
    }
    return output;
}

static CanonicalFrame render_scene_scaled(const RasterScene& scene, unsigned scale,
                                          std::vector<std::uint8_t>* coverage) {
    validate(scene);
    if(scale<1||scale>4||scene.width*scale>4096||scene.height*scale>4096)
        throw std::invalid_argument("Invalid affine presentation scale");
    // Split each pixel at the exact 8-bit motion phases of its planes.
    // Compose before weighting so that stationary sprites stay sharp.
    struct Cuts {
        std::array<unsigned, 5> edges{0,256,256,256,256};
        unsigned intervals = 1;
        void add(unsigned phase) {
            if (std::ranges::find(edges, phase) != edges.end()) return;
            if (intervals == 4) throw std::runtime_error("Too many independent motion phases");
            edges[intervals++] = phase;
            std::ranges::sort(edges);
        }
        FieldGrid::Axis display_axis() const {
            // Increasing a source offset moves its picture left/up. The
            // shifted composite fills the right/bottom end of the texel.
            FieldGrid::Axis axis{256,256,256,intervals};
            for (unsigned i = 1; i < intervals; ++i) axis[i-1] = 256 - edges[intervals-i];
            return axis;
        }
    };
    Cuts horizontal, vertical;
    const auto collect = [&](const auto& layer) {
        horizontal.add(layer.presentation_x);
        vertical.add(layer.presentation_y);
    };
    for(const auto& l:scene.affine_layers)collect(l);
    for(const auto& l:scene.layers)collect(l);
    if(scene.objects)for(const auto& sprite:scene.objects->sprites)collect(sprite);
    if (horizontal.intervals == 1 && vertical.intervals == 1)
        return compose_sample(scene, scale, coverage);

    CanonicalFrame output{};
    PresentationBlend blend;
    blend.scale = 256;
    struct Sample {
        unsigned x, y;
        std::vector<Rgb555>* colors;
        std::vector<std::uint32_t>* precise;
    };
    // Three interior cuts on each axis give at most sixteen rectangles.
    // Sample zero owns the unshifted picture and coverage mask. Reserve
    // all output regions before taking addresses of their color buffers.
    std::array<Sample, 16> samples{};
    std::size_t count = 1;
    if (scene.field_motion || horizontal.intervals > 2 || vertical.intervals > 2) {
        if (scene.field_motion)
            blend.field_grid = {horizontal.display_axis(), vertical.display_axis()};
        const auto& xs = horizontal.edges;
        const auto& ys = vertical.edges;
        blend.regions.reserve(horizontal.intervals * vertical.intervals - 1);
        for (unsigned j = 1; j <= vertical.intervals; ++j) {
            for (unsigned i = 1; i <= horizontal.intervals; ++i) {
                const auto area = (xs[i] - xs[i - 1]) * (ys[j] - ys[j - 1]);
                if (!area || (xs[i] == 256 && ys[j] == 256)) continue;
                auto& region = blend.regions.emplace_back(PresentationBlend::Region{area, {}, {}});
                samples[count++] = {xs[i], ys[j], &region.colors, &region.precise};
            }
        }
    } else {
        const unsigned wx = horizontal.intervals == 1 ? 0 : horizontal.edges[1];
        const unsigned wy = vertical.intervals == 1 ? 0 : vertical.edges[1];
        blend.weight = static_cast<std::uint8_t>(wx);
        blend.palette_weight = static_cast<std::uint8_t>(wy);
        if (wx) samples[count++] = {wx, 256, &blend.next, &blend.next_precise};
        if (wy) samples[count++] = {256, wy, &blend.palette_next, &blend.palette_next_precise};
        if (wx && wy) samples[count++] = {wx, wy, &blend.combined_next, &blend.combined_next_precise};
    }
    const auto base = [&] {
        output = compose_sample(scene, scale, coverage);
        if (output.presentation_blend) throw std::runtime_error("Overlapping presentation motion owners");
    };
    const auto shifted = [&](RasterScene& next, const Sample& sample) {
        const auto x = sample.x, y = sample.y;
        // HD always finishes the base first. The parallel 1x path has no
        // such dependency and never reads from another sample.
        HdMotionSample reuse;
        if (scale > 1) {
            reuse.base = &output;
            reuse.changed.resize(scene.height);
        }
        for(std::size_t i=0;i<next.affine_layers.size();++i){
            auto& dest=next.affine_layers[i];const auto& src=scene.affine_layers[i];
            dest.presentation_x=dest.presentation_y=0;
            if(!src.presentation_x&&!src.presentation_y)continue;
            for(unsigned row=0;row<scene.height;++row){
                dest.lines[row].source_x=src.lines[row].source_x+(x <= src.presentation_x ? 256*src.presentation_dx:0);
                dest.lines[row].source_y=src.lines[row].source_y+(y <= src.presentation_y ? 256*src.presentation_dy:0);
                // The displacement is uniform across the layer. Any row
                // interpolating towards its neighbour is itself enabled.
                if (reuse.base && src.lines[row].enabled &&
                    (x <= src.presentation_x || y <= src.presentation_y))
                    reuse.changed[row] = 1;
            }
        }
        for(std::size_t i=0;i<next.layers.size();++i){
            auto& dest=next.layers[i];const auto& src=scene.layers[i];dest.presentation_x=dest.presentation_y=0;
            if(!src.presentation_x&&!src.presentation_y)continue;
            for(unsigned row=0;row<scene.height;++row){
                dest.lines[row].offset_x=src.lines[row].offset_x+(x <= src.presentation_x ? src.presentation_dx:0);
                dest.lines[row].offset_y=src.lines[row].offset_y+(y <= src.presentation_y ? src.presentation_dy:0);
                if (reuse.base && src.lines[row].enabled &&
                    (x <= src.presentation_x || y <= src.presentation_y))
                    reuse.changed[row] = 1;
            }
        }
        if(next.objects)for(std::size_t i=0;i<next.objects->sprites.size();++i){
            auto& dest=next.objects->sprites[i];const auto& src=scene.objects->sprites[i];dest.presentation_x=dest.presentation_y=0;
            dest.x=src.x+(x <= src.presentation_x ? src.presentation_dx:0);dest.y=src.y+(y <= src.presentation_y ? src.presentation_dy:0);
            if (reuse.base && (dest.x != src.x || dest.y != src.y)) {
                reuse.mark_sprite(src);
                reuse.mark_sprite(dest);
            }
        }
        auto part = compose_sample(next, scale, nullptr, false, reuse);
        *sample.colors = std::move(part.colors);
        *sample.precise = std::move(part.presentation_rgba);
    };
#ifdef __APPLE__
    // Pans alternate between one, two and six pictures. Start the base
    // and its neighbours together. HD instead splits each sample into rows.
    if (scale == 1 && scene.affine_layers.empty() && scene.width <= 512 && scene.height <= 262) {
        std::array<std::exception_ptr, samples.size()> errors{};
        auto draw = [&](std::size_t i) noexcept {
            try {
                if (i == 0) base();
                else {
                    auto local = scene;
                    shifted(local, samples[i]);
                }
            } catch (...) {
                errors[i] = std::current_exception();
            }
        };
        // A null queue selects the caller's QoS (DISPATCH_APPLY_AUTO).
        dispatch_apply_f(count, nullptr, &draw,
            [](void* context, std::size_t i) { (*static_cast<decltype(draw)*>(context))(i); });
        for (const auto& error : errors)
            if (error) std::rethrow_exception(error);
    } else
#endif
    {
        base();
        auto next = scene;
        for (std::size_t i = 1; i < count; ++i) shifted(next, samples[i]);
    }
    output.presentation_blend = std::move(blend);
    return output;
}
bool has_battle_motion(const RasterScene& scene) {
    if (scene.objects && std::ranges::any_of(scene.objects->sprites, [](const auto& sprite) {
            return sprite.battle_motion != SpriteMotion{};
        })) return true;
    return std::ranges::any_of(scene.layers, [](const auto& layer) {
        return !layer.battle_gauges.empty() || std::ranges::any_of(layer.lines, BattleTileSamples::moves);
    });
}
CanonicalFrame render_smooth_battle(const RasterScene& scene, unsigned scale) {
    if (!has_battle_motion(scene)) return render_scene_scaled(scene, scale);
    validate(scene);
    if (scale < 1 || scale > 4 || scene.width * scale > 4096 || scene.height * scale > 4096)
        throw std::invalid_argument("Invalid battle presentation scale");
    return compose_sample(scene, scale, nullptr, true);
}
CanonicalFrame render_scene(const RasterScene& scene){return render_scene_scaled(scene,1);}
CanonicalFrame render_scene_with_coverage(const RasterScene& scene,std::vector<std::uint8_t>& coverage){return render_scene_scaled(scene,1,&coverage);}
CanonicalFrame render_affine_hd(const RasterScene& scene,unsigned scale){return render_scene_scaled(scene,scale);}
} // namespace ff6
