#include "ff6/field_adaptive.hpp"
#include <algorithm>
#include <array>

namespace ff6 {
namespace {
// These coordinates distinguish the actual architectural pieces in the
// user's two decoded maps. The castle stays in five composited planes; no
// new pixels, palette approximation, simulation edits or event overrides.
struct Rect {
    int x0,x1,y0,y1;
    bool contains(int x,int y)const{return x>=x0&&x<=x1&&y>=y0&&y<=y1;}
};
constexpr Rect keep{20,36,0,42},roof{20,36,0,13};
constexpr Rect northeast{37,63,0,13}, joinedWall{20,36,16,30};
constexpr Rect westStairs{20,26,17,30}, westBase{20,29,21,30};
constexpr Rect connector{32,35,21,26}, foundation{20,35,27,30};
constexpr int westTravel=4;
constexpr std::array<Rect,4> remote{{{14,18,8,12},{4,8,18,22},{42,46,8,12},{52,56,18,22}}};
constexpr std::array<Rect,2> wings{{{9,15,14,30},{37,43,14,30}}};
constexpr std::array<Rect,2> walls{{{16,19,20,25},{33,36,20,25}}};
constexpr std::array<Rect,2> corners{{{20,23,20,25},{33,36,20,25}}};
constexpr std::uint8_t sand=0xd9;
using Pair=std::array<std::uint8_t,2>;
int mod(int x,int n){const int r=x%n;return r<0?r+n:r;}
int signed_pixel(int v){const int n=mod(v,65536);return n<32768?n:n-65536;}
std::uint8_t tile_at(const Bytes& data,int x,int y){
    if(x<0||x>=64||y<0||y>=64)return 0;
    const auto at=static_cast<std::size_t>(y*64+x);return at<data.size()?data[at]:0;
}
bool shadow(std::uint8_t t){
    constexpr std::array<std::uint8_t,7> codes{0x59,0x5a,0x5b,0x6a,0x6b,0xdf,0xff};
    return std::ranges::find(codes,t)!=codes.end();
}
bool sand_mark(std::uint8_t t){
    constexpr std::array<std::uint8_t,12> codes{sand,0xda,0xdb,0xdd,0xde,0xea,0xeb,0xec,0xed,0xee,0xfc,0xfd};
    return shadow(t)||std::ranges::find(codes,t)!=codes.end();
}
Pair ground(const AdaptiveCastleScenery& art,int x,int y){
    if(x<0||x>=64||y<0||y>=64)return {sand,0};
    Pair pair{tile_at(art.everyday[0],x,y),tile_at(art.everyday[1],x,y)};
    if(std::ranges::any_of(remote,[&](const Rect& r){return r.contains(x,y);}))return pair;
    if(roof.contains(x,y))return {tile_at(art.dive[0],x,y),tile_at(art.dive[1],x,y)};
    if(y<31&&!keep.contains(x,y)){
        const auto tile=tile_at(art.dive[1],x,y);
        return {tile==1?sand:tile,0};
    }
    if(y<=35&&x>=20&&x<=41&&shadow(pair[0]))pair[0]=sand;
    return pair;
}
std::uint8_t wing(const AdaptiveCastleScenery& art,unsigned side,int offset,int x,int y,bool wall){
    x-=offset;
    return wings[side].contains(x,y)||(wall&&walls[side].contains(x,y))?tile_at(art.dive[0],x,y):0;
}
using Quad=std::optional<MapQuadrant>;
Quad quadrant(const FieldMap& map,unsigned layer,std::uint8_t id,unsigned q){
    if(id==0)return {};
    const auto desc=field_map_metatile(map,static_cast<std::uint8_t>(layer),id)[q];
    if(desc.character>=map.characters.size()||!map.characters[desc.character])return {};
    const auto& pixels=*map.characters[desc.character];
    if(std::ranges::all_of(pixels,[](auto px){return px==0;}))return {};
    return desc;
}
using PairQuads=std::array<Quad,2>; // front to back
PairQuads pair_quads(const FieldMap& map,Pair p,unsigned q){
    auto a=quadrant(map,0,p[0],q),b=quadrant(map,1,p[1],q);
    if(!a||(b&&b->priority&&!a->priority))std::swap(a,b);
    return {a,b};
}
enum class Plane { moving, still, east };
struct CastleQuads { std::array<Quad,3> list{}; bool high=false; };

// CA/625D locks the roof before CA/6266 fills in the connector. CA/652B
// clears the lower storey once it is below the view. Read only the edits
// committed for this picture, not the event runner's next map.
struct CastleStage {
    AdaptiveCastlePhase phase;
    bool connector_ready, lower_cleared;

    bool locked() const { return phase==AdaptiveCastlePhase::sinking; }

    int source_x(int x,int y) const {
        // Keep the west stairs, foundation and unfinished join in their
        // installed position. The last row of the connector edit clears
        // a floor tile over BG2, exposing sand through the two-pixel
        // offset in the wider view. The west floor extends beneath it.
        const bool west=westStairs.contains(x,y)||westBase.contains(x,y)||
            foundation.contains(x,y)||(!connector_ready&&connector.contains(x,y));
        return west?x-westTravel:x;
    }
};

CastleQuads samples(const FieldMap& map,const CastleStage& stage,Plane plane,int x,int y,unsigned q){
    const auto& art=*map.adaptive_castle;
    const auto phase=stage.phase;
    CastleQuads out{};
    const bool moving=plane==Plane::moving;
    // The northeast lookout straddles the layers. Its base and shadow
    // retain BG1's horizontal registration, but stay with the surrounding
    // desert when the keep descends. BG2 owns its parapet.
    if(stage.locked()&&northeast.contains(x,y)){
        if(!moving){
            const unsigned layer=plane==Plane::east?0U:1U;
            out.list[0]=quadrant(map,layer,tile_at(art.dive[layer],x,y),q);
            out.high=out.list[0]&&out.list[0]->priority;
        }
        return out;
    }
    if(plane==Plane::east)return out;
    // The locked roof pans two pixels out of register with BG2. Preserve
    // each plane's scroll and tile priority all the way through descent.
    if(stage.locked()&&keep.contains(x,y)&&y<=joinedWall.y1){
        if(moving){
            const auto sx=static_cast<unsigned>(stage.source_x(x,y));
            const auto id=field_map_tile(map,0,sx,static_cast<unsigned>(y));
            out.list[0]=quadrant(map,0,id,q);
        }else{
            // The first row of the wing still has patterned sand behind it.
            const bool exposed=stage.lower_cleared&&y>wings[0].y0;
            out.list[0]=quadrant(map,1,exposed?sand:tile_at(art.dive[1],x,y),q);
        }
        out.high=out.list[0]&&out.list[0]->priority;
        return out;
    }
    if(moving){
        if(phase!=AdaptiveCastlePhase::sinking){
            out.list[0]=quadrant(map,0,wing(art,phase==AdaptiveCastlePhase::right_wing?1U:0U,0,x,y,true),q);
        }else{
            auto id=wing(art,0,westTravel,x,y,false);
            if(!id)id=wing(art,1,0,x,y,false);
            if(id||!keep.contains(x,y))out.list[0]=quadrant(map,0,id,q);
            else{
                auto p=ground(art,x,y);
                for(auto& t:p)if(sand_mark(t))t=0;
                const auto pair=pair_quads(map,p,q);out.list[0]=pair[0];out.list[1]=pair[1];
            }
        }
        out.high=out.list[0]&&out.list[0]->priority;
    }else{
        auto p=ground(art,x,y);
        if(phase==AdaptiveCastlePhase::right_wing&&joinedWall.contains(x,y)){
            // At the west lock BG1 is four tiles left of BG2. Pin the
            // committed wall there while the other wing moves.
            const auto sx=static_cast<unsigned>(x-westTravel);
            p={field_map_tile(map,0,sx,static_cast<unsigned>(y)),tile_at(art.dive[1],x,y)};
        }else if(stage.locked()&&keep.contains(x,y)){
            p={sand,0};
        }
        const auto pair=pair_quads(map,p,q);
        if(phase==AdaptiveCastlePhase::sinking){out.list[0]=pair[0];out.list[1]=pair[1];}
        else {
            const bool right=phase==AdaptiveCastlePhase::right_wing;
            out.list[0]=quadrant(map,0,wing(art,right?0U:1U,westTravel,x,y,!right),q);
            out.list[1]=pair[0];out.list[2]=pair[1];
        }
        for(const auto& part:out.list)if(part){out.high=part->priority;break;}
        if(phase!=AdaptiveCastlePhase::sinking&&std::ranges::any_of(corners,[&](const Rect& r){return r.contains(x,y);}))out.high=true;
    }
    return out;
}
// Exact indexed compositing: front and under share a depth and rely on
// transparent pixels rather than quantizing two source palettes into one.
std::vector<TileLayer> make_planes(const FieldMap& map, const TileLayer& original, FieldOrigin logical,
                                   int anchor,std::uint16_t width,const CastleStage& stage,Plane plane,
                                   std::uint16_t height){
    const int origin_x=signed_pixel(logical.x)-8-anchor,origin_y=signed_pixel(logical.y)+1-(int(height)-224)/2;
    const int local_x=mod(origin_x,8),local_y=mod(origin_y,8);
    const int x0=(origin_x-local_x)/8,y0=(origin_y-local_y)/8;
    const unsigned count=plane==Plane::east?1U:
        plane==Plane::still&&!stage.locked()?3U:2U;
    std::vector<TileLayer> planes(count);
    std::vector<std::array<std::optional<std::uint32_t>,1024>> indices(count);
    for(auto& dest:planes){
        dest.columns=static_cast<std::uint16_t>((int(width)+local_x+7)/8);
        dest.rows=static_cast<std::uint16_t>((height+local_y+7)/8);
        dest.tiles.emplace_back();dest.cells.reserve(std::size_t{dest.columns}*dest.rows);
        dest.palettes=original.palettes;dest.lines.assign(height,original.lines[7]);
        for(auto& row:dest.lines){row.enabled=true;row.offset_x=local_x;row.offset_y=local_y;row.left=0;row.right=width;}
        dest.visible=original.visible;dest.operand=original.operand;dest.mix=original.mix;
        dest.wrap_x=dest.wrap_y=false;
    }
    for(unsigned y=0;y<planes[0].rows;++y)for(unsigned x=0;x<planes[0].columns;++x){
        const int tx=x0+int(x),ty=y0+int(y);
        const int qx=mod(tx,2),qy=mod(ty,2);
        const int mx=(tx-qx)/2,my=(ty-qy)/2;
        const auto q=samples(map,stage,plane,mx,my,static_cast<unsigned>(qy*2+qx));
        const auto depth=static_cast<std::uint16_t>(plane!=Plane::still?(q.high?8:5):(q.high?7:4));
        for(unsigned i=0;i<count;++i){
            auto& dest=planes[i];
            if(!q.list[i]){dest.cells.push_back({0,0,depth,false,false,true});continue;}
            const auto part=*q.list[i];
            auto& index=indices[i][part.character];
            if(!index){index=static_cast<std::uint32_t>(dest.tiles.size());dest.tiles.push_back(*map.characters[part.character]);}
            dest.cells.push_back({*index,part.palette,depth,part.flip_x,part.flip_y,true});
        }
    }
    return planes;
}
}
std::vector<TileLayer> compose_adaptive_castle(const FieldMap& map,const std::array<FieldOrigin,3>& origins,
    const TileLayer& moving,const TileLayer& still,int anchor,std::uint16_t width,AdaptiveCastlePhase phase,
    std::uint16_t height){
    if(height<224||height>262||height%2||!map.adaptive_castle||moving.lines.size()!=224||still.lines.size()!=224)return {};
    const auto& edits=map.tile_edits[0];
    const auto lower=edits.find(19*256+21);
    const CastleStage stage{phase,edits.contains(21*256+32),lower!=edits.end()&&lower->second==0};
    auto result=make_planes(map,moving,origins[0],anchor,width,stage,Plane::moving,height);
    auto stationary=make_planes(map,still,origins[1],anchor,width,stage,Plane::still,height);
    result.insert(result.end(),std::make_move_iterator(stationary.begin()),std::make_move_iterator(stationary.end()));
    if(stage.locked()){
        auto east=make_planes(map,moving,{origins[0].x,origins[1].y},anchor,width,stage,Plane::east,height);
        result.push_back(std::move(east.front()));
    }
    return result;
}
} // namespace ff6
