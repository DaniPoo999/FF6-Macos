#include "rom-materials/world_castle_particle_strip.macros.inc"
#include "world_airship.hpp"
#include "rom-materials/world_onfoot_camera_x_bias.macros.inc"
#include "rom-materials/world_onfoot_camera_y_bias.macros.inc"
#include "rom-materials/world_airship_primary_palette.macros.inc"
#include "rom-materials/world_falcon_primary_palette.macros.inc"
#include "rom-materials/world_dismount_character_palette.macros.inc"
#include "rom-materials/world_ship_palette_choices.macros.inc"
#include "rom-materials/world_airship_tile_address.macros.inc"
#include "rom-materials/world_minimap_tile_address.macros.inc"
#include "rom-materials/world_misc_tile_address.macros.inc"
#include "rom-materials/world_character_tile_address.macros.inc"
#include "rom-materials/world_minimap_position_local_tile.macros.inc"
#include "rom-materials/world_minimap_direction_local_tile.macros.inc"
#include "rom-materials/world_rider_copy_layout.macros.inc"
#include "rom-materials/world_flight_sprite_origin.macros.inc"
#include "rom-materials/world_judgment_copy_destination.macros.inc"
#include "rom-materials/world_judgment_copy_count.macros.inc"
#include "rom-materials/world_judgment_source_color.macros.inc"
#include "rom-materials/world_auxiliary_object_palette.macros.inc"
#include "rom-materials/world_smoke_source_palette.macros.inc"
#include "rom-materials/world_travel_character_palette.macros.inc"
#include "rom-materials/world_airship_overlay_palette.macros.inc"
#include "rom-materials/world_character_frame_base.macros.inc"
#include "rom-materials/world_character_forest_frame_shift.macros.inc"
#include "rom-materials/world_character_screen_origin.macros.inc"
#include "rom-materials/world_airship_ground_screen_x.macros.inc"
#include "rom-materials/falcon_wake_height.macros.inc"
#include "rom-materials/world_fog_vertical_origin.macros.inc"
#include "rom-materials/world_fog_horizontal_origin.macros.inc"
#include "rom-materials/world_fog_column_count.macros.inc"
#include "rom-materials/world_fog_row_layout.macros.inc"
#include "rom-materials/world_fog_sprite_styles.macros.inc"
#include "rom-materials/world_castle_sprite_y.macros.inc"
#include "rom-materials/world_castle_motion_step.macros.inc"
#include "rom-materials/world_castle_sprite_x.macros.inc"
#include "rom-materials/world_castle_image_base.macros.inc"
#include "rom-materials/world_travel_altitude_gain.macros.inc"
#include "rom-materials/world_ship_frame_base.macros.inc"
#include "rom-materials/world_ship_frame_period.macros.inc"
#include "rom-materials/world_ship_sprite_origin.macros.inc"
#include "rom-materials/world_travel_arrow_frames.macros.inc"
#include "rom-materials/world_travel_arrow_frame_bases.macros.inc"
#include "rom-materials/world_travel_arrow_x.macros.inc"
#include "rom-materials/world_travel_arrow_phase_period.macros.inc"
#include "rom-materials/world_parked_vertical_bounds.macros.inc"
#include "rom-materials/world_parked_horizontal_bias.macros.inc"
#include "rom-materials/world_parked_projection_factor.macros.inc"
#include "rom-materials/world_parked_projection_divisor.macros.inc"
#include "rom-materials/world_parked_horizontal_extent.macros.inc"
#include "rom-materials/world_parked_sprite_origin.macros.inc"
#include "rom-materials/world_parked_sprite_y_bias.macros.inc"
#include "rom-materials/world_parked_frame_choices.macros.inc"
#include "rom-materials/world_parked_frame_depth.macros.inc"
#include "rom-materials/world_water_tile_origins.macros.inc"
#include "rom-materials/world_water_scroll_rate.macros.inc"
#include "rom-materials/world_water_palette_cycle.macros.inc"
#include "rom-materials/world_minimap_origin.macros.inc"
#include "rom-materials/world_minimap_marker_origin.macros.inc"
#include "rom-materials/world_minimap_marker_tiles.macros.inc"
#include "rom-materials/world_minimap_palette.macros.inc"
#include "rom-materials/world_cinematic_projection_numerators.macros.inc"
#include "rom-materials/world_cinematic_projection_origin.macros.inc"
#include "rom-materials/world_cinematic_projection_step.macros.inc"
#include "rom-materials/world_onfoot_projection_origin.macros.inc"
#include "rom-materials/world_onfoot_projection_step.macros.inc"
#include "rom-materials/world_onfoot_projection_center.macros.inc"
#include "rom-materials/world_falcon_projection_curve.macros.inc"
#include "rom-materials/world_crash_projection_origin.macros.inc"
#include "rom-materials/world_vehicle_projection_numerator.macros.inc"
#include "rom-materials/world_vehicle_projection_denominator.macros.inc"
#include "rom-materials/world_altitude_projection_rate.macros.inc"
#include "rom-materials/world_panorama_angle_rate.macros.inc"
#include "rom-materials/world_panorama_vertical_origin.macros.inc"
#include "rom-materials/world_chocobo_blend_deadline.macros.inc"
#include "rom-materials/world_projection_first_span.macros.inc"
#include "rom-materials/world_viewport_edges.macros.inc"
#include "rom-materials/world_vehicle_camera_scale.macros.inc"
#include "rom-materials/world_vehicle_ground_origin.macros.inc"
#include "rom-materials/chocobo_riding_origin.macros.inc"
#include "rom-materials/chocobo_dismount_prepare_wait.macros.inc"
#include "rom-materials/chocobo_dismount_prepare_frame.macros.inc"
#include "rom-materials/chocobo_dismount_linear.macros.inc"
#include "rom-materials/chocobo_dismount_origin_x.macros.inc"
#include "rom-materials/chocobo_dismount_cycle_mask.macros.inc"
#include "rom-materials/chocobo_dismount_pose_schedule.macros.inc"
#include "rom-materials/chocobo_dismount_actor_motion.macros.inc"
#include "rom-materials/chocobo_dismount_flip_frames.macros.inc"
#include "rom-materials/world_explosion_circle_centers.macros.inc"
#include "rom-materials/world_explosion_light.macros.inc"
#include "rom-materials/world_scene_vehicle_arithmetic.macros.inc"
#include "rom-materials/world_scene_underwater_arithmetic.macros.inc"
#include "rom-materials/world_scene_chocobo_near_arithmetic.macros.inc"
#include "rom-materials/world_scene_judgment_arithmetic.macros.inc"
#include "rom-materials/world_scene_forest_arithmetic.macros.inc"
#include <algorithm>
#include <cstdlib>

namespace ff6 {
namespace {
// Sprite atlas addresses are ROM-selected. Normalize them through the source
// transfer/tile formats; the native renderer never reads a video-memory bus.
constexpr int airship_tile_origin = (FF6_ROM_VALUE_WORLD_AIRSHIP_TILE_ADDRESS_0 - 0x2000) / 32;
constexpr int minimap_tile_origin = (FF6_ROM_VALUE_WORLD_MINIMAP_TILE_ADDRESS_0 - 0x2000) / 32;
constexpr int misc_tile_origin = (FF6_ROM_VALUE_WORLD_MISC_TILE_ADDRESS_0 - 0x2000) / 32;
constexpr int character_tile_origin = (FF6_ROM_VALUE_WORLD_CHARACTER_TILE_ADDRESS_0 - 0x6000) / 16;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::invalid_argument(message);
}
int signed_byte(unsigned n) {
    return n < 128 ? int(n) : int(n) - 256;
}
unsigned wrapped(int n, unsigned mask) {
    return static_cast<unsigned>(n) & mask;
}
RasterSprite tile_sprite(const Tile& tile, const std::array<Rgb555, 16>& colors, int x, int y,
                         unsigned depth = 3) {
    RasterSprite s;
    s.x = x;
    s.y = y;
    s.width = s.height = 8;
    s.pixels.assign(tile.begin(), tile.end());
    s.colors = colors;
    s.depth = static_cast<std::uint16_t>(depth);
    return s;
}
void draw_vehicle_frame(const WorldAssets& a, const WorldPresentation& presentation,
                        unsigned image, int px, int py, RasterScene& scene, bool grounded = false) {
    const auto* falcon = presentation.falcon ? &*presentation.falcon : nullptr;
    if (!image) return;
    const unsigned at = 216U + read16(a.frames, image * 2);
    const auto count = a.frames.at(at);
    require(at + 1 + count * 4 <= a.frames.size(), "Truncated airship frame");
    for (unsigned i = 0; i < count; ++i) {
        const unsigned p = at + 1 + i * 4, flags = a.frames[p + 3];
        const unsigned tile = a.frames[p + 2] + (flags & 1U) * 256;
        const auto& ship_tiles = presentation.falcon_graphics ? a.falcon_tiles : a.airship_tiles;
        // InitVehicle places the animated world tiles before the hull
        // graphics, and the minimap between hull and miscellaneous
        // images. Falcon's water masks use animated tile 4; they are
        // not hull tiles with a negative offset.
        const auto& pixels = tile < airship_tile_origin ? a.animation.at(tile)
                           : tile < minimap_tile_origin ? ship_tiles.at(tile - airship_tile_origin)
                           : tile < misc_tile_origin ? a.minimap.at(tile - minimap_tile_origin)
                           : a.misc.at(tile - misc_tile_origin);
        // InitWorld (EE/8BF4) copies the hull palette to the grounded
        // ship's slot before the field character takes the first palette.
        // UpdateSpriteAnim_10 also redirects the smoke palette.
        const unsigned palette_id = (flags >> 1) & 7U;
        auto colors = (presentation.smoke || falcon) && palette_id == FF6_ROM_VALUE_WORLD_AUXILIARY_OBJECT_PALETTE_0 ? a.object_colors[FF6_ROM_VALUE_WORLD_SMOKE_SOURCE_PALETTE_0]
                           : (grounded || falcon) && palette_id == FF6_ROM_VALUE_WORLD_AIRSHIP_OVERLAY_PALETTE_0 ? a.object_colors[FF6_ROM_VALUE_WORLD_AIRSHIP_PRIMARY_PALETTE_0]
                           : presentation.falcon_graphics && palette_id == FF6_ROM_VALUE_WORLD_FALCON_PRIMARY_PALETTE_0 ? a.falcon_colors
                           : a.object_colors[palette_id];
        if (presentation.judgment && palette_id == FF6_ROM_VALUE_WORLD_AUXILIARY_OBJECT_PALETTE_0)
            std::copy_n(a.object_colors[FF6_ROM_VALUE_WORLD_JUDGMENT_SOURCE_COLOR_0 / 16].begin() + FF6_ROM_VALUE_WORLD_JUDGMENT_SOURCE_COLOR_0 % 16, FF6_ROM_VALUE_WORLD_JUDGMENT_COPY_COUNT_0, colors.begin() + FF6_ROM_VALUE_WORLD_JUDGMENT_COPY_DESTINATION_0);
        // Priority zero wins its place in the sprite list but loses to
        // opaque terrain. The water masks (EE/6B3F) use this to hide the
        // submerged hull without painting the mask's own palette on top.
        const unsigned depth = (flags & 0x30U) ? 4U : 1U;
        auto piece = tile_sprite(pixels, colors,
            px + signed_byte(a.frames[p]), py + signed_byte(a.frames[p + 1]), depth);
        // DrawWorldSprites (EE/4335) places out-of-range pieces at
        // column zero. Only Classic has that edge. Keep signed positions
        // across the seam when Adaptive reveals the rest of the sprite.
        if ((presentation.judgment || falcon) && scene.width == 256 && scene.height == 224 &&
            (piece.x < 0 || piece.x >= 256))
            piece.x = 0;
        piece.flip_x = (flags & 64U) != 0; piece.flip_y = (flags & 128U) != 0;
        scene.objects->sprites.push_back(std::move(piece));
    }
}
// The four SNES parked-airship frames are separate, increasingly large
// drawings selected at depth 60/120/180. For improved presentation, use the
// largest genuine authored drawing and scale the WHOLE hull about its stable
// ground contact. Never scale the eight-pixel pieces independently (seams).
void draw_smooth_parked_airship(const WorldAssets& a,const WorldPresentation& presentation,
                                 unsigned image,int center,int contact,unsigned depth,RasterScene& scene){
    RasterScene artwork;artwork.objects.emplace();
    draw_vehicle_frame(a,presentation,image,0,0,artwork,true);
    if(artwork.objects->sprites.empty())return;
    int left=999,right=-999,top=999,bottom=-999;
    for(const auto& sprite:artwork.objects->sprites)for(unsigned y=0;y<sprite.height;++y)for(unsigned x=0;x<sprite.width;++x){
        const auto sx=sprite.flip_x?sprite.width-1U-x:x,sy=sprite.flip_y?sprite.height-1U-y:y;
        if(!sprite.pixels[sy*sprite.width+sx])continue;
        left=std::min(left,sprite.x+int(x));right=std::max(right,sprite.x+int(x)+1);
        top=std::min(top,sprite.y+int(y));bottom=std::max(bottom,sprite.y+int(y)+1);
    }
    if(right<=left||bottom<=top)return;
    const unsigned source_w=static_cast<unsigned>(right-left),source_h=static_cast<unsigned>(bottom-top);
    // Flatten only the locally decoded art, respecting first opaque OAM
    // ownership. Zero must remain transparent; black is a real opaque color.
    std::vector<std::optional<Rgb555>> source(std::size_t{source_w}*source_h);
    for(const auto& sprite:artwork.objects->sprites)for(unsigned y=0;y<sprite.height;++y)for(unsigned x=0;x<sprite.width;++x){
        const int ax=sprite.x+int(x)-left,ay=sprite.y+int(y)-top;
        if(ax<0||ay<0||ax>=int(source_w)||ay>=int(source_h))continue;
        const auto sx=sprite.flip_x?sprite.width-1U-x:x,sy=sprite.flip_y?sprite.height-1U-y:y;
        const auto color=sprite.pixels[sy*sprite.width+sx];auto& dest=source[std::size_t(ay)*source_w+static_cast<unsigned>(ax)];
        if(color&&!dest)dest=sprite.colors[color];
    }
    // The ground's reciprocal depth ramp is linear in screen space. Anchor
    // the largest native frame at the midpoint of its original depth band,
    // then use that same perspective slope at every other subrange. Uniform
    // scaling keeps the source aspect ratio; one-pixel steps replace the
    // five/eight-pixel width discontinuities of the original four drawings.
    constexpr unsigned reference=FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_ORIGIN_0+210U*FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_STEP_0;
    const unsigned denominator=FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_ORIGIN_0+depth*FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_STEP_0;
    const unsigned width=std::clamp((source_w*denominator+reference/2U)/reference,1U,64U);
    const unsigned height=std::clamp((source_h*denominator+reference/2U)/reference,1U,64U);
    const int x0=center-int(width/2U),y0=contact-int(height);
    const int margin=(int(scene.width)-256)/2;
    if(x0+int(width)+margin<=0||x0+margin>=scene.width||y0+int(height)<=0||y0>=scene.height)return;
    // Coverage-aware minification of the complete hull. Integrate the exact
    // area of each source texel under a destination pixel, not the nearest
    // sample at its center: small masts and borders would otherwise flicker
    // in and out as the scale changes. Keep black opaque and do not average
    // transparent texels into the color. Half-covered edge pixels use the
    // existing terrain operand, rather than a black matte.
    std::vector<RasterSprite> surfaces;
    std::vector<unsigned> used;
    for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
        std::optional<Rgb555> color;
        ColorBlend blend=ColorBlend::none;
        if(width>=source_w&&height>=source_h){
            color=source[(std::size_t{2U*y+1U}*source_h/(2U*height))*source_w+
                         (std::size_t{2U*x+1U}*source_w/(2U*width))];
        }else{
            const unsigned left_sample=x*source_w,right_sample=(x+1U)*source_w;
            const unsigned top_sample=y*source_h,bottom_sample=(y+1U)*source_h;
            std::array<unsigned,3> sum{};unsigned covered=0;
            for(unsigned sy=top_sample/height;sy<(bottom_sample+height-1U)/height;++sy)
                for(unsigned sx=left_sample/width;sx<(right_sample+width-1U)/width;++sx){
                    const auto& sample=source[std::size_t{sy}*source_w+sx];
                    if(!sample)continue;
                    const unsigned area=(std::min(right_sample,(sx+1U)*width)-std::max(left_sample,sx*width))*
                                        (std::min(bottom_sample,(sy+1U)*height)-std::max(top_sample,sy*height));
                    covered+=area;
                    for(unsigned c=0;c<3;++c)sum[c]+=area*((*sample>>(c*5U))&31U);
                }
            const unsigned area=source_w*source_h;
            if(covered*4U>=area){
                unsigned rgb=0;
                for(unsigned c=0;c<3;++c)rgb|=((sum[c]+covered/2U)/covered)<<(c*5U);
                color=static_cast<Rgb555>(rgb);
                if(covered*4U<area*3U)blend=ColorBlend::average;
            }
        }
        if(!color)continue;
        std::size_t page=0;unsigned slot=0;
        for(;page<surfaces.size();++page){
            if(surfaces[page].mix.covered!=blend)continue;
            for(unsigned c=1;c<=used[page];++c)if(surfaces[page].colors[c]==*color){slot=c;break;}
            if(slot)break;
        }
        if(!slot){
            page=0;while(page<surfaces.size()&&(used[page]==15U||surfaces[page].mix.covered!=blend))++page;
            if(page==surfaces.size()){
                RasterSprite sprite;sprite.x=x0;sprite.y=y0;sprite.width=static_cast<std::uint16_t>(width);sprite.height=static_cast<std::uint16_t>(height);
                sprite.depth=4;sprite.mix={blend,ColorBlend::none};sprite.pixels.resize(std::size_t{width}*height);surfaces.push_back(std::move(sprite));used.push_back(0);
            }
            slot=++used[page];surfaces[page].colors[slot]=*color;
        }
        surfaces[page].pixels[std::size_t{y}*width+x]=static_cast<std::uint8_t>(slot);
    }
    scene.objects->sprites.insert(scene.objects->sprites.end(),std::make_move_iterator(surfaces.begin()),std::make_move_iterator(surfaces.end()));
}
// Populate only the rectangle touched by the ordinary affine row rays. The
// world is a torus, so each stored cell is sampled modulo the full map, not
// modulo the visible rectangle. Unwrapped ray coordinates retain continuity.
void fill_world_plane(const WorldAssets& a, AffineLayer& layer, int x0, int y0,
                      unsigned across, unsigned down, unsigned map_side) {
    layer.columns=static_cast<std::uint16_t>(across*2);
    layer.rows=static_cast<std::uint16_t>(down*2);
    layer.cells.resize(std::size_t{across}*down*4);
    for(unsigned y=0;y<down;++y)for(unsigned x=0;x<across;++x){
        const auto id=a.terrain[wrapped(y0+int(y),map_side-1)*map_side+wrapped(x0+int(x),map_side-1)];
        const auto& c=a.cells[id];const auto at=std::size_t{y}*across*4+x*2;
        layer.cells[at]=c[0];layer.cells[at+1]=c[1];
        layer.cells[at+across*2]=c[2];layer.cells[at+across*2+1]=c[3];
    }
}
int floor_div(std::int64_t n, int d) {return static_cast<int>(n/d-(n%d<0?1:0));}
// All rotating vehicle cameras use the same quarter-texel anchors. Round
// each signed product before combining it, then extend the ray for Adaptive.
std::array<int,4> vehicle_ray(int x, int y, int cx, int cy, int row, int scale, int cosine, int sine) {
    const int ax = scale * cosine / 256, ay = scale * sine / 256;
    const auto anchor = [](int v) { return v - int(wrapped(v, 63)); };
    return {x * 256 + anchor(-cx * ax) + anchor(-cy * ay) + anchor((row + 1) * ay),
            y * 256 + anchor(cx * ay) + anchor(-cy * ax) + anchor((row + 1) * ax), ax, -ay};
}
void prepare_adaptive_terrain(const WorldAssets& a, AffineLayer& layer,
                              int margin, unsigned map_side) {
    int x0=0,x1=0,y0=0,y1=0;bool first=true;
    for(auto& line:layer.lines){
        line.source_x-=margin*line.step_x;line.source_y-=margin*line.step_y;
        line.sample_origin_x=margin;
        if(!line.enabled)continue;
        for(int edge:{int(line.left),int(line.right)-1}){
            const int sample=margin+floor_div(edge-margin,line.sample_width)*line.sample_width;
            const int x=floor_div(std::int64_t{line.source_x}+std::int64_t{sample}*line.step_x,4096);
            const int y=floor_div(std::int64_t{line.source_y}+std::int64_t{sample}*line.step_y,4096);
            if(first){x0=x1=x;y0=y1=y;first=false;}
            else{x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);}
        }
    }
    // One metatile of padding guards the boundary for future changes to clip
    // coverage. If a ray sees an entire world axis, use that complete axis.
    --x0;--y0;++x1;++y1;
    const auto across=std::min(map_side,static_cast<unsigned>(x1-x0+1));
    const auto down=std::min(map_side,static_cast<unsigned>(y1-y0+1));
    if(across==map_side)x0=0;
    if(down==map_side)y0=0;
    fill_world_plane(a,layer,x0,y0,across,down,map_side);
    layer.wrap_x=across==map_side;layer.wrap_y=down==map_side;
    for(auto& line:layer.lines){line.source_x-=x0*4096;line.source_y-=y0*4096;}
}
void animate_world_water(const WorldAssets& a, AffineLayer& layer, std::uint8_t map,
                         unsigned picture_clock, bool smooth) {
    if (map == 2 || layer.tiles.size() < 86) return;
    // Each water row advances on its own fractional phase through a 16-pixel ring.
    constexpr std::array<unsigned, 16> phases{
#include "rom-materials/world_water_phases.inc"
    };
    if (smooth) layer.presentation_water_phase.emplace();
    for (unsigned row = 0; row < 16; ++row) {
        const unsigned first = row < 8 ? FF6_ROM_VALUE_WORLD_WATER_TILE_ORIGINS_0 : FF6_ROM_VALUE_WORLD_WATER_TILE_ORIGINS_1, py = row % 8;
        const unsigned advance = picture_clock * FF6_ROM_VALUE_WORLD_WATER_SCROLL_RATE_0 + phases[row];
        const unsigned shift = (advance / 256) % 16;
        if (layer.presentation_water_phase)
            (*layer.presentation_water_phase)[row] = static_cast<std::uint8_t>(advance % 256U);
        for (unsigned x = 0; x < 16; ++x) {
            const auto src = (x + shift) % 16;
            layer.tiles[first + x / 8][py * 8 + x % 8] = a.tiles[first + src / 8][py * 8 + src % 8];
        }
    }
    if (!map) {
        const unsigned phase = (picture_clock / FF6_ROM_VALUE_WORLD_WATER_PALETTE_CYCLE_2) % FF6_ROM_VALUE_WORLD_WATER_PALETTE_CYCLE_1;
        for (unsigned i = 0; i < FF6_ROM_VALUE_WORLD_WATER_PALETTE_CYCLE_1; ++i)
            layer.colors[FF6_ROM_VALUE_WORLD_WATER_PALETTE_CYCLE_0 + i] = a.colors[FF6_ROM_VALUE_WORLD_WATER_PALETTE_CYCLE_0 + (i + phase) % FF6_ROM_VALUE_WORLD_WATER_PALETTE_CYCLE_1];
    }
}
} // namespace
RasterScene compose_world_scene(const WorldAssets& a, const WorldState& w, std::uint8_t graphics,
                                std::uint8_t palette, std::uint8_t brightness,
                                std::uint16_t camera_scale, const WorldPresentation& presentation,
                                std::uint16_t view_width,bool smooth,bool free_motion,std::uint16_t view_height) {
    require(w.x < 4096 && w.y < 4096 && w.facing < 4 && w.walk_phase < 4 && palette < 8,
            "Invalid world presentation state");
    RasterScene scene;
    scene.intensity.assign(view_height, brightness);
    scene.backdrop = a.colors[0];
    AffineLayer layer;
    const auto* transition = w.airship_transition ? &*w.airship_transition : nullptr;
    const auto* crash = presentation.crash ? &*presentation.crash : nullptr;
    const auto* falcon = presentation.falcon ? &*presentation.falcon : nullptr;
    using AirshipPhase = WorldAirshipTransition::Phase;
    const bool transition_camera = transition && (transition->phase == AirshipPhase::lift_camera ||
                                                   transition->phase == AirshipPhase::land_camera);
    const bool transition_ground = transition && (transition->phase == AirshipPhase::lift_ground ||
                                                   transition->phase == AirshipPhase::land_ground);
    const bool vehicle_view = w.chocobo.has_value() || w.vehicle.has_value();
    require(view_width >= 256 && view_width <= 512 && view_width % 2 == 0, "Invalid adaptive world width");
    require(view_height>=224&&view_height<=262&&view_height%2==0&&
        (view_width==256||view_height==224),"Invalid adaptive world height");
    const int margin = (int(view_width)-256)/2;
    const int vmargin=(int(view_height)-224)/2;
    // Keep all camera and mask math in the authored picture. Translate the
    // output rows only, including for scripted cameras and vehicle handoffs.
    const bool expanded=margin||vmargin;
    scene.width = view_width;scene.height=view_height;
    const unsigned map_side = w.map == 2 ? 128 : 256;
    const unsigned span = vehicle_view ? 64U : 32U;
    require(a.terrain.size() == map_side * map_side, "Invalid terrain extent");
    layer.tiles = a.tiles;
    layer.colors = a.colors;
    // UpdateTilemap256 (EE/3363) publishes the terrain window with the
    // camera. When crossing both tile edges together, the new row takes
    // priority over the new column. Adaptive samples the whole map directly.
    int tile_x = w.x / 16, tile_y = w.y / 16;
    const auto vehicle_picture = w.vehicle ? w.vehicle->picture
                               : w.chocobo ? w.chocobo->picture : std::nullopt;
    if (!expanded && w.map != 2 && vehicle_picture) {
        const auto& picture = *vehicle_picture;
        tile_y = picture.y / 16;
        tile_x = tile_y != picture.previous_tile.y ? picture.previous_tile.x : picture.x / 16;
    }
    const int origin_x = expanded ? 0 : tile_x - int(span / 2),
              origin_y = expanded ? 0 : tile_y - int(span / 2);
    if (!expanded) fill_world_plane(a,layer,origin_x,origin_y,span,span,map_side);
    // UpdateWaterAnim runs for Judgment and the Falcon, while the Vector
    // skyline and the destruction flashes retain their loaded water tiles.
    if (!presentation.ruin && !presentation.approach) {
        const auto clock = vehicle_picture ? vehicle_picture->clock : w.clock;
        const auto phase = (std::uint64_t{clock} + presentation.water_phase_offset) % 768U;
        animate_world_water(a, layer, w.map, static_cast<unsigned>(phase), smooth);
    }
    if (presentation.ruin || presentation.judgment) {
        layer.lines.resize(view_height);
        const unsigned angle = presentation.judgment ? presentation.judgment->camera_angle
                              : w.vehicle ? w.vehicle->heading / 256U : 0;
        const int camera_x = presentation.judgment && vehicle_picture ? vehicle_picture->x : w.x;
        const int camera_y = presentation.judgment && vehicle_picture ? vehicle_picture->y : w.y;
        const int sine = int(a.sine.at(angle % 180)) * (angle >= 180 ? -1 : 1);
        const int cosine = int(a.sine.at(angle % 180 + 90)) * (angle >= 90 && angle < 270 ? -1 : 1);
        const int cx = w.vehicle ? w.vehicle->center_x : FF6_ROM_VALUE_WORLD_PROJECTION_CENTER_0;
        const int cy = w.vehicle ? w.vehicle->center_y : FF6_ROM_VALUE_WORLD_PROJECTION_CENTER_1;
        for (unsigned y = 0; y < view_height; ++y) {
            const int row = int(y)-vmargin;
            const int scale = (presentation.judgment ? FF6_ROM_VALUE_WORLD_CINEMATIC_PROJECTION_NUMERATORS_1 : FF6_ROM_VALUE_WORLD_CINEMATIC_PROJECTION_NUMERATORS_0) / ((FF6_ROM_VALUE_WORLD_CINEMATIC_PROJECTION_ORIGIN_0 + row * FF6_ROM_VALUE_WORLD_CINEMATIC_PROJECTION_STEP_0) >> 8);
            const auto ray = vehicle_ray(camera_x - origin_x * 16, camera_y - origin_y * 16,
                                         cx, cy, row, scale, cosine, sine);
            auto& line = layer.lines[y];
            line.right = view_width;
            line.source_x = ray[0]; line.source_y = ray[1];
            line.step_x = ray[2]; line.step_y = ray[3];
        }
        if(expanded)prepare_adaptive_terrain(a,layer,margin,map_side);
        // The cinematic owns the full opaque world plane, with no vehicle,
        // sky, minimap or fog. Its circular flash adds a fixed light color.
        for (auto& tile : layer.tiles)
            for (auto& pixel : tile) if (!pixel) pixel = 255;
        layer.colors[255] = layer.colors[0];
        if (presentation.ruin && presentation.ruin->palette_scale != 255)
            for (auto& color : layer.colors) {
                unsigned result = 0;
                for (unsigned shift : {0U, 5U, 10U})
                    result |= (((color >> shift) & 31U) * presentation.ruin->palette_scale / 256) << shift;
                color = static_cast<Rgb555>(result);
            }
        if (presentation.judgment) {
            const auto& shot = *presentation.judgment;
            scene.operand_fallback = shot.light;
            auto beam = layer;
            beam.mix = {static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_JUDGMENT_ARITHMETIC_0), static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_JUDGMENT_ARITHMETIC_0)};
            for (unsigned row = 0; row < view_height; ++row) {
                auto& line = beam.lines[row];
                const int y = int(row)-vmargin;
                if(y<0){line.enabled=false;continue;}
                const auto& edge=shot.edges[static_cast<unsigned>(y)];
                const int left=std::max(0,edge[0]+margin);
                const int right=std::min(int(view_width),edge[1]+1+margin);
                line.enabled=left<right;
                line.left=line.enabled?static_cast<std::uint16_t>(left):0;
                line.right=line.enabled?static_cast<std::uint16_t>(right):0;
            }
            scene.affine_layers.push_back(std::move(beam));
            scene.affine_layers.push_back(std::move(layer));
            scene.objects.emplace(); scene.objects->lines.resize(view_height);
            for(auto& line:scene.objects->lines)line.right=view_width;
            for (const auto& p : shot.picture)
                draw_vehicle_frame(a, presentation, p.frame,
                    (p.x < 0x8000 ? int(p.x) : int(p.x) - 65536)+margin, p.y, scene);
            for(auto& sprite:scene.objects->sprites)sprite.y+=vmargin;
            return scene;
        }
        const auto& ruin = *presentation.ruin;
        scene.operand_fallback = FF6_ROM_VALUE_WORLD_EXPLOSION_LIGHT_0;
        const auto widths = world_explosion_widths(ruin.radius);
        for (const auto [x, y] : {
                 std::pair{FF6_ROM_VALUE_WORLD_EXPLOSION_CIRCLE_CENTERS_0,
                           FF6_ROM_VALUE_WORLD_EXPLOSION_CIRCLE_CENTERS_1},
                 std::pair{FF6_ROM_VALUE_WORLD_EXPLOSION_CIRCLE_CENTERS_2,
                           FF6_ROM_VALUE_WORLD_EXPLOSION_CIRCLE_CENTERS_3}}) {
            auto flash = layer;
            flash.mix = {static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_VEHICLE_ARITHMETIC_0), static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_VEHICLE_ARITHMETIC_0)};
            for (unsigned row = 0; row < view_height; ++row) {
                // EE/ACA1 samples every width above the center, then every
                // second width below it. Keep the two lobes in picture space.
                const int dy = int(row) - vmargin - y;
                const unsigned distance = static_cast<unsigned>(dy < 0 ? -dy : 2 * dy);
                auto& line = flash.lines[row];
                // The original upward run stops at row one. Continue
                // through that edge when opening the Adaptive aperture.
                if (distance >= ruin.radius || (!expanded && !row)) { line.enabled = false; continue; }
                const int half = widths[distance];
                line.left = static_cast<std::uint16_t>(std::max(0, x + margin - half));
                line.right = static_cast<std::uint16_t>(std::min(int(view_width), x + margin + half + 1));
            }
            scene.affine_layers.push_back(std::move(flash));
        }
        scene.affine_layers.push_back(std::move(layer));
        return scene;
    }
    // The world simulation rounds each axis to a whole pixel. Recover the
    // signed remainder from the accepted leg, never by differencing wrapped
    // map coordinates. A late second direction shortens only the first axis.
    // Both the native sampler and the HD rays consume this same translation.
    const bool smooth_walk = smooth && free_motion && a.diagonal && w.map < 2 &&
                             !vehicle_view && !transition && w.remaining && w.dx && w.dy;
    const auto fraction = [&](unsigned span, int direction) {
        if (!smooth_walk) return 0;
        const auto& stride = w.walk_stride;
        return direction * (int(stride.distance(span * 256U)) - int(stride.distance(span)) * 256);
    };
    const int walk_x = fraction(w.walk_span[0], w.dx);
    const int walk_y = fraction(w.walk_span[1], w.dy);
    layer.presentation_x = static_cast<std::uint8_t>(std::abs(walk_x));
    layer.presentation_y = static_cast<std::uint8_t>(std::abs(walk_y));
    layer.presentation_dx = walk_x < 0 ? -1 : 1;
    layer.presentation_dy = walk_y < 0 ? -1 : 1;
    // Native perspective rows recovered from WorldMain/UpdateMode7Vars.
    // The camera center follows the world pixel with ROM-selected axis offsets.
    // Both on-foot WorldNMI paths select these same operands.
    layer.lines.resize(view_height);
    const unsigned block = w.poison_flash / 16U + 1U;
    for (unsigned y = 0; y < view_height; ++y) {
        const int logical_y=int(y)-vmargin;
        const int row = floor_div(logical_y,static_cast<int>(block))*static_cast<int>(block);
        const int scale = camera_scale / ((int(FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_ORIGIN_0) + row * int(FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_STEP_0)) >> 8);
        auto& line = layer.lines[y];
        line.left = expanded || presentation.approach ? 0 : FF6_ROM_VALUE_WORLD_VIEWPORT_EDGES_0;
        line.right = expanded || presentation.approach ? view_width : FF6_ROM_VALUE_WORLD_VIEWPORT_EDGES_1 + 1;
        line.step_x = scale;
        line.step_y = 0;
        line.sample_width = static_cast<std::uint8_t>(block);
        line.source_x = (int(w.x) - origin_x * 16 + FF6_ROM_VALUE_WORLD_ONFOOT_CAMERA_X_BIAS_0) * 256 - FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_CENTER_0 * scale;
        // The authored camera anchor is quantized to quarter-texel precision
        // before the row advance. Combining both products first visibly shifts
        // a handful of terrain rows by one source pixel.
        line.source_y = (int(w.y) - origin_y * 16 - FF6_ROM_VALUE_WORLD_ONFOOT_CAMERA_Y_BIAS_0) * 256 - ((FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_CENTER_1 * scale + 63) / 64) * 64 +
                        (row + 1) * scale;
    }
    if (vehicle_view) {
        const auto& picture = vehicle_picture;
        const bool held_projection = presentation.hold_vehicle_projection && picture;
        const unsigned heading = held_projection ? picture->sky_heading
                               : w.vehicle ? w.vehicle->heading : w.chocobo->heading;
        const unsigned angle=heading/256U;
        const int lean = w.vehicle ? world_vehicle_camera_lean(*w.vehicle)
                                   : world_vehicle_lean(w.chocobo->turn, w.chocobo->speed);
        const unsigned rows = (crash || falcon) ? 224
                            : transition_camera ? std::min<unsigned>(224, transition->ground_rows)
                            : held_projection ? picture->ground_rows
                            : w.vehicle ? static_cast<unsigned>(world_vehicle_ground_rows(*w.vehicle))
                                        : static_cast<unsigned>(banked_ground_rows(lean));
        require(rows > 0 && rows <= 224, "Unsupported vehicle camera extent");
        const bool fine_turn=smooth&&free_motion&&!transition&&!crash&&!falcon&&!presentation.approach&&
            (picture||w.chocobo);
        const unsigned ground_fraction=fine_turn?heading%256U:0U;
        // Interpolate finished native projection coefficients, not raw sine
        // values before the original integer divisions/quarter-pixel anchors.
        const auto lerp=[](int from,int to,unsigned fraction){
            return from+floor_div((to-from)*static_cast<int>(fraction)+128,256);
        };
        const unsigned horizon = 224 - (picture ? picture->ground_rows : rows);
        const auto slope = [](unsigned size, unsigned column) {
            return size ? ((column + 1) * (size + 1)) / 32 : 0U;
        };
        // Resolve the authored panorama's tile-column offsets into ordinary
        // indexed pixels. This is a scene transform, not an offset-register bus.
        if (w.map != 2 && !presentation.approach && !crash && !falcon) {
            // The panorama and its tilt use the preceding prepared picture,
            // while the ground transform follows the current vehicle movement.
            const auto& held = presentation.held_sky;
            const int sky_lean = held ? held->lean : picture ? picture->lean : lean;
            const unsigned sky_rows = held ? held->ground_rows : picture ? picture->ground_rows : rows;
            const unsigned sky_heading = held ? held->heading : picture ? picture->sky_heading : heading;
            const unsigned sky_angle=sky_heading/256U;
            const unsigned sky_tilt = static_cast<unsigned>(sky_lean < 0 ? -sky_lean : sky_lean);
            AffineLayer sky;
            sky.columns = static_cast<std::uint16_t>((view_width + 7U)/8U);
            sky.rows = static_cast<std::uint16_t>((view_height+7U)/8U);
            sky.tiles.resize(std::size_t{sky.columns} * sky.rows);
            sky.cells.resize(std::size_t{sky.columns} * sky.rows);
            sky.colors = a.colors;
            sky.lines.resize(view_height);
            sky.depth = 2;
            sky.mix = {static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_VEHICLE_ARITHMETIC_0), ColorBlend::none};
            // The rise transfers the initial panorama. MoveVehicle only sets
            // its heading-derived origin once flight begins (EE/1A93, 95A3).
            const bool rising = transition ? transition->phase == AirshipPhase::lift_camera
                                           : w.vehicle && !picture && w.vehicle->lift_offset;
            const auto panorama_x=[](unsigned degree){return 511-int(((degree+degree*FF6_ROM_VALUE_WORLD_PANORAMA_ANGLE_RATE_0/256U)*2U)&511U);};
            int sky_x=rising?0:panorama_x(sky_angle);
            if(fine_turn&&!rising){
                // The sky owns the PREPARED angle, not the live terrain angle.
                // At north, choose the short modular path through the 512-dot
                // panorama rather than panning almost the entire texture.
                const int next=panorama_x((sky_angle+1U)%360U);
                const int delta=int(wrapped(next-sky_x+256,511))-256;
                sky_x=lerp(sky_x,sky_x+delta,sky_heading%256U);
            }
            for (unsigned y = 0; y < view_height; ++y) {
                const int logical_y=int(y)-vmargin;
                sky.lines[y].enabled = logical_y < static_cast<int>(horizon);
                sky.lines[y].left = expanded ? 0 : FF6_ROM_VALUE_WORLD_VIEWPORT_EDGES_0;
                sky.lines[y].right = expanded ? view_width : FF6_ROM_VALUE_WORLD_VIEWPORT_EDGES_1+1;
                sky.lines[y].source_y = int(y) * 256;
                const int skew = logical_y>=0?int(slope(sky_tilt, static_cast<unsigned>(logical_y)/8)):
                    (sky_tilt?floor_div((floor_div(logical_y,8)+1)*int(sky_tilt+1U),32):0);
                for (unsigned x = sky.lines[y].left; x < sky.lines[y].right; ++x) {
                    const int logical_x = int(x) - margin;
                    const int row_scroll = sky_x + (sky_lean < 0 ? skew : -skew);
                    // The slope strips travel with the panorama's fine scroll;
                    // fixing their boundaries to screen x creates false seams.
                    const int shifted = logical_x + int(wrapped(row_scroll, 7));
                    const int column = (shifted - int(wrapped(shifted,7))) / 8;
                    const int column_shift = sky_tilt ? floor_div(column * int(sky_tilt+1U),32) : 0;
                    const unsigned sx = wrapped(logical_x + row_scroll, 511);
                    const int sky_y = logical_y + 1 + int(sky_rows) - FF6_ROM_VALUE_WORLD_PANORAMA_VERTICAL_ORIGIN_0 +
                        (sky_lean < 0 ? -column_shift : sky_lean > 0 ? column_shift - sky_lean : 0);
                    // Banking while changing altitude can expose sky above row zero
                    // in the extra view. Continue the sky's top edge there. The
                    // bottom of the map is empty padding, not a vertical repeat.
                    const bool outside = logical_x < 8 || logical_x >= 248 || logical_y < 0;
                    const unsigned sy = wrapped(outside ? std::max(0, sky_y) : sky_y, 255);
                    const auto cell =
                        read16(a.sky_cells, ((sx / 256) * 1024 + (sy / 8) * 32 + (sx / 8) % 32) * 2);
                    const auto px = (cell & 16384U) ? 7 - sx % 8 : sx % 8;
                    const auto py = (cell & 32768U) ? 7 - sy % 8 : sy % 8;
                    const auto color = a.sky_tiles.at(cell & 1023U)[py * 8 + px];
                    const unsigned tile = (y / 8) * sky.columns + x / 8;
                    sky.cells[tile] = tile;
                    sky.tiles[tile][(y % 8) * 8 + x % 8] =
                        color ? static_cast<std::uint8_t>(((cell >> 10U) & 7U) * 16 + color) : 0;
                }
            }
            scene.affine_layers.push_back(std::move(sky));
        }
        const auto sine_at=[&](unsigned degree){return int(a.sine.at(degree%180U))*(degree>=180U?-1:1);};
        const auto cosine_at=[&](unsigned degree){return int(a.sine.at(degree%180U+90U))*(degree>=90U&&degree<270U?-1:1);};
        const int sine=sine_at(angle),cosine=cosine_at(angle);
        const unsigned following=(angle+1U)%360U;
        const int next_sine=sine_at(following),next_cosine=cosine_at(following);
        const unsigned altitude = held_projection ? picture->altitude : w.vehicle ? w.vehicle->altitude : 0;
        const unsigned denominator = falcon ? (FF6_ROM_VALUE_WORLD_FALCON_PROJECTION_CURVE_1 + 0U) : crash ? (FF6_ROM_VALUE_WORLD_CRASH_PROJECTION_ORIGIN_0 + 0U) : transition_camera ? transition->denominator : presentation.approach ? (FF6_ROM_VALUE_WORLD_VEHICLE_PROJECTION_DENOMINATOR_0 + 0U) : (FF6_ROM_VALUE_WORLD_VEHICLE_PROJECTION_DENOMINATOR_0 + 0U) + (altitude / 256) * FF6_ROM_VALUE_WORLD_ALTITUDE_PROJECTION_RATE_0;
        const unsigned end_scale = crash || falcon ? (FF6_ROM_VALUE_WORLD_PROJECTION_ENDS_0 + 0U) : transition_camera ? transition->end_scale
                                 : presentation.approach ? (FF6_ROM_VALUE_WORLD_PROJECTION_ENDS_0 + 0U) : w.vehicle ? w.vehicle->camera_end_scale : (FF6_ROM_VALUE_WORLD_PROJECTION_ENDS_1 + 0U);
        const unsigned denominator_step = (end_scale - denominator) / rows;
        const int center_x = w.vehicle ? w.vehicle->center_x : FF6_ROM_VALUE_WORLD_PROJECTION_CENTER_0;
        const int center_y = crash ? 256 : transition_camera ? transition->center_y : w.vehicle ? w.vehicle->center_y : FF6_ROM_VALUE_WORLD_PROJECTION_CENTER_1;
        const int camera_x = picture ? picture->x : w.x;
        const int camera_y = picture ? picture->y : w.y;
        if(fine_turn){
            // XY belongs to the prepared snapshot, whereas heading is sampled
            // at its original current/sky ages. Never mix live fractional bytes
            // with earlier integer coordinates; a carry would create a twitch.
            if(picture){layer.presentation_x=picture->fraction_x;layer.presentation_y=picture->fraction_y;}
            else if(w.chocobo){layer.presentation_x=w.chocobo->fraction_x;layer.presentation_y=w.chocobo->fraction_y;}
        }
        int previous_origin = 0;
        for (unsigned y = 0; y < view_height; ++y) {
            const int logical_y=int(y)-vmargin;
            auto& line = layer.lines[y];
            // Full-plane shots have no sky to fill the extra rows above
            // the original picture. Continue their perspective past row zero.
            const bool full_plane=(crash||falcon)&&horizon==0;
            line.enabled = full_plane || logical_y >= static_cast<int>(horizon);
            // Free flight retains the prepared origin in its upper span
            // (EE/0569, EE/3A80). Both spans of a camera move use the new
            // scale origin while the horizon still follows the published height.
            const int curve_start = static_cast<int>(transition_camera || logical_y >= int(FF6_ROM_VALUE_WORLD_PROJECTION_FIRST_SPAN_0) ? 224 - rows : horizon);
            line.projection_break_before = y != 0 && curve_start != previous_origin;
            previous_origin = curve_start;
            const int row = full_plane ? logical_y : std::max(0,logical_y-curve_start);
            const auto divisor=static_cast<unsigned>(int(denominator)+row*int(denominator_step))>>8U;
            int scale = int((falcon ? (FF6_ROM_VALUE_WORLD_FALCON_PROJECTION_CURVE_0+0U) : crash ? crash->scale : transition_camera ? transition->numerator : (FF6_ROM_VALUE_WORLD_VEHICLE_PROJECTION_NUMERATOR_0+0U) + (presentation.approach ? 0U : altitude)) / divisor);
            // Only a bank outside the original view can expose these rays.
            // Continue the slope at the horizon. A constant scale stretches
            // the coast vertically, and reversing the perspective divisor
            // indefinitely can cross zero at low altitude.
            if (margin && !line.enabled && !transition_camera && !presentation.approach &&
                !crash && !falcon && w.map != 2) {
                const int above = int(horizon) - logical_y;
                scale += int(std::int64_t{scale} * above * denominator_step / denominator);
            }
            const auto project=[&](int c,int s){
                return vehicle_ray(camera_x - origin_x * 16, camera_y - origin_y * 16,
                                   center_x, center_y, logical_y, scale, c, s);
            };
            auto coeff=project(cosine,sine);
            if (fine_turn) {
                // Rounding a step here moves the far end of a wide row by
                // almost a texel. Keep the discarded fraction for HD, even
                // across north. Native rendering still uses the rounded ray.
                AffineRemainder remainder;
                if (ground_fraction) {
                    const auto next = project(next_cosine, next_sine);
                    const auto turn = [&](unsigned i) {
                        const int start = coeff[i];
                        coeff[i] = lerp(start, next[i], ground_fraction);
                        const int delta = (next[i] - start) * int(ground_fraction);
                        return static_cast<std::int8_t>(delta - (coeff[i] - start) * 256);
                    };
                    remainder = {turn(0), turn(1), turn(2), turn(3)};
                }
                line.presentation_turn = remainder;
            }
            line.source_x=coeff[0];line.source_y=coeff[1];line.step_x=coeff[2];line.step_y=coeff[3];
        }
    }
    // Fix the authored liftoff's extra haze rays before deriving the footprint.
    if(transition && transition->phase==AirshipPhase::lift_camera)
        apply_lift_haze(a,w,layer,expanded);
    scene.objects.emplace();
    scene.objects->lines.resize(view_height);
    for (auto& line : scene.objects->lines) {
        line.left = expanded ? 0 : FF6_ROM_VALUE_WORLD_VIEWPORT_EDGES_0;
        line.right = expanded ? view_width : FF6_ROM_VALUE_WORLD_VIEWPORT_EDGES_1+1;
    }
    if (presentation.actor_visible && !presentation.castle && !vehicle_view && !presentation.ship && !transition_ground) {
        const auto pose = presentation.pose.value_or(a.walk_frames[w.facing * 4 + w.walk_phase]);
        const auto tiles = a.characters.pose(graphics, pose);
        const unsigned frame = FF6_ROM_VALUE_WORLD_CHARACTER_FRAME_BASE_0 + (a.characters.upper_flip[pose] ? 2 : 0) +
                               (a.characters.lower_flip[pose] ? 1 : 0) + (w.forest ? FF6_ROM_VALUE_WORLD_CHARACTER_FOREST_FRAME_SHIFT_0 : 0);
        const unsigned at = 0xd8 + read16(a.frames, frame * 2), count = a.frames.at(at);
        require(at + 1 + count * 4 <= a.frames.size(), "Invalid world sprite frame");
        for (unsigned i = 0; i < count; ++i) {
            const auto p = at + 1 + i * 4;
            const auto tile = a.frames[p + 2], flags = a.frames[p + 3];
            require(tile >= character_tile_origin && tile < character_tile_origin + 6, "Invalid character piece");
            auto sprite =
                tile_sprite(tiles[tile - character_tile_origin], a.characters.palettes[palette],
                            FF6_ROM_VALUE_WORLD_CHARACTER_SCREEN_ORIGIN_0 + signed_byte(a.frames[p]), FF6_ROM_VALUE_WORLD_CHARACTER_SCREEN_ORIGIN_0 + signed_byte(a.frames[p + 1]));
            sprite.flip_x = (flags & 64U) != 0;
            sprite.flip_y = (flags & 128U) != 0;
            if (w.forest && i >= 4)
                sprite.mix = {static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_FOREST_ARITHMETIC_0), ColorBlend::none};
            scene.objects->sprites.push_back(std::move(sprite));
        }
    }
    if (w.chocobo) {
        const auto& c = *w.chocobo;
        auto tiles = a.chocobo_tiles;
        const auto base = a.characters.graphics.at(graphics);
        // InitChoco selects two equal, tile-aligned rider transfers. Their
        // full intervals and addresses come from the ROM, including the copy
        // count; byte and word addresses normalize to decoded 4bpp tiles.
        const unsigned rider_source = FF6_ROM_VALUE_WORLD_RIDER_COPY_LAYOUT_1 / 32;
        const unsigned rider_second_source = (FF6_ROM_VALUE_WORLD_RIDER_COPY_LAYOUT_1 +
                                              FF6_ROM_VALUE_WORLD_RIDER_COPY_LAYOUT_2) / 32;
        for (unsigned i = 0; i < FF6_ROM_VALUE_WORLD_RIDER_COPY_LAYOUT_0; ++i) {
            tiles[FF6_ROM_VALUE_WORLD_RIDER_COPY_LAYOUT_3 + i] =
                a.characters.tiles.at(base + rider_source + i);
            tiles[FF6_ROM_VALUE_WORLD_RIDER_COPY_LAYOUT_4 + i] =
                a.characters.tiles.at(base + rider_second_source + i);
        }
        auto colors = a.object_colors;
        colors[FF6_ROM_VALUE_WORLD_AUXILIARY_OBJECT_PALETTE_0] = a.characters.palettes.at(palette);
        const auto draw = [&](unsigned frame, int x, int y) {
            const unsigned at = 216U + read16(a.frames, frame * 2);
            const unsigned count = a.frames.at(at);
            require(at + 1 + count * 4 <= a.frames.size(), "Truncated chocobo frame");
            for (unsigned i = 0; i < count; ++i) {
                const auto p = at + 1 + i * 4;
                const auto flags = a.frames[p + 3];
                const unsigned tile = a.frames[p + 2] + (flags & 1U) * 256;
                auto piece =
                    tile_sprite(tiles.at(tile), colors[(flags >> 1U) & 7U],
                                x + signed_byte(a.frames[p]), y + signed_byte(a.frames[p + 1]), 4);
                piece.flip_x = (flags & 64U) != 0;
                piece.flip_y = (flags & 128U) != 0;
                scene.objects->sprites.push_back(std::move(piece));
            }
        };
        if (!c.departure_frame())
            draw(vehicle_picture ? vehicle_picture->sprite_frame : c.frame, FF6_ROM_VALUE_CHOCOBO_RIDING_ORIGIN_0,
                 FF6_ROM_VALUE_CHOCOBO_RIDING_ORIGIN_1);
        else {
            // EE/9872 draws the jump after the mounted handoff.
            const unsigned age = c.departure_frame() - 1U;
            // Original pose/motion choices are supplied data. Fractional width
            // and explicit per-visit increments remain native arithmetic.
            const unsigned phase = age < FF6_ROM_VALUE_CHOCOBO_DISMOUNT_PREPARE_WAIT_0 ? 0
                : age < FF6_ROM_VALUE_CHOCOBO_DISMOUNT_LINEAR_0
                    ? FF6_ROM_VALUE_CHOCOBO_DISMOUNT_PREPARE_FRAME_0
                    : (age - (FF6_ROM_VALUE_CHOCOBO_DISMOUNT_LINEAR_0 - 1)) %
                      (FF6_ROM_VALUE_CHOCOBO_DISMOUNT_CYCLE_MASK_0 + 1);
            draw(a.dismount_frames.at(phase), FF6_ROM_VALUE_CHOCOBO_DISMOUNT_ORIGIN_X_0 +
                 int(age < FF6_ROM_VALUE_CHOCOBO_DISMOUNT_LINEAR_0 ? 0 :
                     (age - (FF6_ROM_VALUE_CHOCOBO_DISMOUNT_LINEAR_0 - 1)) *
                     FF6_ROM_VALUE_CHOCOBO_DISMOUNT_LINEAR_1 / 256),
                 FF6_ROM_VALUE_CHOCOBO_DISMOUNT_LINEAR_2 +
                 int(age < FF6_ROM_VALUE_CHOCOBO_DISMOUNT_LINEAR_0 ? 0 :
                     (age - (FF6_ROM_VALUE_CHOCOBO_DISMOUNT_LINEAR_0 - 1)) * 2));
            const auto pose = static_cast<std::uint8_t>(
                age < FF6_ROM_VALUE_CHOCOBO_DISMOUNT_POSE_SCHEDULE_0
                    ? FF6_ROM_VALUE_CHOCOBO_DISMOUNT_POSE_SCHEDULE_2
                    : age < FF6_ROM_VALUE_CHOCOBO_DISMOUNT_POSE_SCHEDULE_1
                        ? FF6_ROM_VALUE_CHOCOBO_DISMOUNT_POSE_SCHEDULE_3
                        : FF6_ROM_VALUE_CHOCOBO_DISMOUNT_POSE_SCHEDULE_4);
            const auto actor = a.characters.pose(graphics, pose);
            for (unsigned i = 0; i < 6; ++i)
                tiles[character_tile_origin + i] = actor[i];
            colors[FF6_ROM_VALUE_WORLD_DISMOUNT_CHARACTER_PALETTE_0] = a.characters.palettes.at(palette);
            int actor_y = FF6_ROM_VALUE_CHOCOBO_DISMOUNT_ACTOR_MOTION_0;
            int velocity = FF6_ROM_VALUE_CHOCOBO_DISMOUNT_ACTOR_MOTION_1 < 32768
                ? FF6_ROM_VALUE_CHOCOBO_DISMOUNT_ACTOR_MOTION_1
                : FF6_ROM_VALUE_CHOCOBO_DISMOUNT_ACTOR_MOTION_1 - 65536;
            int actor_x = FF6_ROM_VALUE_CHOCOBO_DISMOUNT_ACTOR_MOTION_2;
            for (unsigned t = 0; t <= age &&
                    actor_y < FF6_ROM_VALUE_CHOCOBO_DISMOUNT_ACTOR_MOTION_3; ++t) {
                actor_y += velocity++;
                --actor_x;
            }
            draw(FF6_ROM_VALUE_CHOCOBO_DISMOUNT_FLIP_FRAMES_0 +
                     (a.characters.upper_flip[pose] ? 2 : 0) +
                     (a.characters.lower_flip[pose] ? 1 : 0),
                 actor_x, actor_y);
        }
    }
    if (presentation.castle) {
        const auto& castle = *presentation.castle;
        const unsigned age = castle.frame;
        const auto draw = [&](unsigned frame, int x, int y) {
            const unsigned at = 0xd8U + read16(a.frames, frame * 2);
            const auto count = a.frames.at(at);
            require(at + 1 + count * 4 <= a.frames.size(), "Invalid animation frame");
            for (unsigned i = 0; i < count; ++i) {
                const auto p = at + 1 + i * 4;
                const unsigned flags = a.frames[p + 3], tile = a.frames[p + 2] + (flags & 1U) * 256;
                require(tile >= misc_tile_origin && tile - misc_tile_origin < a.misc.size(), "Invalid world animation tile");
                auto piece =
                    tile_sprite(a.misc[tile - misc_tile_origin], a.object_colors[(flags >> 1U) & 7U],
                                x + signed_byte(a.frames[p]), y + signed_byte(a.frames[p + 1]));
                piece.flip_x = (flags & 64U) != 0;
                piece.flip_y = (flags & 128U) != 0;
                scene.objects->sprites.push_back(std::move(piece));
            }
        };
        const auto oscillation = a.sine.at((age + 1) & 255U) & (FF6_ROM_VALUE_WORLD_CASTLE_PARTICLE_STRIP_1 + 0U);
        // WorldCmd_fd/fe define emitter membership through their record span.
        // The subsequent UpdateSpriteAnim_03 replaces the first record with the
        // parked airship (EE/47A9 hides it here). Remaining emitters precede the
        // castle in original sprite selection order.
        for (unsigned i = 1; i < (castle.finished ? 0U : FF6_ROM_VALUE_WORLD_CASTLE_PARTICLE_STRIP_0); ++i) {
            const auto p = i * 6;
            unsigned phase = a.castle_particles[p + 2], fraction = a.castle_particles[p + 3],
                     jitter = a.castle_particles[p + 5];
            for (unsigned t = 0; t < age; ++t) {
                fraction += a.castle_particles[p + 4];
                if (fraction >= 256) {
                    fraction -= 256;
                    phase = (phase + 1) & (FF6_ROM_VALUE_WORLD_CASTLE_PARTICLE_STRIP_1 + 0U);
                    jitter = a.sine.at((t + 1) & 255U) & (FF6_ROM_VALUE_WORLD_CASTLE_PARTICLE_STRIP_2 + 0U);
                }
            }
            draw(FF6_ROM_VALUE_WORLD_CASTLE_PARTICLE_STRIP_3 + phase, int(a.castle_particles[p]) + int(jitter), a.castle_particles[p + 1]);
        }
        const unsigned height = castle.emerging ? FF6_ROM_VALUE_WORLD_CASTLE_SPRITE_Y_1 - (age + (256U / FF6_ROM_VALUE_WORLD_CASTLE_MOTION_STEP_0 - 1U)) / (256U / FF6_ROM_VALUE_WORLD_CASTLE_MOTION_STEP_0) : FF6_ROM_VALUE_WORLD_CASTLE_SPRITE_Y_0 + age / (256U / FF6_ROM_VALUE_WORLD_CASTLE_MOTION_STEP_0);
        draw(FF6_ROM_VALUE_WORLD_CASTLE_IMAGE_BASE_0 + (height - FF6_ROM_VALUE_WORLD_CASTLE_SPRITE_Y_0) / 8, FF6_ROM_VALUE_WORLD_CASTLE_SPRITE_X_0 + int(oscillation == FF6_ROM_VALUE_WORLD_CASTLE_PARTICLE_STRIP_1 ? 1 : oscillation),
             static_cast<int>(height));
    }
    if (presentation.ship || presentation.pigeon || (w.vehicle && (w.vehicle->esper ||
            (vehicle_picture ? vehicle_picture->arrows : w.vehicle->arrows)))) {
        const auto draw = [&](unsigned frame, int x, int y) {
            // Frame zero means hidden; its directory entry aliases the first
            // airship frame and must not be decoded (DrawVehicleSprites).
            if (!frame)
                return;
            const unsigned at = 216U + read16(a.frames, frame * 2);
            const auto count = a.frames.at(at);
            require(at + 1 + count * 4 <= a.frames.size(), "Truncated travel sprite frame");
            for (unsigned i = 0; i < count; ++i) {
                const auto p = at + 1 + i * 4;
                const unsigned flags = a.frames[p + 3], tile = a.frames[p + 2] + (flags & 1U) * 256;
                require(tile >= misc_tile_origin, "Invalid travel sprite tile");
                const unsigned palette_id = (flags >> 1U) & 7U;
                // UpdateSpriteAnim_05 (EE/4B57) gives the ship field palette 4
                // at both object slots 0 and 4. Its frame attributes alone
                // would select unrelated world colors. Keep that ownership
                // local to this presentation, so ordinary travel is unchanged.
                const auto& colors = presentation.ship && (palette_id == (FF6_ROM_VALUE_WORLD_SHIP_PALETTE_CHOICES_0 & 255U) ||
                                                                  palette_id == (FF6_ROM_VALUE_WORLD_SHIP_PALETTE_CHOICES_0 >> 8U))
                                         ? a.characters.palettes[FF6_ROM_VALUE_WORLD_TRAVEL_CHARACTER_PALETTE_0]
                                     : presentation.pigeon && palette_id == FF6_ROM_VALUE_WORLD_AUXILIARY_OBJECT_PALETTE_0
                                         ? a.characters.palettes[FF6_ROM_VALUE_WORLD_TRAVEL_CHARACTER_PALETTE_0]
                                     : w.vehicle && w.vehicle->esper && palette_id == FF6_ROM_VALUE_WORLD_AUXILIARY_OBJECT_PALETTE_0
                                         ? a.esper_colors : a.object_colors[palette_id];
                auto piece = tile_sprite(a.misc.at(tile - misc_tile_origin), colors,
                    x + signed_byte(a.frames[p]), y + signed_byte(a.frames[p + 1]), 4);
                piece.flip_x = (flags & 64U) != 0;
                piece.flip_y = (flags & 128U) != 0;
                scene.objects->sprites.push_back(std::move(piece));
            }
        };
        if (presentation.pigeon && w.vehicle && presentation.actor_visible)
            draw(a.pigeon_frames.at(presentation.pigeon_phase), FF6_ROM_VALUE_WORLD_FLIGHT_SPRITE_ORIGIN_0,
                 FF6_ROM_VALUE_WORLD_FLIGHT_SPRITE_ORIGIN_0 - int((w.vehicle->altitude / 256U) * (FF6_ROM_VALUE_WORLD_TRAVEL_ALTITUDE_GAIN_0 + 0U) / 256U));
        if (presentation.ship && presentation.actor_visible)
            draw(FF6_ROM_VALUE_WORLD_SHIP_FRAME_BASE_0 + w.facing * 2 + ((w.walk_clock / FF6_ROM_VALUE_WORLD_SHIP_FRAME_PERIOD_0) & 1U), FF6_ROM_VALUE_WORLD_SHIP_SPRITE_ORIGIN_0, FF6_ROM_VALUE_WORLD_SHIP_SPRITE_ORIGIN_1);
        if (w.vehicle && w.vehicle->esper && presentation.actor_visible)
            draw(vehicle_picture ? vehicle_picture->sprite_frame : w.vehicle->sprite_frame, FF6_ROM_VALUE_WORLD_FLIGHT_SPRITE_ORIGIN_0,
                 FF6_ROM_VALUE_WORLD_FLIGHT_SPRITE_ORIGIN_0 - int(((vehicle_picture ? vehicle_picture->altitude : w.vehicle->altitude) / 256U) *
                           (FF6_ROM_VALUE_WORLD_TRAVEL_ALTITUDE_GAIN_0 + 0U) / 256U));
        if (w.vehicle && (vehicle_picture ? vehicle_picture->arrows : w.vehicle->arrows)) {
            const auto& v = *w.vehicle;
            const int lean = vehicle_picture ? vehicle_picture->lean : world_vehicle_camera_lean(v);
            const int ground = (vehicle_picture ? vehicle_picture->ground_rows : world_vehicle_ground_rows(v)) -
                               (lean < 0 ? -lean - 1 : lean) / 2;
            const int y = (255 - ground) & 255;
            const unsigned phase = (vehicle_picture ? vehicle_picture->arrow_clock : v.arrow_clock) / FF6_ROM_VALUE_WORLD_TRAVEL_ARROW_PHASE_PERIOD_0;
            const bool left = vehicle_picture ? vehicle_picture->left : v.left;
            draw(left ? FF6_ROM_VALUE_WORLD_TRAVEL_ARROW_FRAMES_0 : FF6_ROM_VALUE_WORLD_TRAVEL_ARROW_FRAMES_1, left ? FF6_ROM_VALUE_WORLD_TRAVEL_ARROW_X_0 : FF6_ROM_VALUE_WORLD_TRAVEL_ARROW_X_1, y);
            if (phase) draw((left ? FF6_ROM_VALUE_WORLD_TRAVEL_ARROW_FRAME_BASES_0 : FF6_ROM_VALUE_WORLD_TRAVEL_ARROW_FRAME_BASES_1) + phase, left ? FF6_ROM_VALUE_WORLD_TRAVEL_ARROW_X_1 : FF6_ROM_VALUE_WORLD_TRAVEL_ARROW_X_0, y);
        }
    }
    if ((w.vehicle && w.map != 2 && !w.vehicle->esper && presentation.actor_visible && !crash && !presentation.pigeon) ||
        (!vehicle_view && (presentation.parked_airship || transition_ground))) {
        unsigned frame = 0;
        int x = FF6_ROM_VALUE_WORLD_FLIGHT_SPRITE_ORIGIN_0, y = FF6_ROM_VALUE_WORLD_FLIGHT_SPRITE_ORIGIN_0;
        const bool flying = w.vehicle.has_value();
        if (falcon) {
            frame = falcon->ship_frame;
            x = falcon->picture_x; y = falcon->picture_y;
        } else if (transition_camera || transition_ground) {
            frame = transition->sprite_frame;
            x = transition_ground ? FF6_ROM_VALUE_WORLD_AIRSHIP_GROUND_SCREEN_X_0 : FF6_ROM_VALUE_WORLD_FLIGHT_SPRITE_ORIGIN_0;
            y = transition->phase == AirshipPhase::land_ground
                ? (transition->sprite_y >= 0 ? transition->sprite_y / 256 : -((-transition->sprite_y + 255) / 256))
                : transition->sprite_y;
        } else if (flying) {
            frame = vehicle_picture ? vehicle_picture->sprite_frame : w.vehicle->sprite_frame;
            const auto& v = *w.vehicle;
            const bool settling = vehicle_picture ? vehicle_picture->settling : v.lift_speed != 0;
            const unsigned altitude = vehicle_picture ? vehicle_picture->altitude : v.altitude;
            y -= settling ? (vehicle_picture ? vehicle_picture->lift_offset : v.lift_offset)
                          : static_cast<int>((altitude / 256U) * (FF6_ROM_VALUE_WORLD_TRAVEL_ALTITUDE_GAIN_0 + 0U) / 256U);
            if (frame) draw_flight_shadow(a, w, presentation, scene);
            if (presentation.smoke) {
                const auto& smoke = *presentation.smoke;
                frame = smoke.rotor + 1U;
                x = FF6_ROM_VALUE_WORLD_FLIGHT_SPRITE_ORIGIN_0 + smoke.jitter_x;
                y = smoke.height / 256 + smoke.jitter_y;
            }
        } else {
            const auto at = *presentation.parked_airship;
            const bool enhanced=smooth&&free_motion&&!transition;
            const auto relative=[&](int n){return (enhanced||margin)?int(wrapped(n+2048,4095))-2048:n;};
            const int dy=relative(int(at.y)*16-int(w.y));
            if (dy >= -int(FF6_ROM_VALUE_WORLD_PARKED_VERTICAL_BOUNDS_0) && dy < int(FF6_ROM_VALUE_WORLD_PARKED_VERTICAL_BOUNDS_1)) {
                const auto& projection = a.parked_airship_projection;
                const unsigned depth = projection[static_cast<unsigned>(dy + int(FF6_ROM_VALUE_WORLD_PARKED_VERTICAL_BOUNDS_0))];
                if(enhanced){
                    // Camera motion decreases the ship's relative position.
                    // Interpolate the original depth lookup before snapping
                    // the complete hull to the native sprite grid.
                    const int next = std::clamp(dy + int(FF6_ROM_VALUE_WORLD_PARKED_VERTICAL_BOUNDS_0) + (walk_y < 0 ? 1 : -1),
                                                0, static_cast<int>(projection.size()) - 1);
                    const unsigned adjacent = projection[static_cast<unsigned>(next)];
                    const unsigned weight = static_cast<unsigned>(std::abs(walk_y));
                    const unsigned row = (depth * (256U - weight) + adjacent * weight + 128U) / 256U;
                    const unsigned scale = camera_scale / ((FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_ORIGIN_0 + row * FF6_ROM_VALUE_WORLD_ONFOOT_PROJECTION_STEP_0) >> 8U);
                    const int dx = relative(int(at.x) * 16 - int(w.x));
                    const int projected = (dx * 256 - walk_x) / int(std::max(1U, scale));
                    draw_smooth_parked_airship(a, presentation, (w.map?FF6_ROM_VALUE_WORLD_PARKED_FRAME_CHOICES_0+FF6_ROM_VALUE_WORLD_PARKED_FRAME_CHOICES_1+0U:FF6_ROM_VALUE_WORLD_PARKED_FRAME_CHOICES_0+0U)+3U,
                                               FF6_ROM_VALUE_WORLD_PARKED_SPRITE_ORIGIN_0 + projected, int(row) - 4, row, scene);
                }else{
                    const int dx=relative(int(at.x)*16-int(w.x)-FF6_ROM_VALUE_WORLD_PARKED_HORIZONTAL_BIAS_0);
                    const unsigned distance=static_cast<unsigned>(std::abs(dx));
                    const unsigned projected=distance+(((distance*(FF6_ROM_VALUE_WORLD_PARKED_PROJECTION_FACTOR_0+0U)*depth)/256U)/(FF6_ROM_VALUE_WORLD_PARKED_PROJECTION_DIVISOR_0+0U)&255U);
                    // The native cutoff was sufficient for a 256-dot view.
                    // At wider aspects keep genuine side-visible hull pieces.
                    const unsigned limit=margin?std::max(unsigned{FF6_ROM_VALUE_WORLD_PARKED_HORIZONTAL_EXTENT_0},unsigned{view_width}/2U+32U):FF6_ROM_VALUE_WORLD_PARKED_HORIZONTAL_EXTENT_0;
                    if(projected<limit){x=FF6_ROM_VALUE_WORLD_PARKED_SPRITE_ORIGIN_0+(dx<0?-static_cast<int>(projected):static_cast<int>(projected));y=static_cast<int>(depth)-FF6_ROM_VALUE_WORLD_PARKED_SPRITE_Y_BIAS_0;frame=(w.map?FF6_ROM_VALUE_WORLD_PARKED_FRAME_CHOICES_0+FF6_ROM_VALUE_WORLD_PARKED_FRAME_CHOICES_1+0U:FF6_ROM_VALUE_WORLD_PARKED_FRAME_CHOICES_0+0U)+depth/FF6_ROM_VALUE_WORLD_PARKED_FRAME_DEPTH_0;}
                }
            }
        }
        const auto draw = [&](unsigned image, int px, int py) {
            draw_vehicle_frame(a, presentation, image, px, py, scene);
        };
        if (falcon) {
            for (const auto& splash : falcon->picture)
                draw(splash.frame, splash.x, splash.y);
            draw(falcon->wake_frame, FF6_ROM_VALUE_FALCON_INITIAL_POSITION_0 / 256, FF6_ROM_VALUE_FALCON_WAKE_HEIGHT_0);
        }
        if (presentation.smoke)
            for (const auto& particle : presentation.smoke->picture)
                draw(particle.frame, particle.x / 256, particle.y);
        draw_vehicle_frame(a, presentation, frame, x, y, scene, !flying);
    }
    // Liftoff keeps the on-foot overlay until the screen goes dark. Landing
    // explicitly hides it at the start of the camera sweep (EE/9653).
    if (w.minimap && w.map != 2 && (!transition || transition->phase == AirshipPhase::lift_ground ||
                                    transition->phase == AirshipPhase::descend)) {
        require(a.minimap.size() >= 64 && a.misc.size() > FF6_ROM_VALUE_WORLD_MINIMAP_POSITION_LOCAL_TILE_0, "Missing minimap graphics");
        const auto& marker_tile = w.chocobo ? a.chocobo_tiles.at(FF6_ROM_VALUE_WORLD_MINIMAP_MARKER_TILES_0) : a.misc[FF6_ROM_VALUE_WORLD_MINIMAP_POSITION_LOCAL_TILE_0];
        const int marker_x = vehicle_picture ? vehicle_picture->x : w.x;
        const int marker_y = vehicle_picture ? vehicle_picture->y : w.y;
        auto marker =
            tile_sprite(marker_tile, a.object_colors[FF6_ROM_VALUE_WORLD_MINIMAP_PALETTE_0], FF6_ROM_VALUE_WORLD_MINIMAP_MARKER_ORIGIN_0 + marker_x / 64 + margin, FF6_ROM_VALUE_WORLD_MINIMAP_MARKER_ORIGIN_1 + marker_y / 64, 4);
        scene.objects->sprites.insert(scene.objects->sprites.begin(), std::move(marker));
        if (vehicle_view) {
            const unsigned angle = (vehicle_picture ? vehicle_picture->sky_heading
                                   : w.chocobo ? w.chocobo->heading : w.vehicle->heading) / 256;
            const int dx = int(a.sine.at(angle % 180) / 64) * (angle < 180 ? -1 : 1);
            const int dy =
                int(a.sine.at(angle % 180 + 90) / 64) * (angle < 90 || angle >= 270 ? -1 : 1);
            const auto& direction_tile = w.chocobo ? a.chocobo_tiles.at(FF6_ROM_VALUE_WORLD_MINIMAP_MARKER_TILES_1) : a.misc.at(FF6_ROM_VALUE_WORLD_MINIMAP_DIRECTION_LOCAL_TILE_0);
            auto direction = tile_sprite(direction_tile, a.object_colors[FF6_ROM_VALUE_WORLD_MINIMAP_PALETTE_0],
                                         FF6_ROM_VALUE_WORLD_MINIMAP_MARKER_ORIGIN_0 + 1 + marker_x / 64 + dx + margin, FF6_ROM_VALUE_WORLD_MINIMAP_MARKER_ORIGIN_1 + 1 + marker_y / 64 + dy, 4);
            scene.objects->sprites.insert(scene.objects->sprites.begin() + 1, std::move(direction));
        }
        for (unsigned y = 0; y < 8; ++y)
            for (unsigned x = 0; x < 8; ++x) {
                auto piece = tile_sprite(
                    a.minimap[(y / 4) * 32 + ((y / 2) % 2) * 8 + (y % 2) * 16 + x],
                    a.object_colors[FF6_ROM_VALUE_WORLD_MINIMAP_PALETTE_0], FF6_ROM_VALUE_WORLD_MINIMAP_ORIGIN_0 + int(x) * 8 + margin, FF6_ROM_VALUE_WORLD_MINIMAP_ORIGIN_1 + int(y) * 8, vehicle_view ? 1 : 4);
                piece.mix = {ColorBlend::average, ColorBlend::none};
                scene.objects->sprites.push_back(std::move(piece));
            }
    }
    if (vehicle_view && !presentation.approach && !crash && !falcon) {
        // InitVehicleSprites/UpdateGradientSprites: five rows of authored
        // 16-pixel fog pieces. The lower rows are behind terrain on the visible
        // plane, but supply its additive operand. This also preserves the
        // original half-add minimap overlay below picture row 156.
        scene.objects->operand = true;
        const int lean = vehicle_picture ? vehicle_picture->lean
                         : w.vehicle ? world_vehicle_camera_lean(*w.vehicle)
                                   : world_vehicle_lean(w.chocobo->turn, w.chocobo->speed);
        const int size = lean < 0 ? -lean : lean;
        const int rows = vehicle_picture ? vehicle_picture->ground_rows
                         : w.vehicle ? world_vehicle_ground_rows(*w.vehicle)
                                   : banked_ground_rows(lean);
        const auto slope = [size](unsigned column) {
            return size ? int((column + 1) * unsigned(size + 1) / 32) : 0;
        };
        const int extra = expanded ? (margin+23)/16 : 0;
        // Outside the native aperture the tilted fog can cross the original
        // split in either direction. Follow both edges of the opaque band.
        std::vector<int> fog_top(expanded?view_width:0U,224);
        std::vector<int> ground_top(expanded?view_width:0U,224);
        const auto signed_slope = [size](int column) {
            if (!size) return 0;
            const int n = (column+1)*(size+1);
            return (n-int(wrapped(n,31)))/32;
        };
        const int direction = lean < 0 ? 1 : -1;
        int y = FF6_ROM_VALUE_WORLD_FOG_VERTICAL_ORIGIN_0 - rows + std::max(0, lean) + direction*(signed_slope(-extra*2)-slope(0));
        int previous = signed_slope(-extra*2);
        for (int column = -extra; column < int(FF6_ROM_VALUE_WORLD_FOG_COLUMN_COUNT_0)+extra; ++column) {
            unsigned variant = 0;
            const int next = signed_slope(column * 2 + 1);
            if (next != previous) {
                previous = next;
                variant = lean < 0 ? FF6_ROM_VALUE_WORLD_FOG_ROW_LAYOUT_5 + 1 : FF6_ROM_VALUE_WORLD_FOG_ROW_LAYOUT_5;
                if (lean < 0)
                    ++y;
            }
            for (unsigned row = 0; row < FF6_ROM_VALUE_WORLD_FOG_ROW_LAYOUT_0; ++row) {
                const unsigned tile = (row < FF6_ROM_VALUE_WORLD_FOG_ROW_LAYOUT_2 ? row * FF6_ROM_VALUE_WORLD_FOG_ROW_LAYOUT_3 : FF6_ROM_VALUE_WORLD_FOG_ROW_LAYOUT_4) + variant;
                for (unsigned py = 0; py < 2; ++py)
                    for (unsigned px = 0; px < 2; ++px) {
                        auto piece = tile_sprite(a.animation.at(tile + py * 16 + px),
                                                 a.object_colors[row < FF6_ROM_VALUE_WORLD_FOG_ROW_LAYOUT_1 ? FF6_ROM_VALUE_WORLD_FOG_SPRITE_STYLES_0 : FF6_ROM_VALUE_WORLD_FOG_SPRITE_STYLES_1],
                                                 FF6_ROM_VALUE_WORLD_FOG_HORIZONTAL_ORIGIN_0 + column * 16 + int(px * 8),
                                                 y + int(row * 16 + py * 8), row < FF6_ROM_VALUE_WORLD_FOG_ROW_LAYOUT_1 ? FF6_ROM_VALUE_WORLD_FOG_SPRITE_STYLES_2 * 2 + 1 : FF6_ROM_VALUE_WORLD_FOG_SPRITE_STYLES_3 * 2 + 1);
                        // The Trench has no panorama. Outside the native
                        // columns, tilted color operands can protrude
                        // above the seabed and appear as a bright wedge.
                        if (w.map == 2 && row >= FF6_ROM_VALUE_WORLD_FOG_ROW_LAYOUT_1 && (column < 0 || column >= int(FF6_ROM_VALUE_WORLD_FOG_COLUMN_COUNT_0))) {
                            const int hidden = std::clamp(224 - rows - piece.y, 0, 8);
                            std::fill_n(piece.pixels.begin(), hidden * 8, 0);
                        }
                        if(expanded && w.map!=2 && row<=2){
                            for(unsigned tx=0;tx<8;++tx){
                                const int screen_x=piece.x+margin+int(tx);
                                if(screen_x<0||screen_x>=view_width||
                                   (screen_x>=margin+8&&screen_x<margin+248))continue;
                                for(unsigned ty=0;ty<8;++ty)if(piece.pixels[ty*8+tx]){
                                    auto& top=(row<2?fog_top:ground_top)[static_cast<unsigned>(screen_x)];
                                    top=std::min(top,piece.y+int(ty));break;
                                }
                            }
                        }
                        scene.objects->sprites.push_back(std::move(piece));
                    }
            }
            if (variant && lean > 0)
                --y;
            const int after = signed_slope(column * 2 + 2);
            if (after != previous) {
                previous = after;
                y += lean < 0 ? 1 : -1;
            }
        }
        if(expanded&&w.map!=2&&!scene.affine_layers.empty()){
            auto& sky=scene.affine_layers.front();
            const unsigned horizon=224U-static_cast<unsigned>(rows);
            // On the high side, the lower (additive) fog would otherwise
            // blend with empty panorama padding until the horizontal split.
            // Expose the projected ground behind it in the extra columns.
            for (unsigned x = 0; x < view_width; ++x) {
                const bool left = int(x) < margin + 8;
                if (left ? lean >= 0 : lean <= 0) continue;
                for (int y = std::max(-vmargin, ground_top[x]); y < int(horizon); ++y) {
                    const auto index = static_cast<unsigned>(y + vmargin);
                    auto& sky_line = sky.lines[index];
                    auto& ground = layer.lines[index];
                    ground.enabled = true;
                    if (left) {
                        sky_line.left = static_cast<std::uint16_t>(x+1);
                        ground.right = sky_line.left;
                    } else {
                        sky_line.right = std::min(sky_line.right, static_cast<std::uint16_t>(x));
                        ground.left = sky_line.right;
                    }
                }
            }
            // The panorama was decoded for all rows, even those ordinarily
            // hidden by the horizontal terrain IRQ. Reveal only the small
            // newly exposed wedge up to actual opaque fog coverage. Keep the
            // entire original aperture and every fog/terrain pixel intact.
            for(unsigned y=horizon+static_cast<unsigned>(vmargin);y<view_height;++y){
                bool extended=false;
                for(unsigned x=0;x<view_width;++x){
                    const bool outside=int(x)<margin+8||int(x)>=margin+248;
                    const unsigned tile=(y/8)*sky.columns+x/8;
                    auto& sample=sky.tiles[tile][(y%8)*8+x%8];
                    if(outside&&int(y)-vmargin<fog_top[x]&&fog_top[x]<224)extended|=sample!=0;
                    else sample=0;
                }
                sky.lines[y].enabled=extended;
            }
        }
    }
    layer.depth = vehicle_view ? 2 : 1;
    // EE/0B30 shows the terrain on both planes while the normal additive
    // flight mix is still active. The crash has no separate fog sprites.
    layer.operand = !vehicle_view || crash;
    if (w.map == 2) {
        // Underwater terrain subtracts the authored fog colors; it does not
        // inherit the chocobo/airship lower-screen half-add minimap split.
        layer.mix = {static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_UNDERWATER_ARITHMETIC_0), ColorBlend::none};
    } else if (w.chocobo) {
        auto near = layer;
        near.mix = {static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_CHOCOBO_NEAR_ARITHMETIC_0), ColorBlend::none};
        layer.mix = {static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_VEHICLE_ARITHMETIC_0), ColorBlend::none};
        for (unsigned y = 0; y < view_height; ++y) {
            near.lines[y].enabled &= int(y)-vmargin >= int(FF6_ROM_VALUE_WORLD_CHOCOBO_BLEND_DEADLINE_0);
        }
        // The small foreground strip doesn't need a second copy of the
        // distant map. Keep both sets of rays in their own local coordinates.
        if (expanded) prepare_adaptive_terrain(a,near,margin,map_side);
        scene.affine_layers.push_back(std::move(near));
    } else if (w.vehicle) {
        // AirshipIRQ only changes the projection. Unlike ChocoIRQ it never
        // halves the lower picture's color addition (EE/A6B7 vs EE/A6CF).
        layer.mix = {static_cast<ColorBlend>(FF6_ROM_VALUE_WORLD_SCENE_VEHICLE_ARITHMETIC_0), ColorBlend::none};
    }
    // Include the complete visible bank and the first ray below the
    // Chocobo mix change before bounding the distant map.
    if (expanded) prepare_adaptive_terrain(a,layer,margin,map_side);
    if (w.chocobo && w.map != 2)
        for (unsigned y = unsigned{FF6_ROM_VALUE_WORLD_CHOCOBO_BLEND_DEADLINE_0} + static_cast<unsigned>(vmargin); y < view_height; ++y)
            layer.lines[y].enabled = false;
    scene.affine_layers.push_back(std::move(layer));
    if (presentation.approach) compose_world_approach(a, *presentation.approach, scene);
    if (expanded && scene.objects) {
        for (auto& sprite : scene.objects->sprites) {sprite.x += margin;sprite.y += vmargin;}
    }
    return scene;
}
RasterScene compose_world_scene(const WorldAssets& a,const WorldState& w,std::uint8_t graphics,
                                std::uint8_t palette,std::uint8_t brightness,std::uint16_t camera_scale,
                                const WorldPresentation& presentation,std::uint16_t view_width,bool smooth,bool free_motion){
    return compose_world_scene(a,w,graphics,palette,brightness,camera_scale,presentation,view_width,smooth,free_motion,224);
}
} // namespace ff6
