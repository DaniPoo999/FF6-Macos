#pragma once
#include "ff6/advance_items.hpp"
#include "ff6/inventory.hpp"
#include "ff6/party.hpp"

namespace ff6 {
struct ColosseumWager {
    std::uint16_t monster = 0;
    ItemId prize = 255;
    bool hidden_prize = false;
};
using ColosseumData = std::vector<ColosseumWager>;
ColosseumData decode_colosseum_data(ByteView bytes, std::span<const AdvanceItem> added = {});
struct ColosseumSelection {
    ItemId wager = 255, prize = 255;
    std::uint16_t monster = 0;
    std::uint8_t actor = 255;
    bool shadow = false;
    bool operator==(const ColosseumSelection&) const = default;
};
// Item reservation is semantic: the original removes the wager only on battle
// return. Cancellation leaves inventory untouched; equipped-only items cannot
// be wagered. Character identity is the roster's persistent property identity.
bool can_select_colosseum_wager(const ColosseumData&, const Inventory&, unsigned slot);
ColosseumSelection select_colosseum_wager(const ColosseumData&, const Inventory&,
                                          unsigned slot, bool shadow_waiting);
void select_colosseum_challenger(ColosseumSelection&, const Roster&, unsigned position);
void consume_colosseum_wager(Inventory&, ItemId wager);
} // namespace ff6
