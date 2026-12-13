#include "ff6/advance_monsters.hpp"
#include "ff6/advance.hpp"
#include "ff6/advance_catalog.hpp"
#include "ff6/monster_record.hpp"
#include <algorithm>

namespace ff6 {
namespace {
// The US Bestiary uses the two address literals at 11CDF4 and 11CDF8.
// Gameplay independently selects the same tables via 860C8 and 85AF0.
constexpr std::size_t stats = 0x73798a, items = 0x71bb9c, specials = 0x71c238;
constexpr std::size_t count = std::tuple_size_v<decltype(AdvanceMonsters::records)>;
constexpr std::size_t end = AdvanceMonsters::first + count;
static_assert(stats + end * 32 == 0x73ae6a);
static_assert(items + end * 4 == specials);
} // namespace

AdvanceMonsters decode_advance_monsters(ByteView resource) {
    AdvanceMonsters result;
    for (std::size_t i = 0; i < count; ++i) {
        if (resource.size() < 38)
            throw std::invalid_argument("Invalid Advance monster extent");
        auto& m = result.records[i];
        m = decode_monster_record(resource.first(32), resource.subspan(32, 4));
        m.special_animation = resource[36];
        if (!m.hp || !m.level || m.level > 99)
            throw std::invalid_argument("Invalid Advance monster properties");
        const auto length = resource[37];
        resource = resource.subspan(38);
        if (length == 0 || length > resource.size())
            throw std::invalid_argument("Invalid Advance monster name length");
        const auto text = resource.first(length);
        if (!std::ranges::all_of(text, [](auto c) { return c >= 32 && c < 127; }))
            throw std::invalid_argument("Invalid Advance monster name");
        result.names[i].assign(text.begin(), text.end());
        resource = resource.subspan(length);
    }
    if (!resource.empty())
        throw std::invalid_argument("Trailing Advance monster data");
    return result;
}

Bytes extract_advance_monsters(ByteView gba) {
    if (gba.size() != advance_rom_size ||
        read32(gba, 0x11cdf4) != 0x08000000U + stats || read32(gba, 0x860c8) != 0x08000000U + stats ||
        read32(gba, 0x11cdf8) != 0x08000000U + items || read32(gba, 0x85af0) != 0x08000000U + items ||
        read32(gba, 0x78dd0) != 0x08000000U + specials || read32(gba, 0x860ac) != 0x08000000U + specials)
        throw std::invalid_argument("Invalid Advance monster bank");
    const auto names = extract_advance_monster_names(gba);
    Bytes out;
    for (std::size_t id = AdvanceMonsters::first; id < end; ++id) {
        const auto row = slice(gba, stats + id * 32, 32);
        const auto loot = slice(gba, items + id * 4, 4);
        out.insert(out.end(), row.begin(), row.end());
        out.insert(out.end(), loot.begin(), loot.end());
        out.push_back(gba[specials + id]);
        const auto& text = names[id - AdvanceMonsters::first];
        if (text.empty() || text.size() > 255)
            throw std::invalid_argument("Invalid Advance monster name length");
        out.push_back(static_cast<std::uint8_t>(text.size()));
        out.insert(out.end(), text.begin(), text.end());
    }
    if (hex(sha256(out)) != advance_monsters_hash)
        throw std::invalid_argument("Unexpected Advance monster records");
    return out;
}
} // namespace ff6
