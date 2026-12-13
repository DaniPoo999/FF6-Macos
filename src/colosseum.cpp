#include "ff6/colosseum.hpp"
#include "rom-materials/colosseum_recruitment_wager.macros.inc"
#include <algorithm>
#include <stdexcept>

namespace ff6 {
ColosseumData decode_colosseum_data(ByteView bytes, std::span<const AdvanceItem> added) {
    if (bytes.size() != native_item_count * 4 ||
        (!added.empty() && added.size() != item_count - native_item_count))
        throw std::invalid_argument("Invalid Coliseum table extent");
    ColosseumData result(native_item_count + added.size());
    for (unsigned i = 0; i < native_item_count; ++i)
        // C3/B22C loads only the low opponent byte; byte 1 is not an index extension.
        result[i] = {bytes[i * 4], bytes[i * 4 + 2], bytes[i * 4 + 3] != 0};
    // US Advance 080F5254/5264/528C interpret the middle byte as two
    // independent high nibbles only for wagers beyond the native table.
    for (std::size_t i = 0; i < added.size(); ++i) {
        const auto& row = added[i].wager;
        const auto monster = wrap16(row[0] | ((row[1] & 0xf0U) << 4U));
        const auto prize = wrap16(row[2] | ((row[1] & 0x0fU) << 8U));
        // All extra opponents are in the ordinary monster bank. The
        // high-bit opponent must retain its full identity for stats and art.
        if (monster >= 384 || prize >= result.size())
            throw std::invalid_argument("Invalid Advance Coliseum wager");
        result[native_item_count + i] = {monster, prize, row[3] != 0};
    }
    return result;
}
bool can_select_colosseum_wager(const ColosseumData& data, const Inventory& inventory, unsigned slot) {
    if (slot >= inventory.slots.size() || inventory.slots[slot].item == 255 ||
        inventory.slots[slot].item >= data.size() ||
        !inventory.slots[slot].quantity)
        return false;
    // The prize arrives before the stake is removed. Check the actual bag,
    // including migrated saves and retained duplicate stacks.
    const auto prize = data[inventory.slots[slot].item].prize;
    return prize == 255 || std::ranges::any_of(inventory.slots, [prize](auto stock) {
        return stock.item == 255 || stock.item == prize;
    });
}
ColosseumSelection select_colosseum_wager(const ColosseumData& data, const Inventory& inventory,
                                          unsigned slot, bool shadow_waiting) {
    if (!can_select_colosseum_wager(data, inventory, slot))
        throw std::invalid_argument("Unavailable Coliseum wager or no space for prize");
    const auto item = inventory.slots[slot].item;
    return {item, data[item].prize, data[item].monster, 255,
            shadow_waiting && item == FF6_ROM_VALUE_COLOSSEUM_RECRUITMENT_WAGER_0};
}
void select_colosseum_challenger(ColosseumSelection& selection, const Roster& roster,
                                 unsigned position) {
    if (selection.wager == 255 || position >= 4)
        throw std::invalid_argument("Invalid Coliseum challenger selection");
    for (unsigned i = 0; i < roster.membership.size(); ++i) {
        const auto& member = roster.membership[i];
        const auto& character = roster.characters[i];
        if (member.party == roster.active_party && member.position == position && character.properties) {
            selection.actor = *character.properties;
            return;
        }
    }
    throw std::invalid_argument("Empty Coliseum challenger slot");
}
void consume_colosseum_wager(Inventory& inventory, ItemId wager) {
    if (wager == 255) return;
    // C2/49AD scans backwards. Preserve its accumulator change when a stack is
    // emptied; duplicated malformed stacks must not create an unbounded search.
    for (std::size_t n = inventory.slots.size(); n; --n) {
        auto& stack = inventory.slots[n - 1];
        if (stack.item != wager) continue;
        const auto remaining = static_cast<std::uint8_t>(unsigned{stack.quantity} + 255U);
        if (!remaining || remaining >= 128) {
            stack = {};
            wager = 255;
        } else stack.quantity = remaining;
    }
}
} // namespace ff6
