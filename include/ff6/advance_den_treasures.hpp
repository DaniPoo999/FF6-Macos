#pragma once
#include "ff6/bytes.hpp"
#include "ff6/item_id.hpp"
#include <string_view>

namespace ff6 {
inline constexpr std::string_view advance_den_treasures_resource = "mod_gba_den_treasures_v1";
inline constexpr std::string_view advance_den_treasures_hash =
    "584c621a47c2964a2cf9af9172f512559f035653cbff7d05b84f81996b1d7fe9";
inline constexpr std::uint16_t advance_den_treasure_first_map = 415;
inline constexpr std::uint16_t advance_den_treasure_last_map = 430;
inline constexpr std::uint16_t advance_den_item_notice = 0xb85;

Bytes extract_advance_den_treasures(ByteView gba);
// The returned span contains the requested room's five-byte records only.
ByteView advance_den_treasure_records(ByteView resource, std::uint16_t map);

inline constexpr std::string_view advance_den_rewards_resource = "mod_gba_den_rewards_v1";
inline constexpr std::string_view advance_den_rewards_hash =
    "0bd78dfd93b0b84d8d142de6c8298c1b94a8132217cd4283fa40af65be28f510";
struct AdvanceDenReward {
    std::uint16_t formation;
    ItemId item;
};
Bytes extract_advance_den_rewards(ByteView gba);
std::vector<AdvanceDenReward> decode_advance_den_rewards(ByteView resource);
} // namespace ff6
