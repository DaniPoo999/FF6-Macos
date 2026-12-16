#pragma once
#include "ff6/mixer.hpp"
#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>

namespace ff6 {
// Recording keys outside the native song namespace. Only the decoder sees
// these. The sequencer keeps playing one conditional score across the tiers.
inline constexpr std::array<std::uint8_t, 2> tower_continuations{0x80, 0x81};

// Only reduce the recorded bed when adding it would approach full scale.
// Use the tighter channel's gain on both channels to keep the stereo image.
// The knee is continuous with ordinary addition and asymptotic to the room
// left by the native bus. A silent recording leaves even full-scale SFX intact.
inline StereoFrame mix_recording(StereoFrame effects, StereoFrame music) {
    constexpr int unity = 65536;
    int gain = unity;
    for (unsigned c = 0; c < 2; ++c) {
        const int magnitude = music[c] < 0 ? -int(music[c]) : music[c];
        const int room = music[c] < 0 ? 32768 + effects[c] : 32767 - effects[c];
        const int knee = std::min(room / 2, 2048);
        const int over = magnitude - (room - knee);
        if (over <= 0) continue;
        const int allowed = room - knee + over * knee / (over + knee);
        gain = std::min(gain, static_cast<int>(std::int64_t{allowed} * unity / magnitude));
    }
    for (unsigned c = 0; c < 2; ++c)
        effects[c] = static_cast<std::int16_t>(effects[c] + int(music[c]) * gain / unity);
    return effects;
}

struct StreamedMusicInfo {
    std::uint32_t sample_rate = 0;
    std::uint64_t frame_count = 0;
    // Both endpoints are source PCM frame positions; end is exclusive.
    std::optional<std::array<std::uint64_t, 2>> loop;
};

// One independently seekable decoder. Its immutable source must outlive it.
// The playback owner caches short PCM blocks, not the complete soundtrack.
// Read must fill the requested range up to the declared finite end and return
// the count written. Decoder/IO errors must throw; they are never hidden silence.
class StreamedMusicStream {
  public:
    virtual ~StreamedMusicStream() = default;
    virtual StreamedMusicInfo info() const = 0;
    virtual std::size_t read(std::uint64_t first, std::span<StereoFrame> output) = 0;
};

class StreamedMusicSource {
  public:
    virtual ~StreamedMusicSource() = default;
    // Recording-mastering balance, applied only to the replacement bed, before
    // adding untouched native effects. 256 = unity; independent of game fades.
    virtual std::uint16_t mix_gain_q8(std::uint8_t /*song*/) const { return 256; }
    // A speculative, ordinary cue. Never schedule sound or change playback
    // state here. Only open() can commit a stream or report a bad recording.
    virtual void prepare(std::uint8_t /*song*/) const {}
    // Called only for a committed open/read failure. A gameplay source can
    // report the error and keep the verified timeline while the sequencer
    // supplies the audio. Other callers propagate the original exception.
    virtual std::optional<StreamedMusicInfo> recover(std::uint8_t, bool, std::string_view) const {
        return std::nullopt;
    }
    // An absent mapping deliberately retains the original synthesized song.
    // Alternate entries must be explicit; do not silently substitute a normal
    // opening when the supplied source cannot represent that event segment.
    virtual std::unique_ptr<StreamedMusicStream> open(std::uint8_t song,
                                                    bool alternate) const = 0;
};
} // namespace ff6
