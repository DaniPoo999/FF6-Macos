#include "world_hd.hpp"
#include "raster_color.hpp"
#include "raster_rows.hpp"
#include <algorithm>
#include <cstdlib>

namespace ff6 {
namespace {
struct ColorSample {
    Rgb555 color=0,next=0;
    std::uint8_t weight=0;
    bool opaque=false;
};
struct Overlay {
    ColorSample main,operand;
    unsigned main_depth=0,operand_depth=0;
    CompositeBlend mix{};
};
// Objects used to be compared last, so terrain wins equal-depth ties.
// Reserve the intervening ranks for sprites to keep that order when
// resolving the two native planes before sampling the HD ground.
constexpr unsigned layer_rank(unsigned depth) { return depth*2; }
constexpr unsigned sprite_rank(unsigned depth) { return depth ? layer_rank(depth)-1 : 0; }
std::int64_t floor_div(std::int64_t n,std::int64_t d) {
    return n/d-(n%d<0?1:0);
}
int wrap(int v,int extent,bool enabled) {
    if(v>=0&&v<extent)return v;
    if(!enabled)return -1;
    const int r=v%extent;return r<0?r+extent:r;
}
ColorSample sample(const AffineLayer& l,int sx,int sy) {
    sx=wrap(sx,int(l.columns)*8,l.wrap_x);sy=wrap(sy,int(l.rows)*8,l.wrap_y);
    if(sx<0||sy<0)return {};
    const unsigned ux=static_cast<unsigned>(sx),uy=static_cast<unsigned>(sy);
    const auto tile=l.cells[std::size_t{uy/8U}*l.columns+ux/8U];
    const unsigned py=uy%8U,px=ux%8U;
    const auto index=l.tiles[tile][py*8U+px];
    if(!index)return {};
    ColorSample value{l.colors[index],0,0,true};
    if(l.presentation_water_phase&&(tile==68||tile==69||tile==84||tile==85)) {
        const unsigned first=tile<84?68U:84U,nx=((tile-first)*8U+px+1U)%16U;
        const auto next=l.tiles[first+nx/8U][py*8U+nx%8U];
        if(next){value.next=l.colors[next];value.weight=static_cast<std::uint8_t>((*l.presentation_water_phase)[(tile<84?0U:8U)+py]/2U);}
    }
    return value;
}
void apply(Overlay& o,ColorSample c,unsigned main,unsigned sub,CompositeBlend mix) {
    if(!c.opaque)return;
    if(main>o.main_depth){o.main=c;o.main_depth=main;o.mix=mix;}
    if(sub>o.operand_depth){o.operand=c;o.operand_depth=sub;}
}
Rgb555 compose(Rgb555 main,Rgb555 operand,ColorBlend op) {
    return op==ColorBlend::none?main:blend_color(main,operand,op);
}
struct Ray {
    std::int64_t x=0, y=0, dx=0, dy=0;
};
struct GroundRow {
    const AffineLayer* plane=nullptr;
    const AffineLine* line=nullptr;
    Ray start, advance;
};
// Keep the signed low byte through both axes of the HD projection. In a
// wider view, the producer extended the *rounded* step to the left margin.
// Extend its remainder by the same amount to keep the center invariant.
Ray ground_ray(const AffineLayer& plane, const AffineLine& line, unsigned scale) {
    const auto r = line.presentation_turn.value_or(AffineRemainder{});
    const std::int64_t margin = line.sample_origin_x;
    const auto x = std::int64_t{line.source_x} + plane.presentation_x * plane.presentation_dx;
    const auto y = std::int64_t{line.source_y} + plane.presentation_y * plane.presentation_dy;
    return {(x * 256 + r.x - margin * r.dx) * scale, (y * 256 + r.y - margin * r.dy) * scale,
            std::int64_t{line.step_x} * 256 + r.dx, std::int64_t{line.step_y} * 256 + r.dy};
}
std::vector<GroundRow> ground_rows(const RasterScene& s, std::size_t first, unsigned scale) {
    std::vector<GroundRow> rows(s.height);
    for (unsigned y = 0; y < s.height; ++y) {
        for (auto i = first; i < s.affine_layers.size(); ++i) {
            const auto& plane = s.affine_layers[i];
            const auto& line = plane.lines[y];
            if (!line.enabled) continue;
            auto& current = rows[y];
            current = {&plane, &line, ground_ray(plane, line, scale), {}};
            if (!y || !rows[y-1].line || line.projection_break_before) break;
            // Chocobo color math switches planes partway down the same
            // surface. Take both endpoints in the departing plane's map
            // coordinates, even if the arriving plane has a smaller crop.
            auto& previous = rows[y-1];
            const auto& prev = *previous.line;
            if (prev.left >= line.left && prev.right <= line.right &&
                prev.coverage.has_value() == line.coverage.has_value()) {
                const auto& a = previous.start;
                const auto b = previous.plane == &plane ? current.start :
                    ground_ray(*previous.plane, previous.plane->lines[y], scale);
                previous.advance = {b.x-a.x, b.y-a.y, b.dx-a.dx, b.dy-a.dy};
            }
            break;
        }
    }
    return rows;
}
struct Pixel {
    Rgb555 color;
    std::uint32_t precise;
    std::uint32_t rgba(const detail::BrightnessRow& row) const {
        if (precise) return precise;
        return (row[color & 31U] << 24U) | (row[(color >> 5U) & 31U] << 16U) |
               (row[(color >> 10U) & 31U] << 8U) | 255U;
    }
};
// Each side of the projected footprint can have a different slope at a
// native row boundary. Bring in the two outer thirds only where a single
// HD pixel skips terrain texels. Keep magnified pixel art point-sampled.
template<std::int64_t Unit, class Shade>
std::uint32_t resolve_terrain(const Pixel& center, const detail::BrightnessRow& row,
                              std::int64_t x, std::int64_t y, unsigned column,
                              const Ray& above, const Ray& below, const Shade& shade) {
    const auto weight = [](std::int64_t dx, std::int64_t dy) {
        const auto span = std::max(std::abs(dx), std::abs(dy));
        return static_cast<unsigned>(std::clamp<std::int64_t>(span - Unit, 0, Unit) * 256 / Unit);
    };
    const auto ax = above.x + above.dx * column, ay = above.y + above.dy * column;
    const auto bx = below.x + below.dx * column, by = below.y + below.dy * column;
    const auto wa = weight(ax, ay), wb = weight(bx, by);
    if (!wa && !wb) return center.precise;
    const auto c = center.rgba(row);
    const auto a = wa ? shade(x - ax/3, y - ay/3).rgba(row) : c;
    const auto b = wb ? shade(x + bx/3, y + by/3).rgba(row) : c;
    if (a == c && b == c) return center.precise;
    const auto channel = [&](unsigned shift) {
        return (((a >> shift) & 255U) * wa + ((b >> shift) & 255U) * wb +
                ((c >> shift) & 255U) * (768U-wa-wb) + 384U) / 768U;
    };
    return (channel(24) << 24U) | (channel(16) << 16U) | (channel(8) << 8U) | 255U;
}
template<unsigned Scale>
CanonicalFrame render(const RasterScene& s,unsigned terrain_count) {
    const unsigned w=s.width,h=s.height,W=w*Scale,H=h*Scale;
    const auto first_terrain=s.affine_layers.size()-terrain_count;
    const auto ground=ground_rows(s,first_terrain,Scale);
    const auto logical_count=std::size_t{w}*h;
    // The sky and every object are still sampled at original pixel centers.
    // Keep ownership, opacity and both color-math planes explicit so that
    // fog/minimap/translucent ship edges blend with the *new* terrain sample.
    std::vector<Overlay> base(logical_count);
    for(auto& o:base){o.main.color=s.backdrop;o.operand.color=s.operand_fallback;o.mix=s.backdrop_mix;}
    for(std::size_t i=0;i<first_terrain;++i){
        const auto& l=s.affine_layers[i];
        for(unsigned y=0;y<h;++y){const auto& line=l.lines[y];if(!line.enabled)continue;const auto cov=line.coverage.value_or(RasterCoverage{l.visible,l.operand});
            for(unsigned x=line.left;x<line.right;++x){
                const auto c=sample(l,int(floor_div(std::int64_t{line.source_x}+std::int64_t{x}*line.step_x,256)),int(floor_div(std::int64_t{line.source_y}+std::int64_t{x}*line.step_y,256)));
                apply(base[std::size_t{y}*w+x],c,cov.visible?layer_rank(l.depth):0U,
                      cov.operand?layer_rank(l.depth):0U,l.mix);
            }
        }
    }
    if(s.objects){
        const auto& l=*s.objects;
        std::vector<bool> claimed(logical_count,false);
        for(const auto& o:l.sprites)for(unsigned sy=0;sy<o.height;++sy){
            const int yy=o.y+int(sy);if(yy<0||yy>=int(h))continue;
            const auto& line=l.lines[static_cast<unsigned>(yy)];if(!line.enabled)continue;
            const auto cov=line.coverage.value_or(RasterCoverage{l.visible,l.operand});
            for(unsigned sx=0;sx<o.width;++sx){
                const int xx=o.x+int(sx);if(xx<0||xx>=int(w))continue;
                const auto pos=std::size_t(yy)*w+static_cast<unsigned>(xx);if(claimed[pos])continue;
                const auto index=o.pixels[(o.flip_y?o.height-1U-sy:sy)*o.width+(o.flip_x?o.width-1U-sx:sx)];if(!index)continue;
                claimed[pos]=true;const auto inside=xx>=line.left&&xx<line.right;
                const auto rank=sprite_rank(o.depth);
                apply(base[pos],{o.colors[index],0,0,true},cov.visible&&inside?rank:0U,
                      cov.operand&&(!l.clip_operand||inside)?rank:0U,o.mix);
            }
        }
    }
    CanonicalFrame out{static_cast<std::uint16_t>(W),static_cast<std::uint16_t>(H),std::vector<Rgb555>(std::size_t{W}*H),std::vector<std::uint8_t>(H)};
    const bool precise = std::ranges::any_of(ground, [](const GroundRow& r) {
        return r.line && (r.line->presentation_turn || r.plane->presentation_water_phase);
    });
    if(precise)out.presentation_rgba.resize(out.colors.size());
    // Each high-resolution row is a fractional point between the two native
    // affine matrices. Preserve every original integer anchor, do not blend
    // two finished images, and never interpolate across a disabled IRQ span.
    // The common denominator keeps both subpixel coordinates exact until the
    // final terrain samples are selected.
    constexpr auto denominator=std::int64_t{65536}*Scale*Scale;
    const auto& channels = detail::brightness_channels();
    // The few distant rows can cost three times as much as the foreground.
    // Split into smaller jobs so one worker doesn't own most of the horizon.
    detail::render_rows<64>(w, h, Scale, [&](unsigned first, unsigned last) {
        for(unsigned Y=first*Scale;Y<last*Scale;++Y){
            const unsigned y=Y/Scale,phase=Y%Scale;
            out.intensity[Y]=s.intensity[y];
            const auto& row = channels.at(unsigned{out.intensity[Y]} * 16U);
            const auto& [terrain,a,start,advance]=ground[y];
            // Sky-only rows have no subpixel projection. Bands start at
            // logical rows, so the first subrow is owned by this worker.
            if(!a&&phase){
                const auto pos=std::size_t{Y}*W;
                std::copy_n(out.colors.data()+pos-W,W,out.colors.data()+pos);
                if(precise)std::copy_n(out.presentation_rgba.data()+pos-W,W,out.presentation_rgba.data()+pos);
                continue;
            }
            auto fx=start.x*Scale+advance.x*phase;
            auto fy=start.y*Scale+advance.y*phase;
            const auto dx=start.dx*Scale+advance.dx*phase;
            const auto dy=start.dy*Scale+advance.dy*phase;
            // A widening bank reveals new columns. At their first sample
            // there is no preceding ray inside the aperture.
            const auto* prev = y ? ground[y-1].line : nullptr;
            const auto above = phase ? advance :
                a && prev && prev->left == a->left && prev->right == a->right ?
                    ground[y-1].advance : Ray{};
            const auto skips_texels = [W](const Ray& step) {
                return std::max({std::abs(step.x), std::abs(step.y),
                                 std::abs(step.x + step.dx * (W-1)),
                                 std::abs(step.y + step.dy * (W-1))}) > denominator;
            };
            const bool filter = a && a->presentation_turn &&
                                (skips_texels(advance) || skips_texels(above));
            RasterCoverage coverage{};
            if(a)coverage=a->coverage.value_or(RasterCoverage{terrain->visible,terrain->operand});
            const auto main_rank=a&&coverage.visible?layer_rank(terrain->depth):0U;
            const auto sub_rank=a&&coverage.operand?layer_rank(terrain->depth):0U;
            for(unsigned X=0;X<W;++X,fx+=dx,fy+=dy){
                const unsigned x=X/Scale;const auto logical=std::size_t{y}*w+x,pos=std::size_t{Y}*W+X;
                const bool inside = a && x >= a->left && x < a->right;
                // Every tap uses this pixel's sky, objects, fog and water
                // clock. Resolve after color math so saturation stays local.
                const auto shade = [&](std::int64_t u, std::int64_t v) {
                    auto p=base[logical];
                    if (inside) {
                        const auto texel=sample(*terrain,int(floor_div(u,denominator)),int(floor_div(v,denominator)));
                        apply(p,texel,main_rank,sub_rank,terrain->mix);
                    }
                    const auto op=p.operand_depth?p.mix.covered:p.mix.uncovered;
                    Pixel pixel{compose(p.main.color,p.operand.color,op),0};
                    if (p.main.weight || p.operand.weight)
                        pixel.precise = detail::tween_pixel(row, pixel.color,
                            p.main.color, p.operand.color, op, {p.main.next, p.main.weight},
                            {p.operand.next, p.operand.weight});
                    return pixel;
                };
                const auto center = shade(fx,fy);
                out.colors[pos] = center.color;
                if (precise)
                    out.presentation_rgba[pos] = filter && inside ?
                        resolve_terrain<denominator>(center,row,fx,fy,X,above,advance,shade) : center.precise;
            }
        }
    });
    return out;
}
}
std::optional<CanonicalFrame> render_world_hd(const RasterScene& s,unsigned scale,unsigned terrain_count) {
    if(scale<2||scale>4||(s.height<224||s.height>262||s.height%2)||s.width<256||s.width>512||terrain_count<1||
       terrain_count>s.affine_layers.size()||s.affine_layers.size()-terrain_count>1||!s.layers.empty()||
       !s.blend_rows.empty()||!s.blend_spans.empty()||!s.color_effect_rows.empty()||!s.operand_fallback_rows.empty()||
       !s.presentation_intensity.empty())return std::nullopt;
    for(const auto& layer:s.affine_layers)for(const auto& l:layer.lines)
        if(l.sample_width!=1||l.adaptive_vertical_blend_y)return std::nullopt;
    // Only the two native mutually exclusive chocobo ground spans may share
    // a terrain surface. Authored multi-layer flashes retain native mode.
    for(unsigned y=0;y<s.height;++y){
        unsigned active=0;
        for(std::size_t i=s.affine_layers.size()-terrain_count;i<s.affine_layers.size();++i)active+=s.affine_layers[i].lines[y].enabled;
        if(active>1)return std::nullopt;
    }
    if(scale==2)return render<2>(s,terrain_count);
    if(scale==3)return render<3>(s,terrain_count);
    return render<4>(s,terrain_count);
}
}
