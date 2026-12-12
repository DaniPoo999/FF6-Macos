#pragma once
#include "ff6/mixer.hpp"
#include <memory>
#include <optional>

namespace ff6 {
// Recording keys outside the native song namespace. Only the decoder sees
// these. The sequencer keeps playing one conditional score across the tiers.
inline constexpr std::array<std::uint8_t, 2> tower_continuations{0x80, 0x81};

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
    virtual std::uint16_t mix_gain_q8() const { return 256; }
    // An absent mapping deliberately retains the original synthesized song.
    // Alternate entries must be explicit; do not silently substitute a normal
    // opening when the supplied source cannot represent that event segment.
    virtual std::unique_ptr<StreamedMusicStream> open(std::uint8_t song,
                                                    bool alternate) const = 0;
};
} // namespace ff6
