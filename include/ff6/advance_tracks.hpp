#pragma once
#include <cstdint>

namespace ff6 {
struct AdvanceTrack {
    std::uint8_t song;
    std::uint8_t movement = 0; // Zero-based native conditional section.
    bool cue = false;          // Release the intro loop before listening.
};

// Accepts the validated Advance catalog identity, not its display row.
AdvanceTrack advance_track(std::uint16_t identity);
} // namespace ff6
