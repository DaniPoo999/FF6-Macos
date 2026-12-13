#pragma once
#include "ff6/item_id.hpp"
#include <array>
#include <vector>
#include <cstdint>

namespace ff6 {
struct InventorySlot {
    ItemId item = 255;
    std::uint8_t quantity = 0;
    bool operator==(const InventorySlot&) const = default;
};
struct Inventory {
    std::vector<InventorySlot> slots = std::vector<InventorySlot>(native_inventory_slots);
    std::uint32_t gil = 0; // Unsigned 24-bit persistent value.
    bool operator==(const Inventory&) const = default;
};
// Search in stored slot order. Preserve duplicate/sentinel and byte-wrap rules;
// an absent item with no empty slot would escape original storage and is rejected.
void give_inventory_item(Inventory& inventory, ItemId item);
void take_inventory_item(Inventory& inventory, ItemId item);
void give_inventory_gil(Inventory& inventory, std::uint16_t amount);
// Returns the original affordability result. A failed request retains gil;
// the event owner must also update its "not enough gil" story flag.
bool take_inventory_gil(Inventory& inventory, std::uint16_t amount);
} // namespace ff6
