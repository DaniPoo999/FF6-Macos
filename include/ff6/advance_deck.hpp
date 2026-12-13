#pragma once
#include "ff6/bytes.hpp"
#include <array>
#include <optional>
#include <string_view>

namespace ff6 {
// A world save retains the last field, including the scene left immediately
// after the desert award. This is a map identity, never an entry point.
inline constexpr std::uint16_t advance_desert_reward_map = 431;
inline constexpr std::string_view advance_deck_resource = "mod_gba_deck_v1";
inline constexpr std::string_view advance_deck_hash =
    "00511ce79b4f99b6d55d470965869ab5aef37a62bbad9f86671c2bfad7ae75bf";

// Two dedicated reward scenes and three existing maps with additional NPCs.
// The logical map owns its actors, events and transitions. Only the scenery
// is shared with the matching base map. Event addresses are Advance-relative.
struct AdvanceDeck {
    struct Trigger {
        std::uint8_t x, y;
        std::uint32_t event;
    };
    struct Scene {
        std::uint16_t identity, scenery;
        std::array<std::uint8_t, 33> properties;
        std::array<std::uint8_t, 9> npc;
        std::uint8_t slot;
        std::uint32_t startup; // Zero if no extra startup is registered.
        std::optional<Trigger> trigger;
    };
    std::array<Scene, 5> scenes;
    const Scene* find(std::uint16_t map) const;
};
Bytes extract_advance_deck(ByteView gba);
AdvanceDeck decode_advance_deck(ByteView resource);
} // namespace ff6
