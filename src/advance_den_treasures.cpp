#include "ff6/advance_den_treasures.hpp"
#include "ff6/advance.hpp"
#include "advance_text.hpp"

namespace ff6 {
namespace {
constexpr std::size_t directory = 0x62b2bc, records = 0x62b61c;
constexpr std::size_t first = advance_den_treasure_first_map;
constexpr std::size_t end = advance_den_treasure_last_map + 1U;
constexpr std::size_t header = (end - first + 1) * 2;
static_assert(directory + (end + 1) * 2 == records);

void require(bool valid) {
    if (!valid) throw std::invalid_argument("Invalid Advance treasure records");
}
} // namespace

Bytes extract_advance_den_treasures(ByteView gba) {
    // Both map restoration and the interaction at 080218C8 index the same
    // table. Rebase at the first new map without copying any original rooms.
    require(gba.size() == advance_rom_size);
    // US Advance 08021CB0 selects event +8 for an item. Verify the
    // newline, center and live item controls before adapting the layout
    // to the selected English wording. Neither text bank is duplicated.
    const auto event = slice(gba, 0x7a0008, 4);
    require(event[0] == 0x4b && read16(event, 1) == advance_den_item_notice && event[3] == 0xfe);
    const auto notice = AdvanceText(gba).entry(advance_den_item_notice);
    require(notice.size() >= 10 && read16(notice, 0) == 0x8ec4 && read16(notice, 2) == 0x80c5 &&
            read16(notice, notice.size() - 6) == 0xbcc4);
    for (const auto p : {0x15bc8U, 0x219a4U}) {
        require(read32(gba, p) == 0x08000000U + directory &&
                read32(gba, p + 4) == 0x08000000U + records &&
                read32(gba, p + 12) == 0x08000000U + directory + 2);
    }
    const auto offset = read16(gba, directory + first * 2);
    auto last = offset;
    Bytes out;
    for (auto map = first; map <= end; ++map) {
        const auto next = read16(gba, directory + map * 2);
        require(next >= last && next % 5 == 0);
        append16(out, static_cast<std::uint16_t>(next - offset));
        last = next;
    }
    require(records + last == 0x62bc34); // next bank starts with spell properties
    append(out, slice(gba, records + offset, std::size_t{last} - offset));
    require(hex(sha256(out)) == advance_den_treasures_hash);
    return out;
}

ByteView advance_den_treasure_records(ByteView resource, std::uint16_t map) {
    require(map >= first && map < end && hex(sha256(resource)) == advance_den_treasures_hash);
    const auto at = (std::size_t{map} - first) * 2;
    const auto begin = read16(resource, at);
    return slice(resource, header + begin, std::size_t{read16(resource, at + 2)} - begin);
}

Bytes extract_advance_den_rewards(ByteView gba) {
    // US Advance 08096814 walks formation/item pairs to the zero sentinel.
    // Retain the table alone, excluding the surrounding victory routine.
    constexpr std::size_t begin = 0x967e4, limit = 0x96810;
    require(gba.size() == advance_rom_size &&
            read32(gba, 0x96900) == 0x08000000U + begin &&
            read32(gba, 0x96904) == 0x08000000U + begin + 2 &&
            read32(gba, limit) == 0);
    const auto table = slice(gba, begin, limit - begin);
    require(hex(sha256(table)) == advance_den_rewards_hash);
    return {table.begin(), table.end()};
}

std::vector<AdvanceDenReward> decode_advance_den_rewards(ByteView resource) {
    require(hex(sha256(resource)) == advance_den_rewards_hash);
    std::vector<AdvanceDenReward> result;
    while (!resource.empty()) {
        result.push_back({read16(resource, 0), read16(resource, 2)});
        resource = resource.subspan(4);
    }
    return result;
}
} // namespace ff6
