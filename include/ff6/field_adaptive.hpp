#pragma once
#include "ff6/field_map.hpp"

namespace ff6 {
struct FieldObjects;
// Scenery-only extent beyond a small map: >0 reflects that many local
// edge metatiles, 0 repeats the nearest column without reflection, -1 repeats
// column zero, -2 retains up to three map columns, -3 extends the stage curtain.
// This never changes the collision map or actor clip.
struct AdaptiveScenerySides {
    int left=0,right=0,end=16;
    bool operator==(const AdaptiveScenerySides&) const = default;
};
// Authored shared-layout interiors can sit next to unrelated rooms in
// storage. Adaptive artwork uses this presentation-only ownership rectangle;
// Classic/CRT, the camera, collision and event coordinates stay intact.
struct AdaptiveFieldRoom {
    int left=0,top=0,right=0,bottom=0; // metatiles, half-open
    int empty_x=0,empty_y=0;         // genuine empty cell on the same layout
    int frame_x=0,frame_y=0;         // source pixel center, zero for an unconstrained axis
    int frame_width=0,frame_height=0; // scroll only if room exceeds the view
    bool all_layers=false;           // verified shared BG3 artwork, if present
    bool audited=false;              // automatically audited room: guard against roaming script camera
    int page_width=0,page_height=0;  // expected source layout dimensions, metatiles
    std::uint16_t layout=0;          // expected primary layout identity
    std::uint16_t exclusion_first=0,exclusion_count=0; // exact foreign occupied spans in interleaved bounds
    bool foreign_only=false;         // complex geometry: suppress proven foreign spans only
    // Separate overlays can wrap more often than the room. Keep their
    // aperture in the current base plane, even during a detached pan.
    FieldOrigin overlay_aperture{};
    bool centered() const {return frame_x!=0&&frame_y!=0;}
    bool contains(int x,int y) const;
    bool selects(int x,int y) const{return x>=left&&x<right&&y>=top&&y<bottom&&contains(x,y);}
    bool operator==(const AdaptiveFieldRoom&) const = default;
};
std::optional<AdaptiveFieldRoom> adaptive_field_room(std::uint16_t identity,FieldOrigin display_origin);
// Both positions belong to the published picture. During an independent
// pan, keep the correction from the last player-following origin.
struct AdaptiveRoomFocus {
    std::optional<FieldOrigin> player_pixels;
    std::optional<FieldOrigin> follow_origin;
    // A shot that starts detached has page framing, which depends on
    // the output width. Keep its origin and the range of corrections
    // reachable by subsequent player travel, independent of render calls.
    struct PageStart {
        FieldOrigin origin;
        int left=0, right=0;
        enum class Entrance { none, left, right };
        Entrance riders=Entrance::none;
        void observe_riders(const FieldObjects& field, unsigned leader);
    };
    std::optional<PageStart> page_start{};
    // A menu/battle may rebuild the same shot with a fresh scroll history.
    // Compare against the actual first publication, including any startup pan.
    std::optional<FieldOrigin> resume_at{};
    // Keep the room witness paired with its last player-following origin.
    // A detached script can send the actor through the edge of the map.
    std::optional<FieldOrigin> followed_player{};
    void publish(const FieldMapDefinition& definition, std::uint16_t identity,
                 FieldOrigin origin, int dx, bool coupled, bool black);
};
struct AdaptiveFieldViewport {
    int anchor=0; // original screen x=0 on the expanded framebuffer
    std::uint16_t left=0,right=256; // real walkable/world sprite aperture
    std::optional<AdaptiveScenerySides> scenery{};
    std::optional<AdaptiveFieldRoom> room{};
    bool looping_panorama=false; // authored scrolling planes, never repeat the actors
    bool operator==(const AdaptiveFieldViewport&) const = default;
};
// Compute a presentation-only camera slide against actual BG1 horizontal extent.
// Origin includes the field's -8 display offset; no simulation state changes.
AdaptiveFieldViewport adaptive_field_viewport(const FieldMapDefinition& definition,
                                               std::int32_t display_origin_x,
                                               std::uint16_t width,
                                               std::uint16_t map_identity=65535);
AdaptiveFieldViewport adaptive_map_viewport(const FieldMap& map,FieldOrigin display_origin,
                                             std::uint16_t width,std::uint16_t identity,
                                             const AdaptiveRoomFocus* focus=nullptr);
AdaptiveFieldViewport adaptive_room_viewport(const FieldMapDefinition& definition,FieldOrigin display_origin,
                                               std::uint16_t width,std::uint16_t identity,
                                               const AdaptiveRoomFocus* focus=nullptr);
struct AdaptiveLayerAxis {
    int anchor;
    std::uint8_t fraction;
};
// The signed slide is the viewport correction within this camera pixel.
// Both quantities use units of 1/256 px from the published tile origin.
AdaptiveLayerAxis adaptive_layer_axis(int anchor, int nominal, std::uint8_t multiplier,
                                      std::uint8_t layer_fraction, int slide_fraction);
// Only refine rows at the field's current level. Keep authored dark rows.
void refine_field_fade(const std::vector<std::uint8_t>& levels, std::vector<std::uint8_t>& precise,
                       std::uint8_t brightness, bool extra_rows);
// Widen a published 256px field plane using genuine world-coordinate tiles
// outside the 240px region owned by the original retained tile ring.
void extend_adaptive_field_layer(TileLayer& layer, const FieldMap& map, unsigned index,
                                 FieldOrigin origin, int anchor, std::uint16_t width,
                                 const std::array<std::int16_t,16>* row_scroll=nullptr,
                                 std::optional<AdaptiveFieldViewport> viewport=std::nullopt,
                                 bool screen_anchored_mosaic=false,int vertical_anchor=0,std::uint16_t height=224);
// Purely decorative reconstruction of the castle's scripted movement.
enum class AdaptiveCastlePhase { left_wing, right_wing, sinking };
std::vector<TileLayer> compose_adaptive_castle(const FieldMap& map,
    const std::array<FieldOrigin,3>& origins, const TileLayer& moving,
    const TileLayer& still, int anchor, std::uint16_t width, AdaptiveCastlePhase phase,
    std::uint16_t height=224);
// Largest supported expanded sprite publication. Retain the publication at the
// same origin, then crop/translate it without re-reading later simulation state.
inline constexpr int adaptive_field_sprite_margin = 264;
SpriteLayer adaptive_field_sprite_view(const SpriteLayer& published,
                                       const SpriteLayer& canonical,
                                       std::uint16_t width,
                                       std::optional<AdaptiveFieldViewport> viewport=std::nullopt,
                                       bool timer=false);
} // namespace ff6
