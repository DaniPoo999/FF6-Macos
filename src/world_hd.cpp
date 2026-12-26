#include "world_hd.hpp"
#include <algorithm>
#include <limits>

namespace ff6 {
namespace {
struct ColorSample {
    Rgb555 color=0,next=0;
    unsigned weight=0;
    bool opaque=false;
};
struct Overlay {
    ColorSample main,operand;
    unsigned main_depth=0,operand_depth=0;
    CompositeBlend mix{};
};
struct ObjectPixel {
    ColorSample color;
    unsigned main_depth=0,operand_depth=0;
    CompositeBlend mix{};
};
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
        if(next){value.next=l.colors[next];value.weight=(*l.presentation_water_phase)[(tile<84?0U:8U)+py]/2U;}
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
std::uint32_t precise_color(ColorSample m,ColorSample s,ColorBlend op,unsigned level) {
    if(op==ColorBlend::none)s.weight=0;
    if(!m.weight&&!s.weight)return 0;
    const auto a=compose(m.color,s.color,op),b=compose(m.weight?m.next:m.color,s.color,op),
               c=compose(m.color,s.weight?s.next:s.color,op),d=compose(m.weight?m.next:m.color,s.weight?s.next:s.color,op);
    const auto expand=[level](Rgb555 v,unsigned shift){const unsigned n=((v>>shift)&31U)*level/15U;return (n<<3U)|(n>>2U);};
    const auto mix=[&](unsigned shift){return (expand(a,shift)*(128U-m.weight)*(128U-s.weight)+expand(b,shift)*m.weight*(128U-s.weight)+
        expand(c,shift)*(128U-m.weight)*s.weight+expand(d,shift)*m.weight*s.weight+8192U)/16384U;};
    return (mix(0)<<24U)|(mix(5)<<16U)|(mix(10)<<8U)|255U;
}
template<unsigned Scale>
CanonicalFrame render(const RasterScene& s,unsigned terrain_count) {
    const unsigned w=s.width,h=s.height,W=w*Scale,H=h*Scale;
    const auto first_terrain=s.affine_layers.size()-terrain_count;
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
                apply(base[std::size_t{y}*w+x],c,cov.visible?l.depth:0U,cov.operand?l.depth:0U,l.mix);
            }
        }
    }
    std::vector<ObjectPixel> objects(logical_count);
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
                objects[pos]={{o.colors[index],0,0,true},cov.visible&&inside?o.depth:0U,cov.operand&&(!l.clip_operand||inside)?o.depth:0U,o.mix};
            }
        }
    }
    CanonicalFrame out{static_cast<std::uint16_t>(W),static_cast<std::uint16_t>(H),std::vector<Rgb555>(std::size_t{W}*H),std::vector<std::uint8_t>(H)};
    const bool water=std::ranges::any_of(s.affine_layers,[](const auto& l){return l.presentation_water_phase.has_value();});
    if(water)out.presentation_rgba.resize(out.colors.size());
    // Each high-resolution row is a fractional point between the two native
    // affine matrices. Preserve every original integer anchor, do not blend
    // two finished images, and never interpolate across a disabled IRQ span.
    // The common denominator keeps both subpixel coordinates exact until the
    // final nearest authored source texel is selected.
    constexpr auto denominator=std::int64_t{256}*Scale*Scale;
    for(unsigned Y=0;Y<H;++Y){
        const unsigned y=Y/Scale,phase=Y%Scale;
        out.intensity[Y]=s.intensity[y];
        const AffineLayer* terrain=nullptr;
        for(std::size_t i=first_terrain;i<s.affine_layers.size();++i)
            if(s.affine_layers[i].lines[y].enabled){terrain=&s.affine_layers[i];break;}
        const AffineLine* a=terrain?&terrain->lines[y]:nullptr;
        const AffineLine* b=a;
        if(a&&y+1U<h&&(terrain->depth!=2||y!=123U+(h-224U)/2U)){
            const auto& candidate=terrain->lines[y+1U];
            if(candidate.enabled&&a->left==candidate.left&&a->right==candidate.right&&a->coverage.has_value()==candidate.coverage.has_value())b=&candidate;
        }
        const auto interpolate=[phase](int p,int q){return std::int64_t{p}*(Scale-phase)+std::int64_t{q}*phase;};
        std::int64_t fx=0,fy=0,dx=0,dy=0;RasterCoverage coverage{};
        if(a){
            coverage=a->coverage.value_or(RasterCoverage{terrain->visible,terrain->operand});
            fx=interpolate(a->source_x,b->source_x)*Scale+std::int64_t{terrain->presentation_x}*terrain->presentation_dx*Scale*Scale;
            fy=interpolate(a->source_y,b->source_y)*Scale+std::int64_t{terrain->presentation_y}*terrain->presentation_dy*Scale*Scale;
            dx=interpolate(a->step_x,b->step_x);dy=interpolate(a->step_y,b->step_y);
        }
        for(unsigned X=0;X<W;++X,fx+=dx,fy+=dy){
            const unsigned x=X/Scale;const auto logical=std::size_t{y}*w+x,pos=std::size_t{Y}*W+X;
            auto p=base[logical];
            if(a&&x>=a->left&&x<a->right){
                const auto texel=sample(*terrain,int(floor_div(fx,denominator)),int(floor_div(fy,denominator)));
                apply(p,texel,coverage.visible?terrain->depth:0U,coverage.operand?terrain->depth:0U,terrain->mix);
            }
            const auto& obj=objects[logical];apply(p,obj.color,obj.main_depth,obj.operand_depth,obj.mix);
            const auto op=p.operand_depth?p.mix.covered:p.mix.uncovered;
            out.colors[pos]=compose(p.main.color,p.operand.color,op);
            if(water)out.presentation_rgba[pos]=precise_color(p.main,p.operand,op,out.intensity[Y]);
        }
    }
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
