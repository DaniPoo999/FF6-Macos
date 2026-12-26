#pragma once
#include "ff6/raster.hpp"
namespace ff6 {
// Presentation-only supersampled affine world terrain. All non-terrain
// planes retain their native logical pixels and original composition order.
// terrain_layers is one for walking/flying and two for the chocobo split.
// Unsupported authored effects return nullopt for the original renderer.
std::optional<CanonicalFrame> render_world_hd(const RasterScene&,unsigned scale,unsigned terrain_layers);
}
