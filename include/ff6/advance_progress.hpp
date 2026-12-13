#pragma once
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ff6 {
// Schema 11 keeps Advance-only IDs out of the SNES roster and Veldt tables.
// The four Esper and three spell indices are local to the Advance catalog.
struct AdvanceProgress {
    bool auction_unlocked = false, excalipoor_purchased = false, gilgamesh_defeated = false;
    bool requires_adventures = false;
    bool game_cleared = false, den_cleared = false, shrine_cleared = false;
    std::bitset<8> den_dragons;
    // Event bits 09..5C, 5E..5F and 68..6F. The defeat, clear and
    // magicite bits have separate owners, as do the other adventures.
    std::bitset<94> den_switches;
    static constexpr unsigned den_flag(unsigned index) {
        return index < 84 ? index + 9 : index < 86 ? 0x5e + index - 84 : 0x68 + index - 86;
    }
    std::bitset<4> espers_owned;
    // Equipment follows roster slots. Magic follows character properties,
    // just like the two native owners, even if an actor changes slots.
    std::array<std::optional<std::uint8_t>, 16> equipped_espers{};
    std::array<std::array<std::uint8_t, 3>, 12> magic{};

    // Capacity for stable catalog IDs. Opening an entry and defeating its
    // monster are separate actions. Neither can be inferred from old saves.
    // The desert encounter reads this same count via its extracted enemy ID.
    // US Advance 080F4B90 stores 15 bits per count. 0811CA2C clamps the
    // *displayed* total to 999 only after combining related entries.
    static constexpr std::size_t bestiary_capacity = 423;
    static constexpr std::uint16_t maximum_defeats = 0x7fff;
    std::array<std::uint16_t, bestiary_capacity> bestiary_defeats{};
    std::bitset<bestiary_capacity> bestiary_seen;
    void record_defeat(std::size_t id) {
        auto& count = bestiary_defeats.at(id);
        if (count < maximum_defeats)
            ++count;
    }
    bool operator==(const AdvanceProgress&) const = default;
};
} // namespace ff6
