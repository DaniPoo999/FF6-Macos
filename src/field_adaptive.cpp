#include "ff6/field_loop.hpp"
#include "ff6/field_adaptive.hpp"
#include "ff6/field_overlay.hpp"
#include "adaptive_room_policies.hpp"
#include <algorithm>
#include <map>

namespace ff6 {
namespace {
int mod(int x,int n) { const int r=x%n; return r<0?r+n:r; }
int floor_div(int x,int n) { return (x-mod(x,n))/n; }
// The reference wide-view research identifies these small maps' safe edge
// strips. Record only the numeric scenery ranges, not its rendering code;
// all source texels below are decoded from our user's own loaded map.
// The decoded-room audit identifies separate interiors on stationary
// base layers. More than one region may belong to a single map identity.
struct AuditedRoomSpan {int row,left,right;};
constexpr AuditedRoomSpan audited_spans[]{
#include "adaptive_room_exclusions.inc"
};
std::uint8_t room_void_tile(const FieldMap& map,unsigned index,const AdaptiveFieldRoom& room){
    // Use original empty layout data rather than a live script's scratch
    // edits to a storage page. The source graphics/palette are still live.
    const auto& layout=map.definition.layouts[index];
    if(layout.resource==0)return 0;
    const auto offset=std::size_t{static_cast<unsigned>(room.empty_y)}*layout.width+static_cast<unsigned>(room.empty_x);
    if(room.empty_x<layout.width&&room.empty_y<layout.height&&offset<map.layouts[index].size())
        return map.layouts[index][offset];
    return field_map_tile(map,static_cast<std::uint8_t>(index),static_cast<unsigned>(room.empty_x),static_cast<unsigned>(room.empty_y));
}
struct SideEntry { std::uint16_t id; int left,right; };
constexpr SideEntry scenery_ranges[]{
    {14,2,2},{16,2,2},{93,1,1},{127,1,1},{115,2,4},{131,2,4},{185,4,3},{297,1,1},{396,3,3},
    {159,5,4},{170,5,4},{166,4,4},{177,3,2},{318,3,2},{229,3,3},{389,2,2},
    {395,2,2},{398,2,1},{400,2,1},{403,2,1},
    {399,1,0}, // keep the cliff's rock grain pointing the same way
    {71,1,1},{99,1,1},{101,1,1},{108,1,1},{129,2,2},{156,2,2},{181,2,2},
    {130,2,2},{133,2,2},{134,4,4},{216,1,1},
    {91,-1,3},{220,-1,3},{122,4,4},
    {230,2,1},{258,1,1},{260,1,1},{266,1,1},{337,4,4},{409,4,4},
    {264,-2,-2},{272,-2,-2},{152,-1,1},{274,-2,-2},{9,1,1},
    {278,1,1},{358,1,1},{385,1,1},{391,2,2},
    {359,1,1},{360,1,1},{361,1,1},{362,1,3},{363,1,1},{364,1,1},
    {365,1,1},{366,1,1},{367,1,1},{368,1,1},{369,1,1},{370,1,1},{236,-3,-3}
};
std::optional<AdaptiveScenerySides> small_map_scenery(const FieldMapDefinition& def,int origin,
                                                       std::uint16_t width,std::uint16_t id){
    if(width<=256)return std::nullopt;
    const auto it=std::ranges::find(scenery_ranges,id,&SideEntry::id);
    if(it==std::end(scenery_ranges))return std::nullopt;
    const bool bounded=def.scroll_bounds[0]!=0;
    // Unbounded 16-tile maps only have safe sides at the original centered
    // pose. Never repeat an adjacent room or a scripted wraparound.
    if(!bounded&&mod(origin+8,int(def.layouts[0].width)*16)!=16)return std::nullopt;
    const int end=std::max<int>(15,def.scroll_bounds[0])+1;
    if(end<16)return std::nullopt;
    return AdaptiveScenerySides{it->left,it->right,end};
}
struct EdgeCell { int x; bool flip; };
EdgeCell extend_scenery_column(int x,const AdaptiveScenerySides& sides){
    const bool left=x<1;
    const int rule=left?sides.left:sides.right;
    if(rule==-1)return {0,false};
    if(rule==-2)return {left?std::max(-2,x):std::min(sides.end+2,x),false};
    const int extent=std::min(rule,sides.end-1);
    if(extent<=0)return {left?1:sides.end-1,false};
    const int distance=left?-x:x-sides.end;
    const bool turn=(distance/extent)%2==0;
    const int within=distance%extent;
    const int inward=turn?within:extent-1-within;
    return {left?1+inward:sides.end-1-inward,turn};
}
// A sloped panorama repeats after a horizontal run and a one-row rise.
// Accept only complete pages with distinct flat caps and at least three
// repeats. Unrelated tiles, staged edits and ordinary weather keep wrapping.
int panorama_run(const FieldMap& map) {
    const auto& page=map.layouts[1];
    const auto& layout=map.definition.layouts[1];
    const int w=layout.width,h=layout.height;
    if(h<3||h>64||w<3||!map.tile_edits[1].empty()||page.size()<std::size_t(w*h))return 0;
    const auto first=page.begin(),last=first+(h-1)*w;
    if(*first==*last||!std::all_of(first,first+w,[&](auto v){return v==*first;})||
       !std::all_of(last,last+w,[&](auto v){return v==*last;}))return 0;
    for(int run=1;run<=w/3;++run){
        int y=1;
        for(;y<h;++y){
            const auto row=first+y*w;
            if(!std::equal(row,row+w-run,row-w+run))break;
        }
        if(y==h)return run;
    }
    return 0;
}
// Keep the full 208-row field in view. A bounded page may shorten the
// visible interval, but neither an effect nor a caption moves the camera.
struct VerticalFieldView { int anchor,top,bottom; };
std::optional<VerticalFieldView> tall_field_view(const FieldMapDefinition& def,int origin,int height) {
    const int nominal=(int(height)-224)/2;
    const int raw_origin=mod(origin,65536);
    const int normalized=raw_origin>=32768?raw_origin-65536:raw_origin;
    const int map_extent=int(def.layouts[0].height)*16;
    const bool bounded=def.scroll_bounds[1]!=0;
    const int size=bounded?std::min(map_extent,std::max<int>(14,def.scroll_bounds[1])*16):map_extent;
    if(size<208)return {};
    int anchor=nominal,top=0,bottom=height;
    if(bounded){
        const int lo=-normalized,hi=size-normalized;
        if(lo>7||hi<215)return {};
        anchor=size>=height?-std::clamp(-nominal,lo,hi-int(height)):(int(height)-size)/2-lo;
        anchor=std::clamp(anchor,-7,int(height)-215);
        top=std::max(0,lo+anchor);bottom=std::min<int>(height,hi+anchor);
    }else{
        // No duplicate page, even if a 16-metatile layout is shorter than
        // the current window. Near a page end slide the viewport without
        // changing any gameplay coordinates.
        const int before=mod(normalized+7,size);
        if(size<int(height)){
            top=(int(height)-size)/2;bottom=top+size;
        }else if(before+208<=size){
            const int start=std::clamp(before-7-nominal,0,size-int(height));
            anchor=before-7-start;
            anchor=std::clamp(anchor,-7,int(height)-215);
        }
    }
    if(top>7+anchor||bottom<215+anchor)return {};
    return VerticalFieldView{anchor,top,bottom};
}
} // namespace
bool AdaptiveFieldRoom::contains(int x,int y) const {
    if(!foreign_only&&(x<left||x>=right||y<top||y>=bottom))return false;
    for(unsigned i=exclusion_first;i<unsigned{exclusion_first}+exclusion_count;++i){
        const auto& span=audited_spans[i];
        if(span.row>y)break; // generated spans are sorted by row
        if(span.row==y&&x>=span.left&&x<span.right)return false;
    }
    return true;
}
static std::optional<AdaptiveFieldRoom> find_field_room(std::uint16_t identity,FieldOrigin display_origin,
                                                        const FieldMapDefinition* def) {
    // Chocobo stable (map 15) is a small room in a 128x64-metatile shared
    // storage page. Both exterior entrances land at (88,46); the rendered
    // stable art spans x84..92/y32..46, with a large unrelated pot grid
    // beginning at (99,25) and another room to its left. Preserve the actual
    // empty gutter around the stable, not the other rooms in the page.
    if(identity==15){
        const int x=mod(display_origin.x+128,128*16)/16;
        const int y=mod(display_origin.y+112,64*16)/16;
        if(x<83||x>93||y<31||y>47)return {};
        return AdaptiveFieldRoom{80,28,98,51,80,46};
    }
    // Entrance hall (map 104) has a separate 128x64 interior page. Its
    // real hall is x90..111/y43..51; the left neighboring room is x73..81.
    // In a narrower view retain normal camera following but clamp it
    // against the hall's real bounds, not the larger storage page.
    if(identity==104){
        const int x=mod(display_origin.x+128,128*16)/16;
        const int y=mod(display_origin.y+112,64*16)/16;
        if(x<89||x>112||y<42||y>54)return {};
        return AdaptiveFieldRoom{88,40,115,56,88,40,1616,760,352,144,true};
    }
    // Adventuring School's three classrooms use the identical 64x64
    // storage page. Their actual room occupies x52..62/y23..34. The
    // original player's centered scroll crosses the page seam from this
    // room, showing unrelated rooms at the opposite end and producing a
    // large camera slide across the empty gutter. Frame the whole classroom
    // (176x192 pixels) at a constant visual center instead.
    if(identity>=105&&identity<=107){
        const int x=mod(display_origin.x+128,64*16)/16;
        const int y=mod(display_origin.y+112,64*16)/16;
        if(x<51||x>63||y<22||y>36)return {};
        return AdaptiveFieldRoom{50,21,64,38,50,38,920,464};
    }
    std::optional<AdaptiveFieldRoom> choice;
    for(const auto& policy:detail::audited_rooms){
        if(policy.identity!=identity)continue;
        if(def){
            const auto& base=def->layouts[0];
            if(base.resource!=policy.layout||base.width!=policy.width||base.height!=policy.height||
               def->scroll_bounds!=policy.scroll_bounds)continue;
            if(policy.secondary_layout){
                const auto& second=def->layouts[1];
                if(second.resource!=policy.secondary_layout||second.width!=base.width||
                   second.height!=base.height||def->offsets[0]||def->offsets[1])continue;
            }
        }
        const int x=mod(display_origin.x+128,policy.width*16)/16;
        const int y=mod(display_origin.y+112,policy.height*16)/16;
        AdaptiveFieldRoom candidate{policy.left,policy.top,policy.right,policy.bottom,policy.empty_x,policy.empty_y,
            0,0,0,0,!policy.separate_overlay,true,policy.width,policy.height,policy.layout,policy.exclusion_first,policy.exclusion_count,policy.foreign_only};
        if(!candidate.selects(x,y))continue;
        if(policy.separate_overlay)candidate.overlay_aperture=display_origin;
        // A sparse mask identifies foreign cells but need not describe
        // the outline of one room. Only frame complete rectangles.
        if(!policy.foreign_only&&!policy.exclusion_count){
            const int left=policy.left+policy.left_gutter;
            const int right=policy.right-policy.right_gutter;
            candidate.frame_x=(left+right)*8;
            candidate.frame_width=(right-left)*16;
        }
        // A sparse mask only rules out occupied foreign cells. A hole
        // inside a bounded room (e.g. the Zone Eater entrance floor)
        // can pass both tests without belonging to the larger cave.
        // Prefer the positive boundary. Equal claims remain ambiguous.
        if (choice && choice->foreign_only == candidate.foreign_only) return {};
        if (!choice || choice->foreign_only) choice=candidate;
    }
    return choice;
}
std::optional<AdaptiveFieldRoom> adaptive_field_room(std::uint16_t identity,FieldOrigin display_origin) {
    return find_field_room(identity,display_origin,nullptr);
}
static bool owns_origin(const AdaptiveFieldRoom& room, FieldOrigin origin) {
    return room.selects(mod(origin.x+128,room.page_width*16)/16,
                        mod(origin.y+112,room.page_height*16)/16);
}
void AdaptiveRoomFocus::PageStart::observe_riders(const FieldObjects& field, unsigned leader) {
    // Before the CA/632F pursuit the party is mounted and visible, but waiting
    // outside the shot. Decide once, before the camera and riders move.
    // Don't crop ordinary companions, individual riders or passing NPCs.
    if (leader >= 16) return;
    const auto& first = field.objects[leader];
    if (!first.membership.enabled || !first.membership.visible || first.ride != FieldRide::chocobo) return;
    unsigned count = 0;
    bool left_of_shot = true, right_of_shot = true;
    for (unsigned i = 0; i < 16; ++i) {
        const auto& actor = field.objects[i];
        if (!actor.membership.enabled || !actor.membership.visible ||
            actor.membership.party != first.membership.party) continue;
        if (actor.ride != FieldRide::chocobo) return;
        const int x = mod(int(actor.x >> 8U) - origin.x + 32768, 65536) - 32768;
        left_of_shot &= x + 32 <= 0;
        right_of_shot &= x >= 256;
        ++count;
    }
    if (count >= 2 && left_of_shot) riders = Entrance::left;
    if (count >= 2 && right_of_shot) riders = Entrance::right;
}
void AdaptiveRoomFocus::publish(const FieldMapDefinition& def, std::uint16_t identity,
                                FieldOrigin origin, int dx, bool coupled, bool black) {
    if (resume_at) {
        if (origin != *resume_at) {
            // A contact battle or startup event can specify a different shot.
            follow_origin.reset();
            followed_player.reset();
            page_start.reset();
        } else {
            if (black) return;
            // The new loop's first delta is measured from zero. The camera
            // itself hasn't moved, so none of that is player follow travel.
            dx = 0;
        }
        resume_at.reset();
    }
    if (black) page_start.reset();
    if (!coupled) {
        if (!black && !follow_origin && !page_start) page_start=PageStart{origin};
        return;
    }

    // C0/9D16 releases the camera without moving it. Only actual follow
    // travel can change the held correction, in the same direction and by
    // at most that distance. A stationary handoff has no catch-up drift.
    const auto previous=follow_origin;
    follow_origin=origin;
    followed_player=player_pixels;
    if (black || (!page_start && (!previous || previous->x+dx==origin.x))) return;
    const auto room=find_field_room(identity,origin,&def);
    if (!room || !room->audited || !room->frame_x ||
        (previous && !owns_origin(*room,*previous)) ||
        (page_start && !owns_origin(*room,page_start->origin))) {
        page_start.reset();
        return;
    }
    if (previous) {
        const int distance=mod(origin.x-previous->x+32768,65536)-32768;
        dx=std::clamp(distance,std::min(0,dx),std::max(0,dx));
        follow_origin->x=mod(previous->x+8+dx,65536)-8;
    }
    if (page_start) {
        // A storage-page clamp and a room clamp need not agree at any
        // given aspect ratio. Bound the join even after a direction change.
        const int extent=room->page_width*16;
        page_start->left=std::max(-extent,page_start->left+std::min(0,dx));
        page_start->right=std::min(extent,page_start->right+std::max(0,dx));
    }
}
AdaptiveFieldViewport adaptive_field_viewport(const FieldMapDefinition& def,std::int32_t origin,std::uint16_t width,std::uint16_t identity) {
    const int nominal=(int(width)-256)/2;
    AdaptiveFieldViewport result{nominal,0,width};
    // A zero horizontal bound is the unbounded-axis encoding.
    // CA/27EE drives two independent looping planes. CB/BCE0 accelerates
    // the train on BG1 past a stationary platform on BG2. A page crossing
    // is scenery motion in both shots, not a camera hitting a wall. Keep
    // the same framing before the first scroll and through the fade.
    const auto& base = def.layouts[0];
    const auto& rear = def.layouts[1];
    const bool panorama = identity == 259 && base.width == 16 && rear.width == 32;
    const bool departure = identity == 139 && base.resource == 64 && rear.resource == 156 &&
                           base.width == 128 && rear.width == 32;
    if (width > 256 && !def.scroll_bounds[0] && (panorama || departure)) {
        result.looping_panorama=true;
        return result;
    }
    result.scenery=small_map_scenery(def,origin,width,identity);
    if(width<=256)return result;
    if(def.scroll_bounds[0]==0&&!result.scenery){
        // A wrapping camera register is not permission to show a map twice.
        // Keep one logical page; near its ends slide the expanded viewport
        // while keeping the full original picture and actors together.
        const int size=int(def.layouts[0].width)*16;
        if(size<240)return result;
        if(size<int(width)){
            result.left=static_cast<std::uint16_t>((int(width)-size)/2);
            result.right=static_cast<std::uint16_t>(int(result.left)+size);
            return result;
        }
        const int before=mod(origin+8,size);
        const int room=(int(width)-240)/2;
        if(before+240<=size){
            const int start=std::clamp(before-room,0,size-int(width));
            result.anchor=before-8-start;
        }else{
            // The authored 240-pixel viewport itself crosses the seam.
            // Retain that legitimate wrap, smoothly relaxing the slide as
            // the two ends move through it.
            const int after=size-240-before;
            const int signed_before=before>size-room?before-size:before;
            result.anchor=nominal+std::max(0,room-std::abs(after))-std::max(0,room-std::abs(signed_before));
        }
        return result;
    }
    const int world_left=16;
    const int world_right=(result.scenery?result.scenery->end:std::min<int>(def.layouts[0].width,std::max<int>(15,def.scroll_bounds[0])+1))*16;
    const int normalized=mod(origin,65536)>=32768?mod(origin,65536)-65536:mod(origin,65536);
    // Stairs and scripted pans can carry the visible 240 pixels beyond the
    // ordinary walking limit. Keep the authored strip, but extend only toward
    // the interior. Dropping the slide here snaps back to center for the last
    // step of the Opera stairs and the pan across Zozo.
    if (world_right-world_left < 240 || normalized+248 <= world_left || normalized+8 >= world_right) {
        result.scenery.reset();
        return result;
    }
    const int min_x=std::min(8,world_left-normalized);
    const int max_x=std::max(248,world_right-normalized);
    const int extent=max_x-min_x;
    if(extent>=width) result.anchor=-std::clamp(-nominal,min_x,max_x-int(width));
    else {
        result.anchor=(int(width)-extent)/2-min_x;
        result.left=static_cast<std::uint16_t>(min_x+result.anchor);
        result.right=static_cast<std::uint16_t>(max_x+result.anchor);
    }
    return result;
}
AdaptiveFieldViewport FieldLoop::published_field_viewport(std::uint16_t width) const {
    const auto origin=published_origins_[0];
    return adaptive_map_viewport(display_.map(),{origin.x-8,origin.y+1},width,
                                 owned_.state.field.current_map,&published_room_focus_);
}
FieldObjectMask FieldLoop::adaptive_room_exclusions(FieldOverlaySprites& terrain) const {
    // Room selection is independent of output width. Decide on the same
    // snapshot as DrawObjSprites, before the next visit can move an actor.
    FieldObjectMask excluded;
    const auto room = published_field_viewport(256).room;
    if (!room || !room->audited) return excluded;
    const auto base = published_origins_[0];
    for (std::size_t i = 0; i < drawn_.objects.size(); ++i) {
        const auto& actor = drawn_.objects[i];
        if (!actor.membership.visible) continue;
        // C0/5B8B applies jump and shake to the picture, not the actor's
        // position. C0/64F5 takes linked positions from a common master.
        // Project that ground point onto the same plane as the room mask.
        const auto& anchor = field_sprite_anchor(drawn_, actor);
        const auto plane = published_origins_[anchor.scroll_with_background2 ? 1 : 0];
        const int x = mod(int(anchor.x >> 8U) + 8 + base.x - plane.x, room->page_width * 16) / 16;
        const int y = mod(int(anchor.y >> 8U) + 8 + base.y - plane.y, room->page_height * 16) / 16;
        // Sparse masks omit blank cells, including holes under a sprite.
        // Keep uncertain space unless another audited room owns the point.
        if (!room->contains(x,y) ||
            (room->foreign_only && !room->selects(x,y) &&
             find_field_room(drawn_.current_map, {x*16-120,y*16-111}, &display_.map().definition)))
            excluded.set(i);
    }
    // Terrain overlays still belong to individual map cells. Their x and y
    // here precede both the publication margin and viewport displacement.
    for (auto& band : terrain.bands) {
        std::erase_if(band, [&](const auto& piece) {
            const int x = mod(base.x-8+piece.x+int(piece.width)/2,room->page_width*16)/16;
            const int y = mod(base.y+1+piece.y+int(piece.height)/2,room->page_height*16)/16;
            return !room->contains(x,y);
        });
    }
    return excluded;
}
AdaptiveFieldViewport adaptive_map_viewport(const FieldMap& map,FieldOrigin origin,std::uint16_t width,
                                             std::uint16_t identity,const AdaptiveRoomFocus* focus){
    // A composite stage supplies its own scenery outside the map. Its first
    // plane is a moving prop, so a page-edge clamp here cancels its motion.
    if(map.adaptive_castle||map.adaptive_stage)return {(int(width)-256)/2,0,width};
    return adaptive_room_viewport(map.definition,origin,width,identity,focus);
}
AdaptiveFieldViewport adaptive_room_viewport(const FieldMapDefinition& def,FieldOrigin origin,std::uint16_t width,
                                              std::uint16_t identity,const AdaptiveRoomFocus* focus){
    auto viewport=adaptive_field_viewport(def,origin.x,width,identity);
    viewport.room=find_field_room(identity,origin,&def);
    if (!viewport.room) {
        // Put the extra scenery on the opposite side until the pan reveals
        // the convoy. Use actual camera travel, not elapsed time. The same
        // projection drives actors, backgrounds and fractional scroll.
        if (width > 256 && focus && focus->page_start && !focus->follow_origin) {
            const auto& shot = *focus->page_start;
            using Entrance = AdaptiveRoomFocus::PageStart::Entrance;
            const int dx = mod(origin.x - shot.origin.x + 32768, 65536) - 32768;
            if (shot.riders == Entrance::left)
                viewport.anchor = std::min(viewport.anchor, std::max(0, -dx));
            if (shot.riders == Entrance::right)
                viewport.anchor = std::max(viewport.anchor, int(width)-256-std::max(0, dx));
        }
        return viewport;
    }
    const auto& room=*viewport.room;
    if(room.audited&&focus){
        // A staged exit (e.g. CA/A2A2) can move the party out of the
        // room while the camera is independently panning inside it.
        // Keep only an already witnessed room, never acquire a new one
        // from the stale position after the camera leaves that room.
        const auto& player=focus->player_pixels && focus->follow_origin &&
            focus->followed_player && owns_origin(room,*focus->follow_origin)
            ? focus->followed_player : focus->player_pixels;
        if(!player||!room.selects(mod(player->x,room.page_width*16)/16,
                                  mod(player->y,room.page_height*16)/16)){
            viewport.room.reset();
            return viewport;
        }
        // A lock can survive a map load. Hold the arrival's page slide
        // while the camera pans, even when it crosses a storage seam.
        if(!focus->follow_origin){
            if(width>256 && room.frame_x && focus->page_start && owns_origin(room,focus->page_start->origin))
                viewport.anchor=adaptive_field_viewport(def,focus->page_start->origin.x,width,identity).anchor;
            return viewport;
        }
        origin=*focus->follow_origin;
        if(!owns_origin(room,origin))return viewport;
    }
    if(!room.frame_x||(room.audited&&width<=256))return viewport;
    // Unwrap the center, not the left edge. A room at x=0 can have a
    // negative display origin even though its center is on this page.
    const int player_center=mod(origin.x+128,int(def.layouts[0].width)*16);
    const int travel=std::max(0,room.frame_width-int(width));
    const int center=std::clamp(player_center,room.frame_x-travel/2,room.frame_x+travel/2);
    viewport.anchor=(int(width)-256)/2+player_center-center;
    if(room.audited && focus && focus->page_start){
        const auto& start=*focus->page_start;
        const int anchor=adaptive_field_viewport(def,start.origin.x,width,identity).anchor;
        viewport.anchor=std::clamp(viewport.anchor,anchor+start.left,anchor+start.right);
    }
    viewport.left=0;viewport.right=width;viewport.scenery.reset();
    return viewport;
}
AdaptiveLayerAxis adaptive_layer_axis(int anchor, int nominal, std::uint8_t multiplier,
                                      std::uint8_t layer_fraction, int slide_fraction) {
    // C0/7D2A scales camera travel by multiplier/16. C0/2BD0 then
    // adds independent drift. Project just the Adaptive camera correction
    // at that rate, leaving the published drift and event offsets intact.
    // Split only after combining the phases so a slow pan cannot wobble
    // one pixel when the integer camera and backdrop tick separately.
    const int slide = (anchor - nominal) * 256 + slide_fraction;
    const int phase = layer_fraction - floor_div(slide * multiplier, 16);
    return {nominal - floor_div(phase, 256), static_cast<std::uint8_t>(mod(phase, 256))};
}
void refine_field_fade(const std::vector<std::uint8_t>& levels, std::vector<std::uint8_t>& precise,
                       std::uint8_t brightness, bool extra_rows) {
    if(brightness>=240||brightness%16U==0)return;
    precise.resize(levels.size());
    for(std::size_t y=0;y<levels.size();++y){
        const auto level=levels[y];
        precise[y]=static_cast<std::uint8_t>(
            (y<215||extra_rows)&&level==brightness/16U?brightness:unsigned{level}*16U);
    }
}
void extend_adaptive_field_layer(TileLayer& layer,const FieldMap& map,unsigned index,FieldOrigin origin,int anchor,
                        std::uint16_t width,const std::array<std::int16_t,16>* row_scroll,
                        std::optional<AdaptiveFieldViewport> viewport,bool screen_anchored_mosaic,int vertical_anchor,std::uint16_t height) {
    const auto old_columns=layer.columns;
    const auto old_rows=layer.rows;
    const bool mosaic=std::ranges::any_of(layer.lines,[](const auto& line){return line.sample_width>1;});
    std::vector<bool> original_rows(old_rows,true);
    if(row_scroll) {
        // The original field hides rows 0..6 and 215..223. In Adaptive mode
        // use their actual logical map content, not a crop or stretched image.
        original_rows.assign(old_rows,false);
        for(unsigned y=7;y<215;++y) {
            const int sy=layer.lines[y].sample_row.value_or(static_cast<int>(y))+layer.lines[y].offset_y;
            if(sy>=0 && sy/8<old_rows)original_rows[static_cast<unsigned>(sy/8)]=true;
        }
        const auto first=*std::min_element(row_scroll->begin(),row_scroll->end());
        for(unsigned y=0;y<224;++y) if(y<7||y>=215) {
            auto& line=layer.lines[y];
            // Top/bottom strips were never given wave scroll by the canonical renderer.
            line.offset_y=mod(origin.y,8)+(*row_scroll)[(y+9)%16]-first;
            line.enabled=true;
            const auto need=static_cast<std::uint16_t>((int(y)+line.offset_y+8)/8);
            layer.rows=std::max(layer.rows,need);
        }
    }
    const auto extra=static_cast<unsigned>((std::max(0,anchor)+7)/8)+(mosaic?2U:0U);
    const auto right_extra=static_cast<unsigned>((std::max(0,int(width)-256-anchor)+7)/8);
    const auto columns=static_cast<std::uint16_t>(old_columns+extra+right_extra);
    // Reproject the committed field planes for a fixed room camera or
    // a taller view. Keep the retained rows at their real map
    // coordinates and populate previously unpublished top/bottom rows.
    const bool reframed=vertical_anchor!=0||height!=224;
    // A reframed screen-space mosaic can sample up to 15 pixels above the
    // new top edge. Populate those genuine map rows too, rather than wrapping
    // into the old tile ring or dropping a block at the edge.
    const auto top_extra=static_cast<unsigned>((std::max(0,vertical_anchor)+7)/8)+
        (reframed&&mosaic?2U:0U);
    const auto bottom_extra=static_cast<unsigned>((std::max(0,int(height)-224-vertical_anchor)+7)/8);
    layer.rows=static_cast<std::uint16_t>(layer.rows+top_extra+bottom_extra);
    // The SNES 16-metatile ring contains valid pixels only in the 240px
    // visible field. Its discarded overscan can alias the opposite edge
    // whenever the scroll crosses a metatile. A mosaic sampling x=0 from
    // a visible block does not make that discarded column valid.
    // Preserve the published cells that intersect the original visible
    // viewport (including staged edits), and sample real map coordinates
    // for the previously invisible cells and new side columns.
    const auto blank=static_cast<std::uint32_t>(layer.tiles.size());
    layer.tiles.emplace_back();
    std::vector<RasterCell> cells(std::size_t{columns}*layer.rows,{blank,0,1,false,false,true});
    const auto& layout=map.definition.layouts[index];
    const int first_x=floor_div(origin.x,8), first_y=floor_div(origin.y,8);
    // Zero X bound is the original unbounded-axis encoding even if Y is
    // constrained. Treating a Y-only boundary as a sixteen-tile X map chopped
    // the real snowfield at the old viewport in the opening march.
    const bool bounded=map.definition.scroll_bounds[0]!=0;
    const int limit=std::min<int>(layout.width,index==0 && bounded ? std::max<int>(15,map.definition.scroll_bounds[0])+1 : layout.width);
    const bool auto_scroll_x=index>0 && map.parallax.autonomous_speed[(index-1)*2]!=0;
    const bool attached=index==0||(map.parallax.multiplier[(index-1)*2]==16&&!auto_scroll_x&&map.definition.offsets[(index-1)*2]==0);
    const auto sides=viewport?viewport->scenery:std::nullopt;
    // InitScrollClip gives each background its own wrap mask. A page
    // narrower than the view can be a repeating part of a larger map
    // (rain, lighting) or parallax scenery, even with zero X velocity.
    // Only keep the small-room guard for the room and its linked artwork.
    const int view_width=viewport&&!sides?int(viewport->right)-int(viewport->left):int(width);
    const int page_width=int(layout.width)*16;
    // Two far landscapes have blank storage columns. A scripted pan
    // can bring the padding through the old ring as well as either wing.
    // Keep every authored column and reflect only into the padding.
    const bool landscape=width>256 && index==1 && !attached && !auto_scroll_x &&
        layout.width==32 && map.definition.offsets[0]!=0 &&
        (layout.resource==43 || layout.resource==173);
    const int first_art=layout.resource==43?1:5;
    const int last_art=layout.resource==43?30:22;
    const bool narrow=page_width<view_width;
    const bool looping=viewport&&viewport->looping_panorama;
    const bool room_page=!looping && narrow && attached && layout.width>=map.definition.layouts[0].width;
    // A single backdrop can reach a page boundary even in a view narrower
    // than that page. Continue a verified incline, otherwise reflect only
    // narrow stationary scenery. Never change a wrap visible in Classic.
    const bool backdrop=!looping&&index==1&&!auto_scroll_x&&page_width>=240;
    const int page_start=backdrop?floor_div(first_x+1,2*layout.width)*layout.width:0;
    const bool single_page=backdrop&&
        std::int64_t{origin.x}+248<=(std::int64_t{page_start}+layout.width)*16;
    const bool panorama=single_page&&narrow&&map.parallax.multiplier[0]==0;
    const bool crosses_edge=first_x-int(extra)<2*page_start||
        first_x+int(columns)-int(extra)>2*(page_start+layout.width);
    const int run=single_page&&crosses_edge&&width>256&&!attached&&!landscape&&
        !map.parallax.autonomous_speed[1]&&map.parallax.multiplier[0]>0?panorama_run(map):0;
    const int edge=(layout.width+2)/3;
    using Depths=std::array<std::array<std::uint16_t,2>,3>;
    constexpr Depths normal{{{5,8},{4,7},{1,10}}}, overlay{{{4,8},{4,7},{1,5}}};
    const auto& depths=map.composition.background3_below_actors?overlay:normal;
    std::map<unsigned,std::uint32_t> tile_indices;
    std::optional<std::uint32_t> curtain_tile,curtain_palette;
    if(index==0&&sides&&sides->left==-3&&map.adaptive_opera_curtain){
        const auto& art=*map.adaptive_opera_curtain;
        curtain_tile=static_cast<std::uint32_t>(layer.tiles.size());
        curtain_palette=static_cast<std::uint32_t>(layer.palettes.size());
        layer.tiles.insert(layer.tiles.end(),art.tiles.begin(),art.tiles.end());layer.palettes.push_back(art.colors);
    }
    // Independent overlays have their own offset and wrap period. Test
    // visibility using the base layer's published 8px grid. The overlay's
    // own grid still supplies every visible tile, including staged edits.
    const auto* aperture=index==2&&viewport&&viewport->room&&viewport->room->audited&&
        !viewport->room->all_layers?&*viewport->room:nullptr;
    const int base_x=aperture?floor_div(aperture->overlay_aperture.x,8):0;
    const int base_y=aperture?floor_div(aperture->overlay_aperture.y,8):0;
    for(unsigned row=0;row<layer.rows;++row) {
        for(unsigned col=0;col<columns;++col) {
            auto& out=cells[std::size_t{row}*columns+col];
            const int old_col=int(col)-int(extra);
            const int left=old_col*8-mod(origin.x,8);
            const int old_row=int(row)-int(top_extra);
            if(aperture&&!aperture->contains(mod(floor_div(base_x+old_col,2),aperture->page_width),
                                           mod(floor_div(base_y+old_row,2),aperture->page_height)))continue;
            const int tx=first_x+int(col)-int(extra),ty=first_y+old_row;
            int mx=floor_div(tx,2),my=floor_div(ty,2);
            // Test the unreflected map position so a wide view cannot
            // bring a second copy of the staged scene in from the edge.
            const bool backdrop_cell=map.adaptive_stage &&
                !map.adaptive_stage->contains(index,mod(mx,4096),mod(my,4096));
            // Do not retain a foreign room even when a wider camera's edge
            // or an unusual scripted pose intersects it inside the old ring.
            // Active-room cells, including staged edits, still use the
            // exact published ring. Only the Adaptive compositor sees this.
            const auto* room=viewport&&viewport->room&&(index<2||viewport->room->all_layers)?
                &*viewport->room:nullptr;
            const bool foreign_room=room&&!room->contains(mod(mx,layout.width),mod(my,layout.height));
            const int local_x=landscape?mod(mx,layout.width):0;
            const bool continuation=landscape && (local_x<first_art || local_x>last_art);
            if(!backdrop_cell&&!foreign_room&&!continuation&&old_row>=0&&old_row<int(old_rows) &&
               original_rows[static_cast<unsigned>(old_row)] && old_col>=0 && old_col<int(old_columns) &&
               left<248&&left+8>8) {
                out=layer.cells[std::size_t{static_cast<unsigned>(old_row)}*old_columns+static_cast<unsigned>(old_col)];continue;
            }
            bool mirror=false;
            // A centered room can extend the view past the native page.
            // Fill the complete stack of attached planes there. Clipping
            // just BG1 first would expose BG2 through the missing cells.
            const bool audited_void=foreign_room&&room->audited;
            if(map.adaptive_stage){
                // The authored prop can extend past the walkable boundary.
                // Its own spans replace both page clipping and reflection.
                if(backdrop_cell) mx=my=0;
            }else if(audited_void){
                mx=room->empty_x;my=room->empty_y;
            }else if(sides&&attached){
                mx=mod(mx,4096);if(mx>=2048)mx-=4096;
                if(mx<1||mx>=sides->end){
                    const int rule=mx<1?sides->left:sides->right;
                    if(rule==-3){
                        if(curtain_tile&&curtain_palette){
                            const unsigned across=static_cast<unsigned>(mod(tx,4));
                            const bool turn=across>=2U;
                            const int foot=int(map.definition.scroll_bounds[1])*2-1;
                            const int above=foot-mod(ty,int(layout.height)*2);
                            const unsigned band=above>=0&&above<3?3U-static_cast<unsigned>(above):0U;
                            out={*curtain_tile+2U*band+(turn?3U-across:across),*curtain_palette,8,turn,false,true};
                        }
                        continue;
                    }
                    const auto cell=extend_scenery_column(mx,*sides);mx=cell.x;mirror=cell.flip;
                }
            }else if(continuation){
                if(layout.resource==173){
                    // The desert landmark sits just inside the right edge.
                    // Use a full reflection of four columns on the right
                    // and three on the left across the 14-column gap.
                    const int x=local_x>=31?local_x-32:local_x;
                    const auto cell=extend_scenery_column(x-first_art+1,{3,4,last_art-first_art+2});
                    mx=cell.x+first_art-1;
                    mirror=cell.flip;
                }else{
                    mx=local_x<first_art?first_art:last_art;
                    mirror=true;
                }
            // Avoid wraparound into a neighboring room or a second copy of a small map.
            }else if(index==0&&bounded) {
                // The logical camera is a wrapped 16-bit pixel register.
                // Normalize before testing actual map bounds (including -1).
                mx=mod(mx,4096);if(mx>=2048)mx-=4096;
                if(mx<1 || mx>=limit) continue;
            }else if(room_page) continue;
            else if(run||panorama) {
                const int local=mx-page_start;
                if(run&&(local<0||local>=layout.width)){
                    const int steps=local<0?-floor_div(local,run):-1-(local-layout.width)/run;
                    mx+=steps*run;
                    my=std::clamp(mod(my,layout.height)-steps,0,int(layout.height)-1);
                }else if(local<0||local>=layout.width) {
                    // The shared edge rules number scenery columns from one.
                    const auto cell=extend_scenery_column(local+1,{edge,edge,layout.width+1});
                    mx=cell.x-1;mirror=cell.flip;
                }
            }
            mx=mod(mx,layout.width);my=mod(my,layout.height);
            if(room&&!room->audited&&!room->contains(mx,my)){
                mx=room->empty_x;my=room->empty_y;
            }
            if(my>=64) continue;
            // Unrepresented original material is never patched in from guesswork.
            try {
                const auto identity=backdrop_cell?map.adaptive_stage->backdrop[index]:
                    audited_void?room_void_tile(map,index,*room):
                    field_map_tile(map,static_cast<std::uint8_t>(index),static_cast<unsigned>(mx),static_cast<unsigned>(my));
                const auto formation=field_map_metatile(map,static_cast<std::uint8_t>(index),identity);
                auto desc=formation[static_cast<std::size_t>(mod(ty,2)*2+(mod(tx,2)^(mirror?1:0)))];
                desc.flip_x^=mirror;
                if (desc.palette>=layer.palettes.size()) continue;
                if(index==2 && desc.character>=map.background3.size()) continue;
                if(index<2 && (desc.character>=map.characters.size() || !map.characters[desc.character])) continue;
                auto [it,inserted]=tile_indices.try_emplace(desc.character,static_cast<std::uint32_t>(layer.tiles.size()));
                if(inserted) layer.tiles.push_back(index==2?map.background3[desc.character]:*map.characters[desc.character]);
                out={it->second,desc.palette,depths[index][desc.priority?1:0],desc.flip_x,desc.flip_y,true};
            } catch(const std::invalid_argument&) { /* unavailable extension stays transparent */ }
        }
    }
    layer.columns=columns;layer.cells=std::move(cells);
    if(viewport && (viewport->left!=0||viewport->right!=width))layer.clip_operand=true;
    // Per-pixel continued sampling uses canonical-relative x, so its blocks
    // stay on the original screen phase at every width, including negative x.
    // A battle transition is a screen effect: the grid must stay centered
    // on the logical display even when the map camera slides at a boundary.
    // Compensate the source origin so only the sampling grid moves, not the
    // underlying terrain. Ambient/classic mosaics keep their native anchor.
    const int grid_anchor=screen_anchored_mosaic?(int(width)-256)/2:(viewport?viewport->anchor:anchor);
    if(mosaic){layer.adaptive_mode=AdaptiveTileMode::continued;layer.adaptive_margin=grid_anchor;}
    if(vertical_anchor!=0||height!=224){
        const auto old=layer.lines;layer.lines.resize(height);
        for(unsigned y=0;y<height;++y){
            const int logical=int(y)-vertical_anchor;
            auto& line=layer.lines[y];
            line=old[static_cast<unsigned>(std::clamp(logical,0,223))];
            if(logical<0||logical>=224){
                line.enabled=true;line.sample_row.reset();
                const int minimum=row_scroll?*std::min_element(row_scroll->begin(),row_scroll->end()):0;
                line.offset_y=mod(origin.y,8)+(row_scroll?(*row_scroll)[static_cast<unsigned>(mod(logical+9,16))]-minimum:0);
            }
            if(mosaic){
                const int grid_y=screen_anchored_mosaic?(int(height)-224)/2:vertical_anchor;
                // Window strips belong to the display, even when the map
                // camera is clamped. Continue the nearest block phase into
                // overscan instead of restarting at the viewport boundary.
                const int row=int(y)-grid_y;
                const auto& pattern=old[static_cast<unsigned>(std::clamp(row,0,223))];
                line.sample_width=pattern.sample_width;
                const int sample=int(y)-mod(row-pattern.sample_row.value_or(0),line.sample_width);
                line.sample_row=sample-vertical_anchor;
                line.offset_y+=int(top_extra)*8;
            }else line.offset_y+=int(top_extra)*8-(line.sample_row?0:vertical_anchor);
        }
    }
    for(auto& line:layer.lines) {
        line.offset_x+=int(extra)*8+(mosaic?grid_anchor-anchor:-anchor);
        if(line.enabled){
            // The authored field bounds, not the old screen, own the clip.
            line.left=viewport&&!sides?viewport->left:0;
            line.right=viewport&&!sides?viewport->right:width;
        }
    }
}
SpriteLayer adaptive_field_sprite_view(const SpriteLayer& published,const SpriteLayer& canonical,
                                      std::uint16_t width,std::optional<AdaptiveFieldViewport> viewport,bool timer) {
    const int nominal=(int(width)-256)/2;
    const auto view=viewport.value_or(AdaptiveFieldViewport{nominal,0,width});
    auto result=canonical; // retain authored dialogue/ending/flash row state
    result.sprites=published.sprites;
    for(std::size_t i=0;i<result.sprites.size();++i)
        result.sprites[i].x+=(timer&&i==0?nominal:view.anchor)-adaptive_field_sprite_margin;
    if(view.left!=0||view.right!=width)result.clip_operand=true;
    for(auto& line:result.lines) {
        // Only the original viewport clip expands. Authored masks and disabled
        // strips remain exactly as published; an open text-only band still
        // draws world sprites in the widened region.
        if(line.left==8 && line.right==248) {line.left=view.left;line.right=view.right;}
        else {line.left=static_cast<std::uint16_t>(line.left+nominal);line.right=static_cast<std::uint16_t>(line.right+nominal);}
    }
    return result;
}
bool FieldLoop::smooth_parallax(RasterScene& picture) const {
    return smooth_parallax(picture, published_fraction_);
}
bool FieldLoop::can_smooth_parallax(const RasterScene& picture) const {
    return display_.displaying() && dialogue_underlay_ && !published_window_.active && published_mosaic_==1 &&
           !published_flash_.rate && !owned_.ending_bars && !dialogue_backgrounds_ &&
           picture.affine_layers.empty() && !display_.map().adaptive_castle;
}
bool FieldLoop::smooth_parallax(RasterScene& picture, const LayerPhases& phases) const {
    if (!can_smooth_parallax(picture)) return false;
    // C0/7D2A and C0/2BD0 combine camera following and autonomous drift.
    // Use their combined published position, including the viewport correction.
    // Keep the published sprite pieces on the same grid as their plane.
    const auto& map = display_.map();
    LayerPhases applied{};
    bool changed = false;
    unsigned index = 0;
    for (unsigned i = 0; i < phases.size(); ++i) {
        const auto& style = map.composition.backgrounds[i];
        if (!style.visible && !style.operand) continue;
        if (index >= picture.layers.size()) break;
        auto& layer = picture.layers[index++];
        const auto phase = phases[i];
        if ((!phase[0] && !phase[1]) ||
            std::ranges::any_of(layer.cells, [](const auto& cell) { return !cell.available; }))
            continue;
        layer.presentation_x = phase[0];
        layer.presentation_y = phase[1];
        applied[i] = phase;
        changed = true;
    }
    if (picture.objects && (changed || assets_.diagonal)) {
        // The display grid fits three independent boundaries per axis. A
        // wrapping viewport can introduce a fourth when all three planes
        // already move at different rates. Use the closest existing boundary
        // for the leader in that case, keeping the terrain samples intact.
        const auto boundary = [&](unsigned axis, int target) {
            const int a = applied[0][axis], b = applied[1][axis], c = applied[2][axis];
            if (!a || !b || !c || a == b || a == c || b == c) return target;
            int nearest = 0;
            for (int candidate : {a, b, c, 256})
                if (std::abs(candidate - target) < std::abs(nearest - target)) nearest = candidate;
            return nearest;
        };
        for (auto& sprite : picture.objects->sprites) {
            if (!sprite.field_plane) continue;
            const auto plane = sprite.field_plane - 1U;
            const auto phase = applied.at(plane);
            // Screen travel is world travel minus the final camera travel.
            // This cancels on a tracked axis, survives a clamp and reverses
            // at a wrapping margin. The grid samples left/up, so represent
            // a positive fraction as one pixel minus its complement.
            const auto project = [&](unsigned axis, std::int32_t& pixel,
                                     std::uint8_t actor) -> std::uint8_t {
                const int offset = actor - phase[axis];
                if (!offset) return 0;
                if (!sprite.field_stride || !actor) return phase[axis];
                // A missing terrain sample suppresses interpolation for
                // this axis. That is different from a stationary camera.
                if (phase[axis] != phases[plane][axis]) return 0;
                const int cut = boundary(axis, offset > 0 ? 256 - offset : -offset);
                pixel += (offset > 0) - (cut == 256);
                changed = true;
                return static_cast<std::uint8_t>(cut);
            };
            sprite.presentation_x = project(0, sprite.x, sprite.field_fraction_x);
            sprite.presentation_y = project(1, sprite.y, sprite.field_fraction_y);
            sprite.presentation_dx = sprite.presentation_dy = -1;
        }
    }
    picture.field_motion = changed;
    return changed;
}
std::optional<RasterScene> FieldLoop::adaptive_scene(const RasterScene& canonical,std::uint16_t width,
                                                    std::uint16_t height,bool smooth) const {
    if(width<256 || width>512 || width%2 || height<224||height>262||height%2||canonical.width!=256 || canonical.height!=224 ||
       !display_.displaying() || !dialogue_underlay_ ||
       (published_window_.active && (!adaptive_unmasked_field_ || owned_.ending_bars)) ||
       !canonical.affine_layers.empty()) return std::nullopt;
    const bool tall=height!=224;
    if(tall&&width!=256)return {};
    const int margin=(int(width)-256)/2;
    if(canonical.layers.empty() && !canonical.objects &&
       std::ranges::all_of(canonical.intensity,[](auto value){return value==0;})) {
        RasterScene blank;blank.width=width;blank.height=height;blank.intensity.resize(height);return blank;
    }
    auto picture=canonical;
    // Transparent narration on SNES changes the subscreen registers for the
    // full text band. In a wider scene this made the crystal lose its blue
    // blended shell when it scrolled under the caption. Keep the published
    // field/operand composition and overlay only the actual caption glyphs.
    // Authored ending apertures and opaque dialogue windows retain their rules.
    // The opaque wallpaper window likewise owns only its rectangular area;
    // disabling the whole scanline left black strips on both sides of the box.
    const bool reveal_vertical=!owned_.ending_bars && !owned_.dialogue.status().ending_bars;
    const auto backgrounds=dialogue_underlay_->layers.size();
    const bool overlay=canonical.layers.size()>backgrounds;
    if(published_window_.active || (reveal_vertical && overlay)) {
        picture=published_window_.active?*adaptive_unmasked_field_:*dialogue_underlay_;
        // The menu fade dims the publication after the underlay was drawn.
        picture.intensity=canonical.intensity;
        if(overlay) {
            // FieldDialogue has already resolved the visible strips and the
            // first map row below them. Restore only that sampling schedule,
            // leaving the wider field's coverage and color math intact.
            if(published_mosaic_>1) {
                for(std::size_t i=0;i<backgrounds;++i) {
                    auto& lines=picture.layers.at(i).lines;
                    const auto& source=canonical.layers[i].lines;
                    for(std::size_t y=0;y<lines.size();++y) {
                        lines[y].sample_width=source.at(y).sample_width;
                        lines[y].sample_row=source[y].sample_row;
                    }
                }
            }
            picture.layers.insert(picture.layers.end(),canonical.layers.begin()+
                static_cast<std::ptrdiff_t>(backgrounds),canonical.layers.end());
        }
    }
    picture.width=width;
    if(reveal_vertical)for(unsigned row=215;row<224;++row)picture.intensity[row]=picture.intensity[214];
    const auto& map=display_.map();
    const FieldOrigin display_origin{published_origins_[0].x-8,published_origins_[0].y+1};
    auto viewport=published_field_viewport(width);
    // Fixed room framing is a camera policy, not an effect policy. Flashes
    // and mosaics operate on the very same map projection as normal frames.
    const bool centered=viewport.room&&viewport.room->centered()&&reveal_vertical;
    const int origin_y=mod(display_origin.y,int(map.definition.layouts[0].height)*16);
    const int vertical_travel=centered?std::max(0,viewport.room->frame_height-int(height)):0;
    const int room_center_y=centered?std::clamp(origin_y+112,viewport.room->frame_y-vertical_travel/2,
        viewport.room->frame_y+vertical_travel/2):0;
    VerticalFieldView view{centered?int(height)/2-(room_center_y-origin_y):0,0,height};
    const bool staged=map.adaptive_castle&&owned_.state.field.current_map==54&&picture.layers.size()>=2&&
        reveal_vertical&&published_mosaic_==1&&!published_window_.active;
    if(tall&&staged){
        // The wing and the keep scroll independently through a fixed aperture.
        // Clamping either source to the room would move the entire stage.
        view={(int(height)-224)/2,0,height};
    }else if(tall&&!reveal_vertical){
        // Ending captions and their two shaded edges form one fixed frame.
        // Center the aperture without exposing scenery above or below it.
        const int inset=(int(height)-224)/2;
        view={inset,inset+7,inset+215};
    }else if(tall&&!centered){
        const auto bounds=tall_field_view(map.definition,display_origin.y,height);
        if(!bounds)return {};
        view=*bounds;
    }
    const int vertical_anchor=view.anchor;
    if(!centered&&viewport.room&&viewport.room->centered()){
        auto room=viewport.room;viewport=adaptive_field_viewport(map.definition,display_origin.x,width,owned_.state.field.current_map);viewport.room=room;
    }
    std::vector<TileLayer> castle;
    if(staged){
        // HDMA adds shake to each published BG vertically. Rebuilding the
        // planes discards the original row offsets, so carry the translation
        // into both sampling origins before choosing tile rows.
        auto origins=published_origins_;
        for(unsigned i=0;i<2;++i)origins[i].y+=published_scroll_.offsets[i][0];
        castle=compose_adaptive_castle(map,origins,picture.layers[0],picture.layers[1],
                                       viewport.anchor,width,published_castle_phase_,height);
    }
    auto phases=published_fraction_;
    const int vertical_margin=(int(height)-224)/2;
    const bool spatial=smooth && can_smooth_parallax(picture);
    int slide_x=viewport.anchor!=margin, slide_y=vertical_anchor!=vertical_margin;
    if (spatial && published_fraction_[0][0] && width>256) {
        // A held script offset can be nonzero while the view is moving.
        // Conversely a clamp can start exactly at the nominal anchor.
        // Project the next pixel of the same view, without advancing time.
        const auto adjacent=adaptive_map_viewport(map,{display_origin.x+1,display_origin.y},
            width,owned_.state.field.current_map,&published_room_focus_);
        // The two wrap margins can both relax across the same pixel.
        // Larger discontinuities are room changes, never a pan.
        const int delta=adjacent.anchor-viewport.anchor;
        if (delta>=-2 && delta<=1) slide_x=delta;
    }
    if (spatial && published_fraction_[0][1]) {
        if (centered)
            slide_y=origin_y+112 < viewport.room->frame_y-vertical_travel/2 ||
                    origin_y+112 >= viewport.room->frame_y+vertical_travel/2;
        else if (tall && reveal_vertical) {
            const auto adjacent=tall_field_view(map.definition,display_origin.y+1,height);
            slide_y=adjacent && adjacent->anchor==vertical_anchor+1;
        }
    }
    const auto project=[&](unsigned layer,unsigned axis,int anchor,int nominal,int slope) {
        const auto fraction=published_fraction_[layer][axis];
        const auto rate=layer ? map.parallax.multiplier[(layer-1)*2+axis] : std::uint8_t{16};
        return adaptive_layer_axis(anchor,nominal,rate,fraction,slope*published_fraction_[0][axis]);
    };
    std::array<FieldOrigin,3> plane_shift{};
    unsigned next=0;
    for(unsigned i=0;i<3;++i) {
        const auto& style=map.composition.backgrounds[i];
        if(!style.visible && !style.operand && !(dialogue_backgrounds_&&i<2) && !published_window_.active) continue;
        if(next>=picture.layers.size())return std::nullopt;
        if(!castle.empty()&&i<2){++next;continue;}
        auto origin=published_origins_[i];origin.x-=8;
        origin.y+=1+*std::min_element(published_scroll_.offsets[i].begin(),published_scroll_.offsets[i].end());
        const auto horizontal=project(i,0,viewport.anchor,margin,slide_x);
        const auto vertical=project(i,1,vertical_anchor,vertical_margin,slide_y);
        phases[i]={horizontal.fraction,vertical.fraction};
        plane_shift[i]={horizontal.anchor-viewport.anchor,vertical.anchor-vertical_anchor};
        extend_adaptive_field_layer(picture.layers[next++],map,i,origin,horizontal.anchor,width,
                                    reveal_vertical?&published_scroll_.offsets[i]:nullptr,viewport,
                                    (phase_==Phase::stopped&&stopped_==FieldLoopBoundary::battle)||centered||tall,vertical.anchor,height);
    }
    if(!castle.empty()){
        picture.layers.erase(picture.layers.begin(),picture.layers.begin()+2);
        const auto count=static_cast<unsigned>(castle.size());
        picture.layers.insert(picture.layers.begin(),std::make_move_iterator(castle.begin()),std::make_move_iterator(castle.end()));
        next+=count-2;
    }
    const auto map_layer_count=next;
    // Text, menus, and dialogue stay in canonical coordinates. Only map planes extend.
    for(;next<picture.layers.size();++next) {
        auto& lines=picture.layers[next].lines;
        if(tall){
            if(lines.size()!=224)return {};
            const int inset=(int(height)-224)/2;
            std::vector<RasterLine> shifted(height);
            for(auto& line:shifted)line.enabled=false;
            for(unsigned y=0;y<224;++y){
                auto& line=shifted[y+static_cast<unsigned>(inset)];
                line=lines[y];
                if(!line.sample_row)line.offset_y-=inset;
            }
            lines=std::move(shifted);
        }else for(auto& line:lines){
            line.offset_x-=margin;
            line.left=static_cast<std::uint16_t>(line.left+margin);
            line.right=static_cast<std::uint16_t>(line.right+margin);
        }
    }
    for(auto& span:picture.blend_spans) {
        if((span[0]==8&&span[1]==248)||(span[0]==0&&span[1]==256))span={viewport.scenery?std::uint16_t{0}:viewport.left,viewport.scenery?width:viewport.right};
        else {span[0]=static_cast<std::uint16_t>(span[0]+margin);span[1]=static_cast<std::uint16_t>(span[1]+margin);}
    }
    if(picture.objects) {
        if(adaptive_object_publication_)
            picture.objects=adaptive_field_sprite_view(*adaptive_object_publication_,*picture.objects,width,viewport,published_field_timer_);
        else {
            // Retain already available partial sprite pixels even if additional
            // unpublished offscreen graphics could not be resolved.
            auto retained=*picture.objects;
            for(auto& sprite:retained.sprites) sprite.x+=adaptive_field_sprite_margin;
            picture.objects=adaptive_field_sprite_view(retained,*picture.objects,width,viewport,published_field_timer_);
        }
        // A signed correction may cross a whole pixel. Use the same
        // integer carry as the plane before applying its fractional part.
        if (spatial) for (auto& piece : picture.objects->sprites) if (piece.field_plane) {
            const auto shift=plane_shift.at(piece.field_plane-1U);
            piece.x+=shift.x;
            piece.y+=shift.y;
        }
        if(reveal_vertical && adaptive_object_publication_)for(unsigned y=0;y<224;++y)if(y<7||y>=215){
            auto& line=picture.objects->lines[y];line.enabled=true;
            line.left=viewport.left;line.right=viewport.right;
        }
    }
    if(vertical_anchor!=0||tall){
        // The menus and dialogue remain screen anchored. Only map planes and
        // map actors share the camera's vertical shift.
        const auto shift_rows=[&]<class T>(std::vector<T>& rows){
            if(rows.empty())return;
            const auto old=rows;rows.resize(height);
            for(unsigned y=0;y<height;++y)
                rows[y]=old[static_cast<unsigned>(std::clamp(int(y)-vertical_anchor,0,223))];
        };
        if(picture.objects){
            shift_rows(picture.objects->lines);
            for(std::size_t i=0;i<picture.objects->sprites.size();++i)
                picture.objects->sprites[i].y+=published_field_timer_&&i==0?(int(height)-224)/2:vertical_anchor;
        }
        if(height!=224){
            shift_rows(picture.intensity);shift_rows(picture.presentation_intensity);
            shift_rows(picture.blend_rows);shift_rows(picture.blend_spans);
            shift_rows(picture.operand_fallback_rows);shift_rows(picture.color_effect_rows);
            picture.height=height;
            // Keep the published fractional level until after the projection.
            // Rows beyond a short page must stay dark even below level one.
            if(smooth)refine_field_fade(picture.intensity,picture.presentation_intensity,published_brightness_,true);
            for(int y=0;y<height;++y)if(y<view.top||y>=view.bottom){
                const auto row=static_cast<unsigned>(y);
                for(unsigned i=0;i<map_layer_count;++i)picture.layers[i].lines[row].enabled=false;
                if(picture.objects)picture.objects->lines[row].enabled=false;
                picture.intensity[row]=0;
                if(!picture.presentation_intensity.empty())picture.presentation_intensity[row]=0;
            }
        }
    }
    if(published_window_.active){
        // Apply the authored aperture after widening the world planes and
        // before restoring opaque/text UI, just as Classic does.
        std::vector<TileLayer> captions;
        auto first=picture.layers.begin()+static_cast<std::ptrdiff_t>(map_layer_count);
        captions.insert(captions.end(),std::make_move_iterator(first),std::make_move_iterator(picture.layers.end()));
        picture.layers.erase(first,picture.layers.end());
        // The beams sweep the display. Object-bound apertures follow the
        // projected world even when a short map pushes the camera off center.
        published_window_.apply_adaptive(picture,map.definition.window_mode,
            assets_.spotlights?margin:viewport.anchor,
            viewport.scenery?std::uint16_t{0}:viewport.left,viewport.scenery?width:viewport.right,
            assets_.spotlights?(int(height)-224)/2:vertical_anchor);
        picture.layers.insert(picture.layers.end(),std::make_move_iterator(captions.begin()),std::make_move_iterator(captions.end()));
    }
    if(smooth) smooth_parallax(picture,phases);
    return picture;
}

std::optional<RasterScene> FieldLoop::adaptive_tall_scene(const RasterScene& canonical,std::uint16_t height,bool smooth) const {
    if(height<=224)return {};
    return adaptive_scene(canonical,256,height,smooth);
}
} // namespace ff6
