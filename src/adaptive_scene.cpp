#include "ff6/adaptive_scene.hpp"
#include "adaptive_effect_edges.hpp"
#include <algorithm>
#include <stdexcept>
namespace ff6 {
namespace {
void shift(SpriteLayer& objects,int margin) {
    for(auto& sprite:objects.sprites)sprite.x+=margin;
    for(auto& row:objects.lines){row.left=static_cast<std::uint16_t>(row.left+margin);row.right=static_cast<std::uint16_t>(row.right+margin);}
}
void extend_cinematic_particles(SpriteLayer& objects,int margin,std::uint16_t width) {
    // Preserve the original screen and publication order. Only explicitly
    // environmental sprites receive a continuation of their existing periodic
    // particle field, not the finite logo, characters or credit text.
    std::vector<RasterSprite> expanded;
    expanded.reserve(objects.sprites.size()*3);
    const auto trim=[&](RasterSprite& sprite,bool side_only,bool center_only){
        for(unsigned y=0;y<sprite.height;++y)for(unsigned x=0;x<sprite.width;++x){
            const auto dx=sprite.x+static_cast<int>(sprite.flip_x?sprite.width-1-x:x);
            const bool center=dx>=margin&&dx<margin+256;
            if((side_only&&center)||(center_only&&!center))
                sprite.pixels[y*sprite.width+x]=0;
        }
    };
    for(auto original:objects.sprites){
        original.x+=margin;
        if(!original.adaptive_repeat_x)trim(original,false,true);
        expanded.push_back(original);
        if(!original.adaptive_repeat_x)continue;
        const int period=original.adaptive_repeat_x;
        for(int offset:{-period,period}){
            auto sprite=original;sprite.x+=offset;
            if(sprite.x+sprite.width<=0||sprite.x>=width)continue;
            trim(sprite,true,false);
            expanded.push_back(std::move(sprite));
        }
    }
    objects.sprites=std::move(expanded);
    for(auto& line:objects.lines){line.left=0;line.right=width;}
}
void relocate(TileLayer& layer,int margin,std::uint16_t width,AdaptiveTileMode mode) {
    layer.adaptive_margin=margin;layer.adaptive_mode=mode;
    for(auto& line:layer.lines){
        // Local masks and cropped overlays are never turned into full-frame effects.
        const bool full=(line.left==0&&line.right==256)||(line.left==8&&line.right==248);
        if(line.adaptive_clip && mode!=AdaptiveTileMode::clipped) {
            const auto span=*line.adaptive_clip;
            const int left=std::clamp(int(span[0])+margin,0,int(width));
            const int right=std::max(left,std::clamp(int(span[1])+margin,0,int(width)));
            line.left=static_cast<std::uint16_t>(left);line.right=static_cast<std::uint16_t>(right);
        }else if(mode!=AdaptiveTileMode::clipped&&full){line.left=0;line.right=width;}
        else{line.left=static_cast<std::uint16_t>(line.left+margin);line.right=static_cast<std::uint16_t>(line.right+margin);}
    }
}
void extend_affine(AffineLayer& layer,int margin,std::uint16_t width,bool extend) {
    for(auto& line:layer.lines){
        line.source_x-=margin*line.step_x;line.source_y-=margin*line.step_y;
        if(line.adaptive_vertical_blend_y)
            for(auto& sy:*line.adaptive_vertical_blend_y)sy-=margin*line.step_y;
        line.sample_origin_x+=margin;
        const bool full=(line.left==0&&line.right==256)||(line.left==8&&line.right==248);
        if(extend&&full){line.left=0;line.right=width;}
        else{line.left=static_cast<std::uint16_t>(line.left+margin);line.right=static_cast<std::uint16_t>(line.right+margin);}
    }
}
// Decorative policies for the 56 authentic backgrounds, following the
// reference project's documented distinction between seamless maps and
// mirrored terrain. Floor reflection bounds are per-artwork, not per-window.
AdaptiveTileMode battle_ground_mode(std::optional<std::uint8_t> id){
    if(!id)return AdaptiveTileMode::mirrored_full;
    constexpr std::array<unsigned,18> repeat{2,7,12,15,16,21,23,24,27,28,29,31,33,35,44,46,47,54};
    return std::ranges::find(repeat,*id)!=repeat.end()?AdaptiveTileMode::periodic_full:AdaptiveTileMode::mirrored_full;
}
unsigned battle_floor_row(std::optional<std::uint8_t> id,unsigned y){
    // These are visual continuation boundaries for the original backgrounds;
    // a narrower reflection band avoids repeating upper buildings/props.
    constexpr std::array<unsigned,56> turn{80,80,80,80,80,80,80,0,104,80,80,80,80,128,96,112,
        136,80,80,104,80,80,80,96,104,96,96,88,88,88,112,0,
        144,104,88,96,100,80,96,100,80,80,80,88,80,88,88,80,80,80,80,80,80,80,112,80};
    const unsigned start=id&&*id<turn.size()?turn[*id]:80;
    if(!start)return y%256;
    const unsigned rows=151-start,phase=(y-151)%(2*rows);
    return phase<rows?150-phase:start+phase-rows;
}
bool use_special_ground(TileLayer& layer,int margin){
    if(!layer.adaptive_ground_art||layer.adaptive_ground_art->enemy_side||layer.columns!=32||layer.rows!=32)return false;
    const auto& art=*layer.adaptive_ground_art;
    if(art.cells.size()!=64*32)return false;
    auto cells=layer.cells;auto tiles=layer.tiles;
    std::array<std::uint16_t,2> depth{4,7};
    for(unsigned y=0;y<19;++y)for(unsigned x=0;x<32;++x){
        const auto& original=cells[y*32+x];
        const auto& reference=art.cells[y*64+x+16];
        if(reference.available&&original.available)depth[reference.depth==7]=original.depth;
    }
    layer.cells=art.cells;layer.tiles=art.tiles;
    for(auto& cell:layer.cells)cell.depth=depth[cell.depth==7];
    const auto offset=static_cast<std::uint32_t>(layer.tiles.size());
    layer.tiles.insert(layer.tiles.end(),tiles.begin(),tiles.end());
    // The currently published canonical center (including priority alterations
    // and retained tile ownership) is authoritative over decorative expansion.
    const unsigned center_rows=art.laid_floor?19:32;
    for(unsigned y=0;y<center_rows;++y)for(unsigned x=0;x<32;++x){
        auto cell=cells[y*32+x];cell.tile+=offset;
        layer.cells[y*64+x+16]=cell;
    }
    layer.columns=64;
    layer.adaptive_mode=AdaptiveTileMode::continued;
    layer.adaptive_margin=margin;
    for(auto& row:layer.lines){
        // Original static scenery publishes wrapping 256-wide scroll values.
        // Recover the equivalent signed small displacement before anchoring
        // the wider physical art (e.g. original 252 is a four-dot left shake).
        const auto n=(std::int64_t{row.offset_x}+128)%256;
        row.offset_x=static_cast<int>(n<0?n+256:n);
    }
    return true;
}
// Preserve the singular statues at the center of the endgame backgrounds.
// The side ranges are the reference's independently identified light/cloud
// strips in the *original* 32-tile page (not imported art or a mirror of
// the statue itself). Retain the actual published cells and palettes.
bool use_statue_ground(TileLayer& layer,int margin){
    if(!layer.adaptive_battle_ground)return false;
    const unsigned id=*layer.adaptive_battle_ground;
    if(id<51||id>53||(layer.columns!=32&&layer.columns!=64)||
       layer.rows!=32||std::ranges::any_of(layer.lines,[](const auto& row){return row.offset_x!=0;}))return false;
    const auto columns=layer.columns;const auto original=layer.cells;
    std::vector<RasterCell> extended;extended.reserve(64U*32U);
    for(unsigned row=0;row<32;++row)for(int col=-16;col<48;++col){
        int source=col;bool flip=false;
        if(col<0){
            // At extreme widths do not let the reflected range wander back
            // into the figures. Use only observed ambient strips in the
            // original picture, not successive copies of the sculpture.
            const int first=id==53?0:id==52?24:20;
            const int extent=id==53?6:32-first;
            const int offset=id==51?(row<11?0:10):id==52?2:0;
            const int phase=(-1-col+offset)%(2*extent);
            flip=phase<extent;source=first+(flip?phase:2*extent-1-phase);
        }else if(col>=32){
            const int extent=id==51?12:8;
            const int phase=(col-32)%(2*extent);
            flip=phase<extent;source=31-(flip?phase:2*extent-1-phase);
        }
        auto cell=original[row*columns+static_cast<unsigned>(source)];cell.flip_x^=flip;
        extended.push_back(cell);
    }
    layer.cells=std::move(extended);layer.columns=64;
    layer.adaptive_mode=AdaptiveTileMode::continued;layer.adaptive_margin=margin;
    for(auto& row:layer.lines)row.offset_x=128;
    return true;
}
void add_battle_floor(RasterScene& scene,const TileLayer& source,int margin){
    // Whole viewport, including the spaces BETWEEN the windows and below
    // them. Use a separate low-priority plane so the menus still win ties.
    auto floor=source;
    for(unsigned y=0;y<floor.lines.size();++y){
        if(y<151){floor.lines[y].enabled=false;continue;}
        const unsigned ref=source.adaptive_ground_art&&source.adaptive_ground_art->laid_floor?
            y:battle_floor_row(source.adaptive_battle_ground,y);
        floor.lines[y]=source.lines[std::min(ref,150U)];auto& row=floor.lines[y];
        row.sample_row=static_cast<std::int32_t>(ref<151?row.sample_row.value_or(static_cast<int>(ref)):static_cast<int>(ref));
        row.enabled=true;row.left=0;row.right=scene.width;row.adaptive_clip.reset();
        if(scene.adaptive_battle_opening){
            row.blend=ColorBlend::subtract;
            row.operand=source.lines[150].operand;
        }
    }
    floor.adaptive_mode=battle_ground_mode(source.adaptive_battle_ground);
    floor.adaptive_margin=margin;floor.clip_operand=true;
    if(!use_special_ground(floor,margin)&&use_statue_ground(floor,margin)){
        // The extra ground under the command windows is decorative only.
        // Mirroring the bottom of the statue itself below the old battle
        // area makes an upside-down second boss. Use its own ambient rays
        // and clouds throughout that added floor instead.
        auto cells=floor.cells;
        const unsigned extent=*source.adaptive_battle_ground==51?12U:8U;
        for(unsigned y=0;y<floor.rows;++y)for(unsigned x=0;x<64;++x){
            const unsigned phase=x%(2U*extent);
            const bool flip=phase>=extent;
            const auto idx=16U+32U-extent+(flip?2U*extent-1U-phase:phase);
            auto cell=cells[y*64U+idx];cell.flip_x^=flip;
            floor.cells[y*64U+x]=cell;
        }
    }
    // Keep the battlefield's relative priorities below the window planes.
    // A low overlay (3) can be both visible and an operand. Terrain wins
    // the main-pixel tie while the overlay can still supply its lighting.
    for(auto& cell:floor.cells)cell.depth=cell.depth>=7?3:1;
    scene.layers.push_back(std::move(floor));
}
// Compare the decoded artwork, since the same tile can have multiple
// indices. Repeating the actual period keeps symbols upright and a flat
// terminal band flat instead of reflecting a silhouette into the floor.
int surface_period(const TileLayer& source){
    const int height=source.adaptive_surface_height;
    if(!height||height>=8*source.rows)return 0;
    const auto end=source.cells.begin()+(height/8)*source.columns;
    for(int rows=1;rows*16<=height;++rows){
        const auto count=rows*source.columns;
        if(std::equal(end-count,end,end-2*count,[&](const auto& a,const auto& b){
            return a.available&&b.available&&a.palette==b.palette&&
                a.flip_x==b.flip_x&&a.flip_y==b.flip_y&&a.depth==b.depth&&
                source.tiles[a.tile]==source.tiles[b.tile];
        }))return rows*8;
    }
    return 0;
}
void add_battle_effect_floor(RasterScene& scene,const TileLayer& source,int margin){
    // A wash can cover one repeating page or both independently sampled
    // pages. Never extend a finite beam, mask or hidden task into the floor.
    const bool paired=source.adaptive_battle_preference==AdaptiveTileMode::continued&&
        source.adaptive_surface_height!=0;
    if((!paired&&source.adaptive_battle_preference!=AdaptiveTileMode::periodic_full) ||
       (!source.visible&&!source.operand) || source.lines.size()<224 ||
       std::ranges::any_of(source.lines,[](const auto& r){return r.adaptive_clip.has_value();}))return;
    if(!source.lines[150].enabled)return;
    auto floor=source;
    for(auto& cell:floor.cells)
        cell.depth=cell.depth<=3?1:cell.depth<7?2:cell.depth<10?4:5;
    // Match direct constant or repeating 32/64-line source scroll where
    // it actually agrees over the final two periods.
    unsigned repeat=0;
    for(unsigned period:{32U,64U}){
        const auto end=source.lines.begin()+151;
        if(std::equal(end-period,end,end-2*period,[](const auto& a,const auto& b){
            return a.offset_x==b.offset_x&&a.offset_y==b.offset_y;
        })){repeat=period;break;}
    }
    const int height=source.adaptive_surface_height;
    const int period=surface_period(source);
    // An unfolding projection holds one source row by cancelling the
    // screen row with its offset. Never reveal the still hidden texture.
    bool held=!repeat;
    for(unsigned dy=1;dy<=4;++dy)
        held=held&&std::int64_t{source.lines[150].offset_y}+dy==source.lines[150-dy].offset_y;
    for(unsigned y=0;y<floor.lines.size();++y){
        auto& row=floor.lines[y];
        if(y<151){row.enabled=false;continue;}
        const unsigned ref=repeat?151-repeat+(y-151)%repeat:150;
        row=source.lines[ref];
        row.enabled=true;row.left=0;row.right=scene.width;row.adaptive_clip.reset();
        const auto block=unsigned(row.sample_width);
        const int sample=static_cast<int>(y-y%block);
        row.sample_row=held?source.lines[150].sample_row.value_or(150):sample;
        if(!repeat&&!held&&paired&&height==8*source.rows){
            // A fully painted projected plane has no vacant rows. Continue
            // the outgoing slope instead of snapping to a straight scroll.
            const auto& prior=source.lines[146];
            const auto project=[sample](int value,int previous,int extent){
                // Take the short displacement across a wrapping seam.
                auto delta=(std::int64_t{value}-previous)%extent;
                if(delta>extent/2)delta-=extent;
                if(delta<-extent/2)delta+=extent;
                return static_cast<int>((value+delta*(sample-150)/4)%extent);
            };
            row.offset_x=project(row.offset_x,prior.offset_x,source.columns*8);
            row.offset_y=project(row.offset_y,prior.offset_y,height);
        }
        // Respect all authored rows first. A short full-screen texture can
        // end only a few dots below the windows. Fold the vertical sample
        // back into the last four tile rows only for non-repeating art.
        const auto sy=std::int64_t{*row.sample_row}+row.offset_y;
        if(!held&&height>0&&height<8*source.rows&&sy>=height&&sy<2*height){
            const int beyond=static_cast<int>(sy)-height;
            const int band=std::min(32,height);
            const int phase=beyond%(2*band);
            const int back=period?period-beyond%period:
                (phase<band?phase+1:2*band-phase);
            row.sample_row=height-back-row.offset_y;
        }
        if(scene.adaptive_battle_opening){
            row.blend=ColorBlend::subtract;
            row.operand=source.lines[150].operand;
        }
    }
    floor.adaptive_mode=*source.adaptive_battle_preference;
    floor.adaptive_margin=margin;
    floor.clip_operand=true;
    scene.layers.push_back(std::move(floor));
}
// The ending table uses two native 256-dot pages: a unique patched
// illustration followed by the unpatched table. Its subtractive light mask
// is a single 256-dot page with a measured 45-degree diagonal (x+y).
// Continue this authored mask along its diagonal on the added columns,
// with its solid shadow saturated past the valid source rows.
void extend_cast_light(TileLayer& layer){
    if(layer.columns!=64||layer.rows!=32||!layer.operand)return;
    const auto original=layer.cells;
    for(int y=0;y<32;++y)for(int x=0;x<64;++x){
        const int logical=x-16;
        const int source_x=std::clamp(logical,0,31);
        const int sy=std::clamp(y+logical-source_x,0,29);
        layer.cells[static_cast<unsigned>(y*64+x)]=
            original[static_cast<unsigned>((logical>=0&&logical<32?y:sy)*64+source_x)];
    }
    for(auto& row:layer.lines)row.offset_x+=128;
    layer.wrap_x=false;
}
void add_menu_ground(RasterScene& scene,const TileLayer& source,int margin) {
    if(!source.adaptive_menu_pattern || source.palettes.empty())return;
    // The full-screen menu background is independent of the window boxes.
    // Tile the actual theme in canonical coordinates, not from the current
    // left edge of the drawable: resizing must not jump the pattern. Grade
    // once using the menu owner's published color-band recipe. Do not copy
    // per-window scroll, clips or cursor/mosaic animation into the surround.
    TileLayer ground;
    ground.columns=ground.rows=4;
    ground.tiles=source.tiles;ground.palettes=source.palettes;
    const auto& pattern=*source.adaptive_menu_pattern;
    for(const auto tile:pattern)ground.cells.push_back({tile,0,1,false,false,true});
    ground.lines=source.lines;ground.wrap_x=true;ground.wrap_y=true;
    for(auto& row:ground.lines){
        row.enabled=true;row.offset_x=-margin;row.offset_y=1;row.sample_width=1;row.sample_row.reset();
        row.adaptive_clip.reset();row.coverage.reset();row.left=0;row.right=scene.width;
    }
    scene.layers.push_back(std::move(ground));
}
}
Rgb555 adaptive_title_sky_color(const CanonicalFrame& frame) {
    // The title sky is normally an opaque dark-coloured tile, not the
    // (black) hardware backdrop. Sample only the authored outermost strip;
    // the most frequent colour ignores isolated lightning and never samples
    // the title lettering. No protected artwork is duplicated.
    std::array<unsigned,32768> counts{};
    for(unsigned y=0;y<frame.height;++y)for(unsigned x=0;x<8;++x){
        ++counts[frame.colors[y*frame.width+x]];
        ++counts[frame.colors[y*frame.width+frame.width-1-x]];
    }
    return static_cast<Rgb555>(std::distance(counts.begin(),std::max_element(counts.begin(),counts.end())));
}
CanonicalFrame expand_finite_title_picture(const CanonicalFrame& canonical,std::uint16_t width) {
    if(canonical.width!=256 || canonical.height!=224 || width<=256 || width>512 || width%2)
        throw std::invalid_argument("Invalid finite title extent");
    const unsigned margin=(width-256U)/2U;
    CanonicalFrame picture{width,canonical.height,
        std::vector<Rgb555>(std::size_t{width}*canonical.height,adaptive_title_sky_color(canonical)),canonical.intensity};
    for(unsigned y=0;y<canonical.height;++y)
        std::copy_n(canonical.colors.begin()+y*256U,256,picture.colors.begin()+y*width+margin);
    return picture;
}
static RasterScene expand_scene(const RasterScene& canonical,std::uint16_t width,AdaptiveScene kind,bool fill_menu_ground){
    if(width<=256 || width>512 || width%2 || canonical.width!=256 || canonical.height!=224)
        throw std::invalid_argument("Invalid adaptive composition extent");
    const int margin=(int(width)-256)/2;
    auto scene=canonical;scene.width=width;
    if(kind==AdaptiveScene::terrain_cinematic)scene.cinematic_inset=0;
    std::optional<TileLayer> menu;
    for(std::size_t i=0;i<scene.layers.size();++i){
        auto& layer=scene.layers[i];
        if(layer.adaptive_menu_pattern&&!menu)menu=layer;
        auto mode=AdaptiveTileMode::clipped;
        // For each known scene, only actual scenery layers extend. Logos, text,
        // menus, enemies, and local spell task graphics are never mirrored.
        switch(kind){
        case AdaptiveScene::battle:
            if(i==0 && canonical.layers.size()>=3){
                mode=battle_ground_mode(layer.adaptive_battle_ground);
                for(unsigned y=0;y<4&&y<layer.lines.size();++y)layer.lines[y].enabled=true;
            }else if(layer.adaptive_battle_preference){
                mode=*layer.adaptive_battle_preference;
                if(mode==AdaptiveTileMode::continued)extend_effect_edges(layer,margin);
                // The original four-row display cutoff is not a spell contour.
                // Reveal these actual sampled rows for published wide effects.
                for(unsigned y=0;y<4&&y<layer.lines.size();++y){
                    auto& row=layer.lines[y];
                    if(row.adaptive_clip || mode==AdaptiveTileMode::periodic_full ||
                       mode==AdaptiveTileMode::mirrored_full || mode==AdaptiveTileMode::continued ||
                       mode==AdaptiveTileMode::finite_effect)row.enabled=true;
                }
            }
            break;
        case AdaptiveScene::battle_tier:
            // There are one or two independently owned terrain pages. During
            // the scroll the row split follows their source-row ownership,
            // not the old horizontal clip. The lower cinematic band is
            // intentionally dark while the game removes its command windows;
            // do not reflect the unique sculpture upside down into that band.
            mode=battle_ground_mode(layer.adaptive_battle_ground);
            for(unsigned y=0;y<layer.lines.size();++y){
                auto& row=layer.lines[y];
                if(y<4){
                    const int source_row=int(y)+row.offset_y;
                    row.enabled=scene.layers.size()==1||
                        (i==0?source_row>=0:(source_row>=0&&source_row<152));
                }else if(y>=151)row.enabled=false;
            }
            break;
        case AdaptiveScene::title: break; // finite logo/fire artwork: never repeat lettering
        case AdaptiveScene::title_town: if(i==0)mode=AdaptiveTileMode::mirrored_full;break;
        case AdaptiveScene::opening: if(i<2)mode=AdaptiveTileMode::mirrored;break;
        case AdaptiveScene::terrain_cinematic: mode=AdaptiveTileMode::continued;break;
        case AdaptiveScene::cast_cinematic:
        case AdaptiveScene::book:
            if(i==0)mode=AdaptiveTileMode::continued;
            else if(i==1&&layer.columns==64&&layer.rows==32&&layer.operand){
                extend_cast_light(layer);mode=AdaptiveTileMode::continued;
            }
            break;
        default:break;
        }
        if(kind==AdaptiveScene::battle&&canonical.adaptive_battle_opening&&
           layer.lines.size()>150&&(i==0||layer.adaptive_battle_preference)){
            layer.lines[0].blend=ColorBlend::subtract;
            layer.lines[0].operand=layer.lines[1].operand;
        }
        // Monster copies temporarily move into BG1 for some attack effects.
        // Extend only that picture, with its current (possibly changed) palette,
        // line scroll, visibility and priority, not a detached sprite.
        if(kind==AdaptiveScene::battle&&mode!=AdaptiveTileMode::clipped&&
           layer.adaptive_ground_art&&layer.adaptive_ground_art->enemy_side&&layer.columns==32&&layer.rows==32){
            const auto& art=*layer.adaptive_ground_art;
            std::vector<RasterCell> cells(64*32,{256,0,8,false,false,false});
            for(unsigned row=0;row<32;++row)for(unsigned col=0;col<32;++col)
                cells[row*64+col]=layer.cells[row*32+col];
            const auto base=static_cast<std::uint32_t>(layer.tiles.size());
            layer.tiles.insert(layer.tiles.end(),art.tiles.begin(),art.tiles.end());
            for(unsigned i=0;i<cells.size();++i){
                auto cell=art.cells[i];
                if(!cell.available)continue;
                // Original cells beat the side artwork where another occupied
                // image shares the copied layer.
                if(cells[i].available&&std::ranges::any_of(layer.tiles[cells[i].tile],
                    [](auto dot){return dot!=0;}))continue;
                for(const auto& original:layer.cells)
                    if(original.available&&original.palette==cell.palette){
                        cell.depth=original.depth;break;
                    }
                cell.tile+=base;cells[i]=cell;
            }
            layer.cells=std::move(cells);layer.columns=64;
            mode=AdaptiveTileMode::finite_effect;
        }
        relocate(layer,margin,width,mode);
        if((kind==AdaptiveScene::battle&&(i==0||mode==AdaptiveTileMode::mirrored_full))||kind==AdaptiveScene::battle_tier)
            if(!use_special_ground(layer,margin))use_statue_ground(layer,margin);
    }
    for(auto& layer:scene.affine_layers){
        const bool effect=kind==AdaptiveScene::battle&&layer.adaptive_battle_effect;
        // The summon transform includes the four original overscan rows,
        // just like the tile and object planes on the same battlefield.
        if(effect)for(unsigned y=0;y<4&&y<layer.lines.size();++y)layer.lines[y].enabled=true;
        extend_affine(layer,margin,width,kind==AdaptiveScene::opening||kind==AdaptiveScene::terrain_cinematic||
                      effect);
    }
    if(scene.objects){
        if(kind==AdaptiveScene::opening||kind==AdaptiveScene::title||kind==AdaptiveScene::title_town)
            extend_cinematic_particles(*scene.objects,margin,width);
        else if(kind==AdaptiveScene::terrain_cinematic&&scene.objects->extended_cast){
            auto& objects=*scene.objects;
            const auto& cast=*objects.extended_cast;
            if(cast.first>objects.sprites.size())throw std::invalid_argument("Invalid cinematic sprite range");
            objects.sprites.resize(cast.first);
            for(const auto& actor:cast.sprites)
                if(actor.x+actor.width>-margin&&actor.x<256+margin)objects.sprites.push_back(actor);
            objects.extended_cast.reset();
            shift(objects,margin);
            for(auto& line:objects.lines){line.left=0;line.right=width;}
        }
        else shift(*scene.objects,margin);
        if(kind==AdaptiveScene::end){
            for(auto& sprite:scene.objects->sprites)if(sprite.adaptive_pixels)sprite.pixels=*sprite.adaptive_pixels;
            for(auto& line:scene.objects->lines){line.left=0;line.right=width;}
        }
        if(kind==AdaptiveScene::battle){
            for(auto& sprite:scene.objects->sprites){
                if(sprite.adaptive_pixels)sprite.pixels=*sprite.adaptive_pixels;
                if(sprite.adaptive_escape){
                    const auto& m=*sprite.adaptive_escape;
                    // Use the group's common unwrapped displacement. The
                    // native duration still suffices at ordinary widths;
                    // only if an exceptionally wide viewport needs more
                    // travel do we scale the visual path proportionally.
                    // Never move the rider and armor independently.
                    int extra=0;
                    if(m.displacement!=0&&m.native_distance){
                        const bool right=m.displacement>0;
                        const int required=right?256+margin-m.initial_left+1:m.initial_right+margin+1;
                        const int additional=std::max(0,required-int(m.native_distance));
                        const int progress=std::min(std::abs(m.displacement),int(m.native_distance));
                        extra=(progress*additional+int(m.native_distance)-1)/int(m.native_distance);
                        if(!right)extra=-extra;
                    }
                    sprite.x=m.unwrapped_x+margin+extra;
                }
            }
            // Live menus and effect sprites share this plane; their geometry
            // remains finite, while the viewport clip no longer cuts actors.
            for(std::size_t y=0;y<scene.objects->lines.size();++y){
                auto& line=scene.objects->lines[y];line.left=0;line.right=width;
                if(y<4)line.enabled=true;
            }
        }
    }
    for(auto& span:scene.blend_spans) {
        if(span[0]==0&&span[1]==256){span={0,width};}
        else{span[0]=static_cast<std::uint16_t>(span[0]+margin);span[1]=static_cast<std::uint16_t>(span[1]+margin);}
    }
    if(kind==AdaptiveScene::battle&&canonical.adaptive_battle_opening&&scene.operand_fallback_rows.size()>150)
        scene.operand_fallback_rows[0]=scene.operand_fallback_rows[1];
    if(kind==AdaptiveScene::battle && canonical.layers.size()>=3){
        add_battle_floor(scene,canonical.layers.front(),margin);
        for(std::size_t i=1;i<canonical.layers.size();++i)
            add_battle_effect_floor(scene,canonical.layers[i],margin);
    }
    if(kind==AdaptiveScene::title) {
        // Fill only the new side strips with the original title's sky colour.
        // Changing scene.backdrop would also change the authored centre.
        TileLayer side;side.columns=side.rows=1;side.tiles.resize(1);side.tiles[0].fill(1);
        side.palettes.resize(1);side.palettes[0][1]=adaptive_title_sky_color(render_scene(canonical));
        side.cells.push_back({0,0,1});side.lines.resize(scene.height);
        for(auto& line:side.lines){line.left=0;line.right=static_cast<std::uint16_t>(margin);}
        auto right=side;
        for(auto& line:right.lines){line.left=static_cast<std::uint16_t>(256+margin);line.right=width;}
        scene.layers.push_back(std::move(side));scene.layers.push_back(std::move(right));
        // During the logo reveal only its horizontal band selects the right
        // map page. Rows still selecting the authentic left-page cloud/sky
        // scenery may continue outside the old frame, without ever sampling
        // the adjacent title artwork or flames.
        if(!canonical.layers.empty()&&canonical.layers.front().columns==64){
            auto environment=canonical.layers.front();
            for(auto& row:environment.lines){
                row.enabled=row.enabled&&row.offset_x==0;
                row.left=0;row.right=static_cast<std::uint16_t>(margin);
            }
            environment.adaptive_mode=AdaptiveTileMode::mirrored_full;
            environment.adaptive_margin=margin;
            auto other=environment;
            for(auto& row:other.lines){row.left=static_cast<std::uint16_t>(margin+256);row.right=width;}
            scene.layers.push_back(std::move(environment));scene.layers.push_back(std::move(other));
        }
    }
    if(menu&&kind==AdaptiveScene::menu&&fill_menu_ground)add_menu_ground(scene,*menu,margin);
    // Combat windows are overlays on the battlefield, not a separate field
    // menu screen. The authored ground/effect floor supplies their surround;
    // never expose window wallpaper when an attack blacks out the field.
    return scene;
}
RasterScene expand_adaptive_scene(const RasterScene& canonical,std::uint16_t width,AdaptiveScene kind){
    return expand_scene(canonical,width,kind,true);
}
RasterScene expand_adaptive_menu_overlay(const RasterScene& canonical,std::uint16_t width){
    return width==256?canonical:expand_scene(canonical,width,AdaptiveScene::menu,false);
}

std::optional<RasterScene> expand_adaptive_tall_menu(const RasterScene& canonical,std::uint16_t height){
    if(canonical.width!=256||canonical.height!=224||height<=224||height>262||height%2||
       !canonical.affine_layers.empty())return {};
    const auto theme=std::ranges::find_if(canonical.layers,[](const auto& layer){
        return layer.adaptive_menu_pattern.has_value()&&!layer.palettes.empty();
    });
    if(theme==canonical.layers.end())return {};
    const int margin=(int(height)-224)/2;
    auto scene=canonical;scene.height=height;
    const auto shift_rows=[&]<class T>(std::vector<T>& rows){
        if(rows.empty())return;
        const auto old=rows;rows.resize(height);
        for(int y=0;y<height;++y)rows[static_cast<unsigned>(y)]=old[static_cast<unsigned>(std::clamp(y-margin,0,223))];
    };
    for(auto& layer:scene.layers){
        shift_rows(layer.lines);
        for(int y=0;y<height;++y){
            auto& line=layer.lines[static_cast<unsigned>(y)];
            line.offset_y-=margin;
            if(line.sample_row)*line.sample_row+=margin;
            if(y<margin||y>=margin+224)line.enabled=false;
        }
    }
    if(scene.objects){
        for(auto& sprite:scene.objects->sprites)sprite.y+=margin;
        shift_rows(scene.objects->lines);
        for(int y=0;y<height;++y)if(y<margin||y>=margin+224)
            scene.objects->lines[static_cast<unsigned>(y)].enabled=false;
    }
    shift_rows(scene.intensity);shift_rows(scene.presentation_intensity);
    shift_rows(scene.blend_rows);shift_rows(scene.blend_spans);
    shift_rows(scene.operand_fallback_rows);shift_rows(scene.color_effect_rows);
    // Only the original wallpaper surrounds the centered menu, never another
    // row of labels, portraits or windows. Keep the native panel colors and
    // continue the same tile phase and nearest authentic shade into new rows.
    TileLayer ground;
    ground.columns=ground.rows=4;ground.tiles=theme->tiles;ground.palettes=theme->palettes;
    for(auto tile:*theme->adaptive_menu_pattern)ground.cells.push_back({tile,0,1,false,false,true});
    ground.lines=theme->lines;shift_rows(ground.lines);
    for(int y=0;y<height;++y){
        auto& line=ground.lines[static_cast<unsigned>(y)];
        line.enabled=y<margin||y>=margin+224;line.offset_x=0;line.offset_y=1-margin;
        line.sample_width=1;line.sample_row.reset();line.adaptive_clip.reset();line.coverage.reset();
        line.left=0;line.right=256;
    }
    scene.layers.push_back(std::move(ground));return scene;
}
}
