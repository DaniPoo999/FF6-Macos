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
// Each scrolling plane can split a destination pixel once on each axis.
// All pixels on the row share the same cuts. Prepare only distinct source
// combinations and let the normal tile renderer handle wrapping and masks.
struct BattleTileSamples {
    struct Region {
        unsigned left, right, top, bottom, row;
    };
    struct ExtraRow {
        unsigned y, fx, fy;
        const TileLayer* owner = nullptr;
        std::vector<RasterCell> cells{};
    };
    std::vector<std::vector<Region>> regions;
    std::vector<ExtraRow> extra;
    bool has_edges = false;

    static int displacement(unsigned phase, int scroll) {
        const int value = static_cast<int>(phase) + scroll;
        return value / 256 - (value % 256 < 0);
    }
    static void cut(std::vector<unsigned>& edges, int offset) {
        const unsigned edge = static_cast<unsigned>(offset) & 255U;
        if (edge && std::ranges::find(edges, edge) == edges.end())
            edges.push_back(edge);
    }
    static bool moves(const RasterLine& line) {
        return line.enabled && line.battle_scroll != SpriteMotion{};
    }
    // The text page may change during a menu slide. Follow its actual
    // binding, replacing only the gauge cells in the two extra samples.
    // This lets transparent texels reveal the live window and preserves
    // cursor priority, brightness and the original indexed picture.
    void sample_gauges(const RasterScene& scene, const TileLayer& layer) {
        if (layer.battle_gauges.empty()) return;
        for (const auto& g : layer.battle_gauges)
            if (g.first >= layer.cells.size() || !g.length || g.length > g.lower.size() ||
                g.first % layer.columns + g.length > layer.columns || g.palette >= layer.palettes.size())
                throw std::runtime_error("Invalid battle gauge extent");
        std::vector<unsigned> cuts;
        for (unsigned y = 151; y < scene.height; ++y) {
            const auto& line = layer.lines[y];
            if (!line.enabled || !regions[y].empty()) continue;
            const auto sy = coordinate(std::int64_t{line.sample_row.value_or(static_cast<int>(y))} +
                                       line.offset_y, layer.rows * 8, layer.wrap_y);
            if (sy < 0) continue;
            // Partition the row at every independent fractional boundary.
            // Bushido and the party meters belong to the same text page.
            cuts.clear();
            for (const auto& g : layer.battle_gauges) {
                if (sy / 8 != g.first / layer.columns) continue;
                if (cuts.empty()) cuts = {0, 256};
                cut(cuts, g.fraction);
            }
            if (cuts.empty()) continue;
            std::ranges::sort(cuts);
            const auto first = layer.cells.begin() + sy / 8 * layer.columns;
            for (std::size_t n = 1; n < cuts.size(); ++n) {
                auto index = y;
                for (const auto& g : layer.battle_gauges) {
                    if (sy / 8 != g.first / layer.columns) continue;
                    const auto column = g.first % layer.columns;
                    const auto& tiles = cuts[n - 1] < g.fraction ? g.upper : g.lower;
                    for (unsigned i = 0; i < g.length; ++i) {
                        const auto& cell = first[column + i];
                        const auto offset = (cell.flip_y ? 7 - sy % 8 : sy % 8) * 8;
                        const auto a = layer.tiles[cell.tile].begin() + offset;
                        const auto b = layer.tiles.at(tiles[i]).begin() + offset;
                        if (cell.palette == g.palette && std::equal(a, a + 8, b)) continue;
                        if (index == y) {
                            index = scene.height + static_cast<unsigned>(extra.size());
                            extra.push_back({y, 0, 0, &layer, {first, first + layer.columns}});
                        }
                        auto& dest = extra.back().cells[column + i];
                        dest.tile = tiles[i];
                        dest.palette = g.palette;
                    }
                }
                regions[y].push_back({cuts[n - 1], cuts[n], 0, 256, index});
            }
            if (std::ranges::all_of(regions[y], [y](const auto& r) { return r.row == y; }))
                regions[y].clear();
            if (regions[y].size() > 1) has_edges = true;
        }
    }
    explicit BattleTileSamples(const RasterScene& scene, bool smooth) {
        if (!smooth) return;
        const unsigned limit = std::min<unsigned>(scene.height, 151);
        regions.resize(scene.height);
        for (const auto& layer : scene.layers)
            sample_gauges(scene, layer);
        std::vector<unsigned> xs, ys;
        std::vector<SpriteMotion> shifts;
        for (unsigned y = scene.width == 256 ? 4 : 0; y < limit; ++y) {
            shifts.clear();
            for (const auto& layer : scene.layers)
                if (moves(layer.lines[y])) shifts.push_back(layer.lines[y].battle_scroll);
            if (shifts.empty()) continue;
            xs = {0, 256};
            ys = {0, 256};
            for (auto shift : shifts) {
                cut(xs, -shift.x);
                cut(ys, -shift.y);
            }
            // Terrain, foreground and overlay are the three independent
            // scroll sources. Bound scratch storage for unrelated scenes.
            if (xs.size() > 5 || ys.size() > 5) continue;
            std::ranges::sort(xs);
            std::ranges::sort(ys);
            for (unsigned v = 1; v < ys.size(); ++v)
                for (unsigned u = 1; u < xs.size(); ++u) {
                    const unsigned fx = xs[u-1], fy = ys[v-1];
                    unsigned row = y;
                    if (std::ranges::any_of(shifts, [&](SpriteMotion shift) {
                            return displacement(fx, shift.x) || displacement(fy, shift.y);
                        })) {
                        row = scene.height + static_cast<unsigned>(extra.size());
                        extra.push_back({y, fx, fy});
                    }
                    regions[y].push_back({fx, xs[u], fy, ys[v], row});
                }
        }
    }
};
// Resolve only cells touched by moving pieces. Each movement contributes a
// cut at its own translated pixel edge. In every resulting rectangle the
// frontmost opaque texel is constant. Splitting at the *signed* edges keeps
// adjacent parts of a sprite together and lets opposite directions overlap.
class BattleMotionRow {
    struct Cell {
        std::vector<const RasterSprite*> pieces;
        bool moving = false;
    };
    std::vector<Cell> cells;
    std::vector<unsigned> xs, ys;

    static int floor_pixel(int value) {
        return value / 256 - (value % 256 < 0);
    }
    static HdObject sample(const Cell& cell, const SpriteLayer& layer, unsigned x, unsigned y,
                           unsigned fx, unsigned fy) {
        for (const auto* sprite : cell.pieces) {
            const auto motion = sprite->battle_motion;
            const auto sx = std::int64_t{x} - sprite->x + floor_pixel(int(fx) - motion.x);
            const auto sy = std::int64_t{y} - sprite->y + floor_pixel(int(fy) - motion.y);
            if (sx < 0 || sx >= sprite->width || sy < 0 || sy >= sprite->height) continue;
            const auto tx = sprite->flip_x ? sprite->width - 1 - sx : sx;
            const auto ty = sprite->flip_y ? sprite->height - 1 - sy : sy;
            const auto index = sprite->pixels[static_cast<std::size_t>(ty * sprite->width + tx)];
            if (!index) continue;
            const auto& line = layer.lines[y];
            const auto cov = line.coverage.value_or(RasterCoverage{layer.visible, layer.operand});
            const bool clip = x >= line.left && x < line.right;
            const auto& p = sprite->presentation_palette;
            return {sprite->colors[index],
                    static_cast<std::uint16_t>(cov.visible && clip ? sprite->depth : 0U),
                    static_cast<std::uint16_t>(cov.operand && (!layer.clip_operand || clip) ? sprite->depth : 0U),
                    sprite->mix, {p.next[index], p.weight}, sprite->allow_color_effect};
        }
        return {};
    }

  public:
    explicit BattleMotionRow(unsigned width) : cells(width) {}
    void prepare(const SpriteLayer& layer, unsigned y) {
        for (auto& cell : cells) {
            cell.pieces.clear();
            cell.moving = false;
        }
        // The menu and actors can share an enabled object row. Motion
        // samples must still respect the battlefield's final aperture.
        if (!layer.lines[y].enabled || y >= 151 || (cells.size() == 256 && y < 4)) return;
        for (const auto& sprite : layer.sprites) {
            const auto motion = sprite.battle_motion;
            const auto top = std::int64_t{sprite.y} + floor_pixel(motion.y);
            const auto bottom = std::int64_t{sprite.y} + sprite.height - floor_pixel(-motion.y);
            if (y < top || y >= bottom) continue;
            const auto left = std::max<std::int64_t>(0, std::int64_t{sprite.x} + floor_pixel(motion.x));
            const auto right = std::min<std::int64_t>(static_cast<std::int64_t>(cells.size()),
                std::int64_t{sprite.x} + sprite.width - floor_pixel(-motion.x));
            for (auto x = left; x < right; ++x) {
                auto& cell = cells[static_cast<unsigned>(x)];
                cell.pieces.push_back(&sprite);
                cell.moving |= motion != SpriteMotion{};
            }
        }
    }
    bool active(unsigned x, bool scrolling) const {
        return (scrolling || cells[x].moving) && (cells.size() != 256 || (x >= 8 && x < 248));
    }

    template<class Resolve>
    std::uint32_t color(const SpriteLayer* layer, unsigned x, unsigned y,
                        std::span<const BattleTileSamples::Region> regions,
                        const HdObject& stationary, HorizontalEdgeRow* edges, Resolve resolve) {
        const auto& cell = cells[x];
        const BattleTileSamples::Region whole{0, 256, 0, 256, y};
        if (regions.empty()) regions = {&whole, 1};
        if (cell.moving) {
            xs = {0, 256};
            ys = {0, 256};
            for (const auto* piece : cell.pieces) {
                BattleTileSamples::cut(xs, piece->battle_motion.x);
                BattleTileSamples::cut(ys, piece->battle_motion.y);
            }
            std::ranges::sort(xs);
            std::ranges::sort(ys);
        }
        unsigned red = 0, green = 0, blue = 0;
        const auto accumulate = [&](unsigned area, std::uint32_t pixel) {
            red += (pixel >> 24U) * area;
            green += ((pixel >> 16U) & 255U) * area;
            blue += ((pixel >> 8U) & 255U) * area;
        };
        std::uint32_t left_color = 0;
        for (const auto& r : regions) {
            if (!cell.moving) {
                const auto color = resolve(stationary, r.row);
                // Adjacent gauge glyphs differ at just the advancing column.
                // Retain both samples there before reducing to a single pixel.
                if (edges) {
                    if (r.left && color != left_color) {
                        auto& edge = (*edges)[edges->front().fraction ? 1 : 0];
                        edge = {x, r.left, left_color, color};
                    }
                    left_color = color;
                }
                accumulate((r.right - r.left) * (r.bottom - r.top), color);
                continue;
            }
            for (std::size_t v = 1; v < ys.size(); ++v) {
                const auto top = std::max(r.top, ys[v-1]), bottom = std::min(r.bottom, ys[v]);
                if (bottom <= top) continue;
                for (std::size_t u = 1; u < xs.size(); ++u) {
                    const auto left = std::max(r.left, xs[u-1]), right = std::min(r.right, xs[u]);
                    if (right <= left) continue;
                    const auto object = sample(cell, *layer, x, y, left, top);
                    accumulate((right - left) * (bottom - top), resolve(object, r.row));
                }
            }
        }
        const auto channel = [](unsigned sum) { return (sum + 32768U) >> 16U; };
        return (channel(red) << 24U) | (channel(green) << 16U) | (channel(blue) << 8U) | 255U;
    }
};

struct HdRow {
    const AffineLayer* layer{};
    const AffineLine* a{};
    RasterCoverage coverage{};
    std::int64_t x{},y{},dx{},dy{},alt0{},alt1{};
    bool vertical_blend{};
};
// A fractional shift creates a second composite of the same instant.
// Only the positions change. Mark entire logical rows so both color planes,
// sprite priority and all subrows of a moved layer are resolved together.
struct HdMotionSample {
    const CanonicalFrame* base = nullptr;
    std::vector<std::uint8_t> changed;

    void mark_sprite(const RasterSprite& sprite) {
        const auto top = std::max<std::int64_t>(0, sprite.y);
        const auto bottom = std::min<std::int64_t>(static_cast<std::int64_t>(changed.size()),
                                                     std::int64_t{sprite.y} + sprite.height);
        if (top < bottom)
            std::fill(changed.begin() + top, changed.begin() + bottom, 1);
    }
};
std::int64_t hd_floor(std::int64_t n,std::int64_t d){return n/d-(n%d<0?1:0);}
template<unsigned Scale>
void compose_hd(const RasterScene& s,CanonicalFrame& out,
                const std::vector<std::uint16_t>& depths,const std::vector<std::uint16_t>& operand_depths,
                const std::vector<Rgb555>& operands,const std::vector<CompositeBlend>& mixes,
                const std::vector<bool>& allowed,const std::vector<ColorTween>& main_tween,
                const std::vector<ColorTween>& operand_tween,bool precise,bool smooth_objects,
                const BattleTileSamples& tiles, const HdMotionSample& reuse){
    const unsigned w=s.width,h=s.height,W=w*Scale,H=h*Scale;
    const auto count=std::size_t{w}*h;
    auto base=std::move(out.colors);
    out.width=static_cast<std::uint16_t>(W);out.height=static_cast<std::uint16_t>(H);
    out.colors.resize(std::size_t{W}*H);
    out.intensity.resize(H);if(!s.presentation_intensity.empty())out.presentation_intensity.resize(H);
    const bool rgb = precise || smooth_objects;
    if(rgb)out.presentation_rgba.resize(out.colors.size());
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
    const auto& channels = detail::brightness_channels();
    constexpr auto denominator=std::int64_t{256}*Scale*Scale;
    if (tiles.has_edges) out.edges.resize(h);
    detail::render_rows(w, h, Scale, [&](unsigned first, unsigned last) {
        BattleMotionRow motion(smooth_objects ? w : 0);
        std::vector<HdRow> rows;rows.reserve(s.affine_layers.size());
        for(unsigned Y=first*Scale;Y<last*Scale;++Y){
            const unsigned y=Y/Scale,phase=Y%Scale;
            if (smooth_objects && s.objects && !phase) motion.prepare(*s.objects, y);
            std::span<const BattleTileSamples::Region> regions;
            if (y < tiles.regions.size()) regions = tiles.regions[y];
            out.intensity[Y]=s.intensity[y];
            const unsigned brightness=s.presentation_intensity.empty()?unsigned{s.intensity[y]}*16U:s.presentation_intensity[y];
            const auto& shades = channels[brightness];
            if(!s.presentation_intensity.empty())out.presentation_intensity[Y]=s.presentation_intensity[y];
            if (reuse.base && !reuse.changed[y]) {
                const auto start = std::size_t{Y} * W;
                std::copy_n(reuse.base->colors.data() + start, W, out.colors.data() + start);
                if (rgb)
                    std::copy_n(reuse.base->presentation_rgba.data() + start, W,
                                out.presentation_rgba.data() + start);
                continue;
            }
            rows.clear();
            bool native_row = true;
            for(const auto& l:s.affine_layers){
                const auto& a=l.lines[y];if(!a.enabled)continue;
                const auto cov=a.coverage.value_or(RasterCoverage{l.visible,l.operand});
                if(!cov.visible&&!cov.operand)continue;
                if (a.sample_width == 1) native_row = false;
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
            // Plain artwork and mosaic-only rows have one sample per native
            // pixel. Mosaic also disables interpolation towards the next line.
            if(native_row&&phase){
                std::copy_n(out.colors.data()+std::size_t{Y-1U}*W,W,out.colors.data()+std::size_t{Y}*W);
                if(rgb)std::copy_n(out.presentation_rgba.data()+std::size_t{Y-1U}*W,W,out.presentation_rgba.data()+std::size_t{Y}*W);
                continue;
            }
            const unsigned stride=native_row?Scale:1U;
            // Near one texel per step (e.g. the mine cart at 3x), repeats
            // are too rare to pay for testing both coordinates. A vertical
            // pair must also keep both heights fixed across the scanline.
            constexpr auto limit = denominator * 3 / 4;
            const HdRow* single = nullptr;
            if (rows.size() == 1) {
                const auto& r = rows.front();
                if (-limit < r.dx && r.dx < limit && -limit < r.dy && r.dy < limit &&
                    (!r.vertical_blend || r.dy == 0))
                    single = &r;
            }
            for(unsigned X=0;X<W;X+=stride){
                const unsigned x=X/Scale;
                const auto i=std::size_t{y}*w+x,j=std::size_t{Y}*W+X;
                // Within one native pixel only the affine lookup can change.
                // At a zoomed-in scale several samples often hit the same
                // texel. Compare both unwrapped coordinates before reusing
                // the resolved color, including any precise palette blend.
                if (single && X % Scale) {
                    const auto same = [&](std::int64_t start, std::int64_t step) {
                        const auto at = start + X * step;
                        return hd_floor(at, denominator) == hd_floor(at - step, denominator);
                    };
                    if (same(single->x, single->dx) && same(single->y, single->dy)) {
                        out.colors[j] = out.colors[j-1];
                        if (rgb) out.presentation_rgba[j] = out.presentation_rgba[j-1];
                        continue;
                    }
                }
                // Apply depth, masks, palette and color math before weighting
                // coverage. The integer picture remains available independently.
                const auto resolve = [&](const HdObject& o, Rgb555 main, Rgb555 sub,
                    std::uint16_t depth, std::uint16_t sub_depth, CompositeBlend mix,
                    bool effect_allowed, ColorTween mt, ColorTween st, std::uint32_t& pixel) {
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
                    const auto color = op == ColorBlend::none ? main : blend_color(main, sub, op);
                    if (precise && (mt.weight || st.weight))
                        pixel = detail::tween_pixel(shades, color, main, sub, op, mt, st);
                    return color;
                };
                const auto composite = [&](std::size_t source, const HdObject& o, std::uint32_t& tint) {
                    auto main=base[source],sub=operands[source];
                    auto depth=depths[source],sub_depth=operand_depths[source];
                    auto mix=mixes[source];bool effect_allowed=allowed[source];
                    ColorTween mt=precise?main_tween[source]:ColorTween{},st=precise?operand_tween[source]:ColorTween{};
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
                    return resolve(o, main, sub, depth, sub_depth, mix, effect_allowed, mt, st, tint);
                };
                std::uint32_t pixel = 0;
                out.colors[j] = composite(i, object[i], pixel);
                if (smooth_objects && motion.active(x, !regions.empty())) {
                    auto* edges = y >= 151 && regions.size() > 1 && !phase && X % Scale == 0
                                     ? &out.edges[y] : nullptr;
                    pixel = motion.color(s.objects ? &*s.objects : nullptr, x, y, regions, object[i], edges,
                                         [&](const HdObject& o, unsigned row) {
                        std::uint32_t tinted = 0;
                        const auto c = composite(std::size_t{row} * w + x, o, tinted);
                        if (tinted) return tinted;
                        return (shades[(c >> 0U) & 31U] << 24U) | (shades[(c >> 5U) & 31U] << 16U) |
                               (shades[(c >> 10U) & 31U] << 8U) | 255U;
                    });
                }
                if (rgb) out.presentation_rgba[j] = pixel;
                if(stride>1){
                    std::fill_n(out.colors.data()+j+1U,stride-1U,out.colors[j]);
                    if(rgb)std::fill_n(out.presentation_rgba.data()+j+1U,stride-1U,out.presentation_rgba[j]);
                }
            }
        }
    });
}
} // namespace
