#pragma once
#include "ff6/advance_events.hpp"
#include <string>

namespace ff6 {
inline constexpr std::string_view advance_den_resource = "mod_gba_den_v1";
inline constexpr std::string_view advance_den_hash =
    "8980cee1d3151f115e225aa53b66a741ca69a1cf8e1df9d19c2964828aa29768";

constexpr bool advance_den_room(unsigned map) { return map >= 415 && map <= 430; }
constexpr bool advance_shrine_room(unsigned map) { return map == 229 || map == 230; }
struct AdvanceDen {
    struct Trigger {
        std::uint8_t x, y;
        std::uint32_t event;
    };
    struct Room {
        std::uint32_t startup;
        std::uint8_t group, rate;
        std::vector<Trigger> tiles;
        std::vector<std::array<std::uint8_t, 9>> npcs;
        Bytes exits;
    };
    std::array<std::uint32_t, 4> landing;
    AdvanceEvents::Tile deck;
    std::uint32_t entry;
    std::array<Room, 16> rooms;
    std::array<std::uint32_t, 4> shrine_landing;
    AdvanceEvents::Tile shrine_start;
    std::array<Room, 2> shrine;
    std::string title, shrine_title;
    struct RareItem {
        std::string name, description;
    };
    std::array<RareItem, 2> awards;
    bool contains_shrine(unsigned x, unsigned y) const {
        return x >= shrine_landing[0] && x < shrine_landing[1] &&
               y >= shrine_landing[2] && y < shrine_landing[3];
    }
    bool contains(unsigned x, unsigned y) const {
        return x >= landing[0] && x < landing[1] && y >= landing[2] && y < landing[3];
    }
    const Room& room(unsigned map) const {
        return advance_shrine_room(map) ? shrine.at(map - 229) : rooms.at(map - 415);
    }
};
std::array<AdvanceDen::RareItem, 2> extract_advance_rare_items(ByteView gba);
Bytes extract_advance_den(ByteView gba);
AdvanceDen decode_advance_den(ByteView data);
} // namespace ff6
