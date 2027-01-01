#pragma once
#include "ff6/advance.hpp"
#include "ff6/optional_mods.hpp"
#include "ff6/pixel_dash.hpp"
#include "ff6/pixel_text.hpp"
#include "game_presenter.hpp"
#include "ps1_movies.hpp"
#include <sstream>

namespace presentation {
// Called only for an opted-in report. Record installed choices rather than
// source filenames or the paths of external media and user preferences.
inline std::string game_diagnostics(const ff6::ContentPack& pack, const std::filesystem::path& resources,
                                    const Settings& settings, const Status& status) {
    std::ostringstream out;
    out << "options=";
    bool any = false;
    const auto option = [&](bool enabled, const char* label) {
        if (!enabled) return;
        if (any) out << ',';
        out << label;
        any = true;
    };
    option(ff6::has_japanese_title_mod(pack), "jp_title");
    option(ff6::has_japanese_restoration_mod(pack), "jp_art");
    option(!ff6::pixel_opera(pack).empty(), "pr_music");
    option(ff6::has_pixel_text(pack), "pr_text");
    option(bool(ff6::load_pixel_dash(pack)), "dash");
    option(ff6::has_pixel_diagonal(pack), "diagonal");
    option(ff6::has_advance_feature(pack, ff6::AdvanceFeature::adventures), "gba_adventures");
    option(ff6::has_advance_feature(pack, ff6::AdvanceFeature::bestiary), "gba_bestiary");
    option(ff6::has_advance_feature(pack, ff6::AdvanceFeature::music_player), "gba_music_player");
    const auto movies = resources / ff6::movie_directory;
    std::error_code error;
    option(std::filesystem::is_regular_file(movies / ff6::opening_movie, error), "ps1_opening");
    option(std::filesystem::is_regular_file(movies / ff6::ending_movie, error), "ps1_ending");
    if (!any) out << "none";
    out << "\nlayout=" << (settings.adaptive ? "adaptive" : settings.aspect_4_3 ? "4:3" : "8:7")
        << " smoothness=" << settings.improved_smoothness << " world_resolution=" << settings.world_resolution
        << " menu_blur=" << settings.blurred_menu << " metal=" << status.metal
        << "\ncrt_requested=" << name(settings.mode()) << " crt_effective=" << name(status.effective)
        << " curvature=" << settings.curvature << " curvature_strength=" << settings.curvature_strength
        << " sharpness=" << settings.sharpness << " scanlines=" << settings.scanlines
        << " phosphor_size=" << settings.phosphor_size << " phosphor_strength=" << settings.phosphor_strength
        << " glow=" << settings.glow << " brightness=" << settings.brightness << '\n';
    return out.str();
}
} // namespace presentation
