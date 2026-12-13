#include "ff6/advance_credit.hpp"
#include "ff6/advance.hpp"
#include "ff6/advance_progress.hpp"

namespace ff6 {
namespace {
void require(bool ok) {
    if (!ok) throw std::invalid_argument("Invalid Advance battle credit data");
}
} // namespace

Bytes extract_advance_credit(ByteView gba) {
    // US Advance 080F4C30 and 080F4ED0 compare the formation against
    // literal IDs and offsets from the preceding comparisons. Export only
    // the resulting IDs and six-slot masks, never instructions or pointers.
    require(gba.size() == advance_rom_size);
    auto immediate = [&](std::size_t offset, std::uint8_t opcode) {
        require(gba[offset + 1] == opcode);
        return gba[offset];
    };
    auto literal = [&](std::size_t offset) {
        const auto id = read32(gba, offset);
        require(id <= 0xffffU);
        return id;
    };
    Bytes out;
    auto rule = [&](std::uint32_t formation, std::size_t mask_offset) {
        require(formation <= 0xffffU);
        append16(out, wrap16(formation));
        out.push_back(mask_offset ? immediate(mask_offset, 0x22) : 0);
    };

    const auto base = 2U * immediate(0xf4c42, 0x20);
    const auto upper = base - immediate(0xf4c4e, 0x38);
    const auto lower = upper - immediate(0xf4c54, 0x38);
    const auto single = lower - immediate(0xf4c5a, 0x38);
    rule(base, 0);
    rule(single + immediate(0xf4c62, 0x30), 0);
    rule(upper, 0xf4cdc);
    rule(lower, 0xf4cdc);
    rule(single, 0xf4eb2);
    const auto triple = literal(0xf4c80);
    rule(triple, 0xf4ce8);
    rule(triple + immediate(0xf4c7a, 0x30), 0xf4ce4);
    const auto high = literal(0xf4ca4);
    const auto middle = high - immediate(0xf4c90, 0x38);
    rule(high, 0xf4eb2);
    rule(middle, 0xf4ebc);
    rule(middle - immediate(0xf4c9c, 0x38), 0xf4ce0);
    const auto final = literal(0xf4cb0);
    rule(final, 0xf4eb2);
    const auto extra = literal(0xf4cc8);
    rule(extra, 0xf4cdc);
    rule(extra - immediate(0xf4cbe, 0x38), 0xf4ce4);
    rule(literal(0xf4cd8), 0xf4eb2);
    const auto special = literal(0xf4f08);
    rule(special, 0xf4eec);
    rule(special + immediate(0xf4ee6, 0x30), 0xf4eec);

    // Two encounters replace the identity in slot zero before the common
    // status check. The last battle separately credits the earlier tiers.
    out.push_back(immediate(0xf4cee, 0x20));
    out.push_back(immediate(0xf4cf4, 0x20));
    append16(out, wrap16(final));
    const auto counters = read32(gba, 0xf4c04);
    for (unsigned i = 0; i < 9; ++i) {
        const auto offset = i == 0 ? 0xf4d20U : 0xf4d54U + (i - 1) * 0x30U;
        const auto delta = read32(gba, offset) - counters;
        require(delta % 2 == 0 && delta / 2 < AdvanceProgress::bestiary_capacity);
        append16(out, wrap16(delta / 2));
    }
    decode_advance_credit(out);
    return out;
}

AdvanceCredit decode_advance_credit(ByteView data) {
    require(data.size() == 70 && hex(sha256(data)) == advance_credit_hash);
    AdvanceCredit credit;
    std::size_t pos = 0;
    auto read_rules = [&](auto& rules) {
        for (auto& rule : rules) {
            rule.formation = read16(data, pos);
            rule.forced_slots = data[pos + 2];
            pos += 3;
        }
    };
    read_rules(credit.victory);
    read_rules(credit.special);
    const auto replacement = read16(data, pos);
    for (auto& rule : credit.victory)
        if (!rule.forced_slots) rule.first_monster = replacement;
    credit.final_formation = read16(data, pos + 2);
    pos += 4;
    for (auto& id : credit.prior_tiers) {
        id = read16(data, pos);
        pos += 2;
    }
    return credit;
}
} // namespace ff6
