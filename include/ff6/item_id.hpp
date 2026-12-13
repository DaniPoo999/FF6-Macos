#pragma once
#include <cstddef>
#include <cstdint>

namespace ff6 {
// US Advance 0800B324 searches 0x120 slots. 255 is still the empty
// identity even in the final 32 slots, which exist only in Adventures.
inline constexpr unsigned native_inventory_slots = 256;
inline constexpr unsigned advance_inventory_slots = 288;
using ItemId = std::uint16_t;
inline constexpr std::size_t native_item_count = 256;
inline constexpr std::size_t item_count = native_item_count + 15;
// Throw alone has a byte-sized command operand. The Advance battle
// namespace reuses a range occupied exclusively by non-throwable native
// consumables. Never apply this mapping to Item, inventory or saved gear.
constexpr std::uint8_t first_extra_throw = 0xe7;
constexpr ItemId throw_identity(std::uint8_t operand) {
    return operand >= first_extra_throw && operand < first_extra_throw + item_count - native_item_count
        ? static_cast<ItemId>(native_item_count + operand - first_extra_throw) : operand;
}
} // namespace ff6
