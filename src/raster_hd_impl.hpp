// Private implementation included by raster.cpp after canonical color helpers.
// All ordinary tile layers have already been rasterized at native resolution.
// Compose each HD affine sample against those exact owners, the native object
// plane and original visible/operand/mask semantics, before any presentation
// interpolation. No post-upscale or flattened layer replacement.
namespace {
struct HdObject {
    Rgb555 color{};
    std::uint16_t visible{},operand{};
    CompositeBlend mix{};
    ColorTween tween{};
    bool allowed=true;
};
struct HdRow {
    const AffineLayer* layer{};
    const AffineLine* a{};
    RasterCoverage coverage{};
    std::int64_t x{},y{},dx{},dy{},alt0{},alt1{};
    bool vertical_blend{};
};
std::int64_t hd_floor(std::int64_t n,std::int64_t d){return n/d-(n%d<0?1:0);}
template<unsigned Scale>
void compose_hd(const RasterScene& s,CanonicalFrame& out,
                const std::vector<std::uint16_t>& depths,const std::vector<std::uint16_t>& operand_depths,
                const std::vector<Rgb555>& operands,const std::vector<CompositeBlend>& mixes,
                const std::vector<bool>& allowed,const std::vector<ColorTween>& main_tween,
                const std::vector<ColorTween>& operand_tween,bool precise){
    const unsigned w=s.width,h=s.height,W=w*Scale,H=h*Scale;
    const auto count=std::size_t{w}*h;
    auto base=std::move(out.colors);
    out.width=static_cast<std::uint16_t>(W);out.height=static_cast<std::uint16_t>(H);
    out.colors.resize(std::size_t{W}*H);
    out.intensity.resize(H);if(!s.presentation_intensity.empty())out.presentation_intensity.resize(H);
    if(precise)out.presentation_rgba.resize(out.colors.size());
    const auto select=[](const PaletteTween& p,unsigned index){return ColorTween{p.next[index],p.weight};};
    std::vector<HdObject> object(count);
    if(s.objects){
        const auto& layer=*s.objects;std::vector<bool> claimed(count,false);
        for(const auto& sprite:layer.sprites){
            const auto left=std::max<std::int64_t>(0,sprite.x),right=std::min<std::int64_t>(w,std::int64_t{sprite.x}+sprite.width);
            const auto top=std::max<std::int64_t>(0,sprite.y),bottom=std::min<std::int64_t>(h,std::int64_t{sprite.y}+sprite.height);
            for(auto y=top;y<bottom;++y){
                const auto& line=layer.lines[static_cast<std::size_t>(y)];if(!line.enabled)continue;
                const auto cov=line.coverage.value_or(RasterCoverage{layer.visible,layer.operand});
                for(auto x=left;x<right;++x){
                    const auto i=std::size_t(y)*w+static_cast<std::size_t>(x);if(claimed[i])continue;
                    const auto sx=static_cast<std::size_t>(x-sprite.x),sy=static_cast<std::size_t>(y-sprite.y);
                    const auto index=sprite.pixels[(sprite.flip_y?sprite.height-1U-sy:sy)*sprite.width+(sprite.flip_x?sprite.width-1U-sx:sx)];
                    if(!index)continue;
                    claimed[i]=true;const bool clip=x>=line.left&&x<line.right;
                    object[i]={sprite.colors[index],static_cast<std::uint16_t>(cov.visible&&clip?sprite.depth:0U),
                        static_cast<std::uint16_t>(cov.operand&&(!layer.clip_operand||clip)?sprite.depth:0U),
                        sprite.mix,select(sprite.presentation_palette,index),sprite.allow_color_effect};
                }
            }
        }
    }
    const auto expand=[](Rgb555 color,unsigned brightness,unsigned shift){
        const auto v=(color>>shift)&31U;
        const auto channel=[&](unsigned level){const unsigned n=v*level/15U;return (n<<3U)|(n>>2U);};
        const unsigned lo=brightness/16U,phase=brightness%16U;
        return (channel(lo)*(16U-phase)+channel(std::min(15U,lo+1U))*phase+8U)/16U;
    };
    constexpr auto denominator=std::int64_t{256}*Scale*Scale;
    std::vector<HdRow> rows;rows.reserve(s.affine_layers.size());
    for(unsigned Y=0;Y<H;++Y){
        const unsigned y=Y/Scale,phase=Y%Scale;
        out.intensity[Y]=s.intensity[y];
        const unsigned brightness=s.presentation_intensity.empty()?unsigned{s.intensity[y]}*16U:s.presentation_intensity[y];
        if(!s.presentation_intensity.empty())out.presentation_intensity[Y]=s.presentation_intensity[y];
        rows.clear();
        for(const auto& l:s.affine_layers){
            const auto& a=l.lines[y];if(!a.enabled)continue;
            const auto cov=a.coverage.value_or(RasterCoverage{l.visible,l.operand});
            if(!cov.visible&&!cov.operand)continue;
            const auto* b=&a;
            if(a.sample_width==1&&y+1U<h&&y!=123U){
                const auto& candidate=l.lines[y+1U];const auto nc=candidate.coverage.value_or(RasterCoverage{l.visible,l.operand});
                if(candidate.enabled&&candidate.sample_width==1&&a.left==candidate.left&&a.right==candidate.right&&
                   cov.visible==nc.visible&&cov.operand==nc.operand)b=&candidate;
            }
            const auto lerp=[phase](int x,int z){return std::int64_t{x}*(Scale-phase)+std::int64_t{z}*phase;};
            HdRow r{&l,&a,cov,lerp(a.source_x,b->source_x)*Scale,lerp(a.source_y,b->source_y)*Scale,
                lerp(a.step_x,b->step_x),lerp(a.step_y,b->step_y)};
            if(a.adaptive_vertical_blend_y){
                r.vertical_blend=true;
                const auto alternative=[&](unsigned i){
                    const int end=b->adaptive_vertical_blend_y?(*b->adaptive_vertical_blend_y)[i]:
                        b->source_y+(*a.adaptive_vertical_blend_y)[i]-a.source_y;
                    return lerp((*a.adaptive_vertical_blend_y)[i],end)*Scale;
                };
                r.alt0=alternative(0);r.alt1=alternative(1);
            }
            rows.push_back(r);
        }
        // An entirely non-affine row is original pixel art. Resolve its
        // native composite once, then replicate exactly, including precise
        // palette color. This also makes short caption/town endpoints cheap.
        if(rows.empty()&&phase){
            std::copy_n(out.colors.data()+std::size_t{Y-1U}*W,W,out.colors.data()+std::size_t{Y}*W);
            if(precise)std::copy_n(out.presentation_rgba.data()+std::size_t{Y-1U}*W,W,out.presentation_rgba.data()+std::size_t{Y}*W);
            continue;
        }
        const unsigned stride=rows.empty()?Scale:1U;
        for(unsigned X=0;X<W;X+=stride){
            const unsigned x=X/Scale;
            const auto i=std::size_t{y}*w+x,j=std::size_t{Y}*W+X;
            auto main=base[i],sub=operands[i];
            auto depth=depths[i],sub_depth=operand_depths[i];
            auto mix=mixes[i];bool effect_allowed=allowed[i];
            ColorTween mt=precise?main_tween[i]:ColorTween{},st=precise?operand_tween[i]:ColorTween{};
            for(const auto& r:rows){
                const auto& l=*r.layer;const auto& a=*r.a;
                const bool clip=x>=a.left&&x<a.right;
                const bool visible=r.coverage.visible&&clip&&l.depth>depth;
                const bool operand=r.coverage.operand&&(!l.clip_operand||clip)&&l.depth>sub_depth;
                if(!visible&&!operand)continue;
                std::int64_t sample=X;
                if(a.sample_width>1){
                    const auto relative=std::int64_t{x}-a.sample_origin_x;
                    const auto remainder=((relative%a.sample_width)+a.sample_width)%a.sample_width;
                    sample=(std::int64_t{x}-remainder)*Scale;
                }
                const auto sx=coordinate(hd_floor(r.x+sample*r.dx,denominator),std::int64_t{l.columns}*8,l.wrap_x);
                if(sx<0)continue;
                unsigned sampled_index=0;ColorTween water{};
                const auto color_at=[&](std::int64_t origin)->std::optional<Rgb555>{
                    const auto sy=coordinate(hd_floor(origin+sample*r.dy,denominator),std::int64_t{l.rows}*8,l.wrap_y);
                    if(sy<0)return std::nullopt;
                    const auto tile=l.cells[std::size_t(sy/8)*l.columns+std::size_t(sx/8)];
                    const auto index=l.tiles[tile][std::size_t(sy%8)*8+std::size_t(sx%8)];sampled_index=index;
                    if(l.presentation_water_phase&&(tile==68||tile==69||tile==84||tile==85)){
                        const unsigned first=tile<84?68U:84U,py=static_cast<unsigned>(sy%8),px=(tile-first)*8U+static_cast<unsigned>(sx%8),nx=(px+1U)%16U;
                        const auto next=l.tiles[first+nx/8U][py*8U+nx%8U];
                        if(index&&next)water={l.colors[next],static_cast<std::uint8_t>((*l.presentation_water_phase)[(tile<84?0U:8U)+py]/2U)};
                    }
                    return index?std::optional<Rgb555>{l.colors[index]}:std::nullopt;
                };
                auto color=color_at(r.y);
                if(r.vertical_blend){const auto v0=color_at(r.alt0),v1=color_at(r.alt1);
                    if(v0||v1)color=blend_color(v0.value_or(s.backdrop),v1.value_or(s.backdrop),ColorBlend::average);else color.reset();}
                if(!color)continue;
                const auto tween=precise?(water.weight?water:select(l.presentation_palettes[sampled_index/16U],sampled_index%16U)):ColorTween{};
                if(visible){main=*color;depth=l.depth;mix=l.mix;mt=tween;}
                if(operand){sub=*color;sub_depth=l.depth;st=tween;}
            }
            const auto& o=object[i];
            if(o.visible>depth){main=o.color;depth=o.visible;mix=o.mix;effect_allowed=o.allowed;mt=o.tween;}
            if(o.operand>sub_depth){sub=o.color;sub_depth=o.operand;st=o.tween;}
            ColorBlend op=ColorBlend::none;
            if(s.blend_spans.empty()||(x>=s.blend_spans[y][0]&&x<s.blend_spans[y][1])){
                if(!s.color_effect_rows.empty()&&s.color_effect_rows[y]){
                    const auto& effect=*s.color_effect_rows[y];
                    if(effect_allowed&&(depth||effect.include_backdrop)){op=effect.operation;sub=effect.operand;}
                    st={};
                }else{
                    const auto blend=s.blend_rows.empty()?mix:s.blend_rows[y].value_or(mix);
                    op=sub_depth?blend.covered:blend.uncovered;
                }
            }
            if(op==ColorBlend::none)st={};
            if(precise&&(mt.weight||st.weight)){
                const auto a=mt.weight?mt.next:main,b=st.weight?st.next:sub;
                const auto c0=blend_color(main,sub,op),c1=blend_color(a,sub,op),c2=blend_color(main,b,op),c3=blend_color(a,b,op);
                const unsigned wx=mt.weight,wy=st.weight;
                const auto channel=[&](unsigned shift){return (expand(c0,brightness,shift)*(128U-wx)*(128U-wy)+
                    expand(c1,brightness,shift)*wx*(128U-wy)+expand(c2,brightness,shift)*(128U-wx)*wy+
                    expand(c3,brightness,shift)*wx*wy+8192U)/16384U;};
                out.presentation_rgba[j]=(channel(0)<<24U)|(channel(5)<<16U)|(channel(10)<<8U)|255U;
            }
            out.colors[j]=op==ColorBlend::none?main:blend_color(main,sub,op);
            if(stride>1){
                std::fill_n(out.colors.data()+j+1U,stride-1U,out.colors[j]);
                if(precise)std::fill_n(out.presentation_rgba.data()+j+1U,stride-1U,out.presentation_rgba[j]);
            }
        }
    }
}
} // namespace
