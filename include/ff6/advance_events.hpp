#pragma once
#include "ff6/bytes.hpp"
#include <array>
#include <string_view>

namespace ff6 {
inline constexpr std::string_view advance_events_resource = "mod_gba_events_v1";
inline constexpr std::string_view advance_events_hash =
    "eae9292da1015d1b41e3d9163b150e12f982d398457ffa750481b0f94ac917b6";

// Event operands only. All formation, pack, item and bestiary IDs retain
// their GBA namespace. Esper indices are local to the Advance extension.
struct AdvanceEvents {
    struct Tile {
        std::uint16_t map;
        std::uint8_t x, y;
        bool operator==(const Tile&) const = default;
    };
    struct Award {
        std::uint8_t esper, acquired_flag;
    };
    struct Battle {
        std::uint16_t id;
        std::uint8_t background;
        bool pack;
    };
    struct Crossing {
        Tile intercept, parent, arrival;
    };
    struct Round {
        std::uint8_t complete_flag, music;
        std::vector<Battle> battles;
    };

    struct {
        std::uint16_t falcon_flag;
        std::uint8_t direction_flag;
        std::array<Crossing, 2> routes; // Indexed by the direction flag.
        Tile deck;
        Battle battle;
        Award award;
    } ferry;
    struct {
        Tile encounter, reward;
        std::uint16_t required_kills, counted_enemy, defeated_boss, formation;
        Award award;
    } desert;
    struct {
        std::uint16_t auction_item;
        std::uint8_t purchased_flag, defeated_flag;
        Tile arena, pickup;
        Battle battle;
        Award award;
    } coliseum;
    struct {
        Tile pickup;
        Battle kaiser, omega;
        std::uint8_t kaiser_flag, omega_flag;
        Award award;
    } den;
    struct {
        Tile attendant, exit, lobby;
        std::uint16_t reward_flag;
        std::array<Round, 10> rounds;
    } shrine;
};

Bytes extract_advance_events(ByteView gba);
AdvanceEvents decode_advance_events(ByteView resource);
} // namespace ff6
