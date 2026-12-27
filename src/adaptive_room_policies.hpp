#pragma once
#include <array>
#include <cstdint>

namespace ff6::detail {
struct AuditedRoomPolicy {
    std::uint16_t identity,layout;
    int width,height,left,top,right,bottom,empty_x,empty_y;
    std::uint16_t exclusion_first,exclusion_count;
    bool foreign_only;
    // The usual mask has one empty metatile at either side. A page
    // boundary or a nearby room can remove either or both margins.
    int left_gutter=1,right_gutter=1;
    // Extended page checks use both base layers and the exact native
    // limits. A separately positioned overlay keeps its own coordinates.
    std::uint16_t secondary_layout=0;
    std::array<std::uint8_t,2> scroll_bounds{};
    bool separate_overlay=false;
};
inline constexpr AuditedRoomPolicy audited_rooms[]{
#include "adaptive_room_policies.inc"
};
} // namespace ff6::detail
