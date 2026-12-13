#pragma once
#include "ff6/content.hpp"

namespace ff6 {
inline constexpr std::string_view advance_clear_resource = "mod_gba_clear_v1";
inline constexpr std::string_view advance_clear_hash =
    "9bb61c6e37ea8e310caf2324844aca49c1b2a66da160cb3f377b15a746d65c80";

struct AdvanceClear {
    struct Location {
        std::uint16_t map;
        std::uint8_t x, y, facing;
    } destination, parent;
    std::uint8_t party, leader, clear_flag, hp, mp;
    std::uint16_t retain_status;
    std::array<std::uint8_t, 14> release_priority;
    struct Flag {
        std::uint16_t id;
        bool value;
    };
    std::array<Flag, 32> resets;
    std::array<Flag, 2> conditional;
    std::uint16_t skip_if;
};
Bytes extract_advance_clear(ByteView gba);
AdvanceClear decode_advance_clear(ByteView resource);
struct SavedGame;
SavedGame make_advance_clear_save(const ContentPack& pack, SavedGame game);
} // namespace ff6
