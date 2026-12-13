#pragma once
#include "ff6/bytes.hpp"
#include <array>
#include <string_view>

namespace ff6 {
inline constexpr std::string_view advance_auction_resource = "mod_gba_auction_v1";
inline constexpr std::string_view advance_auction_hash =
    "e85f0da2cc472bde0ceea1661489a2fc1cd896f5b3e5e6c0f4a7a64ae7f9639b";
struct AdvanceAuction {
    struct Actor {
        std::array<std::uint8_t, 9> npc;
        std::uint16_t map;
        std::uint8_t slot;
    };
    struct Flags {
        std::uint8_t unlocked, purchased, defeated;
    };
    std::array<Actor, 2> actors;
    std::uint16_t arena;
    std::uint8_t x, y;
    std::uint32_t trigger, startup;
    std::array<std::uint8_t, 33> properties;
    Flags flags;
};
Bytes extract_advance_auction(ByteView rom);
AdvanceAuction decode_advance_auction(ByteView resource);
} // namespace ff6
