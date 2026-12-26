#pragma once
#include "ff6/raster.hpp"
namespace ff6 {
// Render affine-owned pixels on a finer spatial grid while keeping tile,
// sprite, mask, palette, timing and color-math ownership at native pixels.
CanonicalFrame render_affine_hd(const RasterScene&,unsigned scale);
}
