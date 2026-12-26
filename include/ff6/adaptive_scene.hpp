#pragma once
#include "ff6/raster.hpp"
namespace ff6 {
// Separate authored display profiles. No camera or event state belongs here.
enum class AdaptiveScene { battle, battle_tier, menu, title, title_town, opening, terrain_cinematic, cast_cinematic, book, end };
Rgb555 adaptive_title_sky_color(const CanonicalFrame& canonical);
CanonicalFrame expand_finite_title_picture(const CanonicalFrame& canonical,std::uint16_t width);
RasterScene expand_adaptive_scene(const RasterScene&, std::uint16_t width, AdaptiveScene);
// Render finite menu panels over a separately supplied scene.
RasterScene expand_adaptive_menu_overlay(const RasterScene&,std::uint16_t width);
std::optional<RasterScene> expand_adaptive_tall_menu(const RasterScene&,std::uint16_t height);
}
