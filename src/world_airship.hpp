#pragma once
#include "ff6/world_map.hpp"
#include "world_splash.hpp"

namespace ff6 {
// A negative bank uses the one's-complement magnitude in MoveVehicle.
inline int banked_ground_rows(int lean, int base = FF6_ROM_VALUE_WORLD_VEHICLE_GROUND_ORIGIN_0) {
    return base + (lean < 0 ? -lean - 1 : lean) / 2;
}
void apply_lift_haze(const WorldAssets&, const WorldState&, AffineLayer&, bool absolute = false);
void advance_airship_sprite(const WorldAssets&, WorldVehicle&);
void settle_airship(WorldVehicle&);
void draw_flight_shadow(const WorldAssets&, const WorldState&, const WorldPresentation&, RasterScene&);
} // namespace ff6
