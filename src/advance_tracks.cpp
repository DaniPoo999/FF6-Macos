#include "ff6/advance_tracks.hpp"
#include <stdexcept>

namespace ff6 {
AdvanceTrack advance_track(std::uint16_t identity) {
    // US Advance 160B0C references title strings, with gaps for excluded
    // effects. Most title indices relative to the language bank's origin
    // match SONG in sound/song_script.inc. The playlist itself stays in
    // the extracted catalog. No GBA sequence or sound driver is loaded.
    constexpr unsigned origin = 0x9d3;
    if (identity <= origin || identity > 0xa34)
        throw std::invalid_argument("Invalid Advance music identity");
    const auto index = static_cast<std::uint8_t>(identity - origin);
    switch (index) {
    // The title bank rotates three entries and moves two into the slots
    // freed by splitting the multi-section final battle score.
    case 27: return {29};
    case 28:
    case 29: return {static_cast<std::uint8_t>(index - 1)};
    case 59: return {52};
    case 60: return {54};
    // The native train score waits for the event to start the melody.
    case 32: return {index, 0, true};
    // The first three movements share a native sequence. The descent and
    // the final movement are independent songs in reverse numerical order.
    case 88:
    case 89:
    case 90: return {59, static_cast<std::uint8_t>(index - 88)};
    case 91: return {82};
    case 96: return {80};
    // Separate short fanfare. The standard victory theme has its own entry.
    case 97: return {37};
    default:
        if (index == 30 || index == 37 || index == 44 || index == 52 || index == 54 ||
            index == 57 || index == 58 || index == 63 || index == 64 ||
            (index >= 72 && index <= 74) || (index >= 80 && index <= 82) || index >= 85)
            throw std::invalid_argument("Unlisted Advance music identity");
        return {index};
    }
}
} // namespace ff6
