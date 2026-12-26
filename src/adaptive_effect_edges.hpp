#pragma once
#include "ff6/raster.hpp"

namespace ff6 {
// Fill clipped contours on the private wide scene copy, before relocation.
void extend_effect_edges(TileLayer& layer, int margin);
} // namespace ff6
