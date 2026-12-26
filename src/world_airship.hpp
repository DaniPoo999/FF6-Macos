#pragma once
#include "ff6/world_map.hpp"

namespace ff6 {
void apply_lift_haze(const WorldAssets&, const WorldState&, AffineLayer&, bool absolute = false);
void advance_airship_sprite(const WorldAssets&, WorldVehicle&);
void settle_airship(WorldVehicle&);
void draw_flight_shadow(const WorldAssets&, const WorldState&, const WorldPresentation&, RasterScene&);
} // namespace ff6
