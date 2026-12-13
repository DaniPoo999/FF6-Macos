#pragma once
#include "ff6/content.hpp"
#include "ff6/item_id.hpp"
#include <array>
#include <string>

namespace ff6 {
inline constexpr std::string_view advance_items_resource = "mod_gba_items_v1";
struct AdvanceItem {
    std::array<std::uint8_t, 4> wager{};
    std::array<std::uint8_t, 30> properties{};
    std::array<std::uint8_t, 8> weapon_animation{};
    std::uint8_t throw_jump = 0;
    std::uint8_t icon_item = 0;
    std::string name, description;
};
using AdvanceItems = std::array<AdvanceItem, item_count - native_item_count>;
inline constexpr std::string_view advance_items_hash =
    "469e8d3af7b0b518dee7ad48b015cc40f449d23c020de2e161edcd2ea1d72c6f";
Bytes load_item_properties(const ContentPack& pack);
Bytes extract_advance_items(ByteView rom);
AdvanceItems decode_advance_items(ByteView resource);
} // namespace ff6
