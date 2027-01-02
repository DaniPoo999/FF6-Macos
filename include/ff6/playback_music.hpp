#pragma once
#include "ff6/optional_mods.hpp"
#include "ff6/pixel_music.hpp"
#include <optional>

namespace ff6 {
// Choose the clock and its captions together, before loading any field.
// Keep the verified installation intact for diagnostics. A failed track with
// a working index still has recorded cue times and stays on that clock.
struct PlaybackMusic {
    std::shared_ptr<const StreamedMusicSource> source;
    std::optional<ContentPack> native_captions;

    PlaybackMusic(const ContentPack& installed, const std::filesystem::path& directory,
                  const MusicWarning& warning) {
        try {
            source = load_pixel_music_source(directory, warning);
            if (!source && !pixel_opera(installed).empty())
                warning("Missing Pixel Remaster music index");
        } catch (const std::runtime_error& error) {
            warning(error.what());
        }
        if (!source && !pixel_opera(installed).empty()) {
            native_captions.emplace(installed);
            std::erase_if(native_captions->resources, [](const Resource& r) {
                return r.id == pixel_opera_resource;
            });
        }
    }
};
} // namespace ff6
