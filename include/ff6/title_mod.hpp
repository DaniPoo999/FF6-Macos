#pragma once
#include "ff6/title.hpp"
#include <optional>

namespace ff6 {
// Version-specific presentation data stays separate from the vanilla assets.
// All values are read from the validated optional resource, never fallbacks.
struct TitleArtwork {
    CutscenePalette initial, illustration;
    unsigned height = 0, reveal_rows = 0, fade_period = 0;
    unsigned band_end = 0, underline_start = 0, underline_rows = 0;
    std::array<unsigned, 2> sprite_palettes{};
    std::array<RasterCell, 32> underline{};
};
std::optional<TitleArtwork> apply_optional_title_art(const ContentPack& pack, TitleAssets& assets);
} // namespace ff6
