#pragma once
#include "rom-materials/menu_item_list_rows.macros.inc"
#include "rom-materials/menu_item_list_scrollbar.macros.inc"
#include "ff6/equipment.hpp"
#include "ff6/inventory.hpp"

namespace ff6 {
struct MenuItem {
    std::uint8_t type = 0, icon = 255, power = 0, effects = 0;
    std::uint8_t status = 0, persistent_effects = 0;
    std::uint16_t characters = 0;
    bool field_use = false, two_handed = false, imp = false;
    std::uint8_t learn_rate = 0, learned_spell = 255;
    std::uint8_t evade_text_indices = 0; // Low nibble physical, high nibble magic.
};
struct MenuItemData {
    std::array<MenuItem, item_count> items{};
    std::array<std::uint8_t, 10> optimum_excluded{};
};
MenuItemData load_menu_items(const ContentPack& pack);
// The SNES item and sell lists end at slot 254. Advance exposes all slots.
inline constexpr unsigned menu_inventory_rows = FF6_ROM_VALUE_MENU_ITEM_LIST_ROWS_0;
unsigned menu_inventory_size(const Inventory& inventory);
inline unsigned menu_inventory_scroll_rate(unsigned maximum) {
    // Keep the native 8.8 step and overall travel in the same 10-row window.
    constexpr unsigned travel = (255U - menu_inventory_rows) * FF6_ROM_VALUE_MENU_ITEM_LIST_SCROLLBAR_0;
    return maximum ? (travel + maximum / 2U) / maximum : 0U;
}
std::vector<std::uint8_t> menu_item_users(const Roster& roster, std::uint16_t initialized,
                                         const MenuItem& item);
enum class FieldItemResult { invalid, applied, naming, tent, warp };
struct FieldItemPermissions {
    bool rest = false, warp = false;
};
bool field_item_available(const MenuItemData& data, ItemId item,
                          FieldItemPermissions permissions);
// Failed requests never consume stock or mutate the target. Tent/warp/naming
// are explicit handoffs; the session must complete their presentation/lifecycle.
FieldItemResult use_field_item(const MenuItemData& data, Inventory& inventory, Character& target,
                               unsigned slot, FieldItemPermissions permissions);
void arrange_menu_inventory(const MenuItemData& data, Inventory& inventory);
void swap_menu_items(Inventory& inventory, unsigned first, unsigned second);
std::vector<unsigned> menu_equipment_candidates(const MenuItemData& data,
                                               const Inventory& inventory,
                                               const Character& character,
                                               const EquipmentStats& stats, unsigned slot);
bool menu_can_equip(const MenuItemData& data, const Character& character,
                    const EquipmentStats& stats, unsigned slot, ItemId item);
// Only the equipment screens and successful single-target magic apply these
// field status rules. Stat previews and generic party refreshes stay separate.
enum class MenuEquipmentRefresh { equipment, spell };
void refresh_menu_equipment(Character& character, const PartyData& party,
                            const EquipmentData& equipment, MenuEquipmentRefresh reason);
// Transactions retain total stock except the original 99-item cap. The copy
// commits only when both returning the old item and taking the new item succeed.
bool change_menu_equipment(const MenuItemData& data, const PartyData& party,
                           const EquipmentData& equipment, Inventory& inventory,
                           Character& character, unsigned slot,
                           std::optional<unsigned> inventory_slot);
void empty_menu_equipment(const PartyData& party, const EquipmentData& equipment,
                          Inventory& inventory, Character& character, bool relics = false);
void optimize_menu_equipment(const MenuItemData& data, const PartyData& party,
                             const EquipmentData& equipment, Inventory& inventory,
                             Character& character);
} // namespace ff6
