#include "ff6/advance_formations.hpp"
#include "ff6/advance.hpp"
#include "ff6/formation_record.hpp"

namespace ff6 {
namespace {
using Tables = AdvanceFormations;
constexpr std::size_t count = std::tuple_size_v<decltype(Tables::formations)>;
constexpr std::size_t enemy_count = std::tuple_size_v<decltype(Tables::ai)>;
constexpr std::size_t event_count = std::tuple_size_v<decltype(Tables::event_groups)>;
constexpr std::size_t random_count = std::tuple_size_v<decltype(Tables::random_groups)>;
constexpr std::size_t properties = 0x61b928, placements = 0x61c33c;
constexpr std::size_t events = 0x7ff88e, encounters = 0x711190;
constexpr std::size_t ai_index = 0x727fd8, ai_base = 0x728326, ai_end = 0x72c9e8;
static_assert(properties + (Tables::first + count) * 4 == placements);
static_assert(ai_index + (Tables::first_enemy + enemy_count) * 2 == ai_base);

void require(bool ok) {
    if (!ok)
        throw std::invalid_argument("Invalid Advance formation or enemy AI data");
}

// Both parts are terminated independently, and an FF operand (including a
// monster mask) is data. The second part can be just its end marker.
std::size_t script_part(ByteView script, std::size_t at) {
    while (at < script.size()) {
        const auto command = script[at];
        const auto size = battle_ai_command_size(command);
        require(size <= script.size() - at);
        at += size;
        if (command == 0xff)
            return at;
    }
    throw std::invalid_argument("Missing Advance AI terminator");
}
} // namespace

Bytes extract_advance_formations(ByteView gba) {
    require(gba.size() == advance_rom_size);
    auto address = [&](std::size_t literal, std::size_t target) {
        require(read32(gba, literal) == 0x08000000U + target);
    };
    // Battle formation loader and its separate graphics lookup.
    address(0x8e588, placements);
    address(0x8e58c, properties);
    address(0x8e590, properties + 2);
    address(0xc1af8, placements);
    address(0xc1afc, placements);
    // Event 4D and random encounters select different group formats.
    address(0x9368, events);
    address(0x32304, events);
    address(0x1f60, encounters);
    address(0x265c, encounters);
    address(0x86214, ai_index);
    address(0x86218, ai_base);
    address(0x7f754, ai_base);
    Bytes out;
    append(out, slice(gba, properties + Tables::first * 4, count * 4));
    append(out, slice(gba, placements + Tables::first * 15, count * 15));
    append(out, slice(gba, events + Tables::first_event_group * 4, event_count * 4));
    append(out, slice(gba, encounters + Tables::first_random_group * 8, random_count * 8));

    // The added programs are consecutive and terminate exactly before the
    // next table. Keep the game data language but discard cartridge offsets.
    std::size_t start = 0x72bc6f;
    for (std::size_t i = 0; i < enemy_count; ++i) {
        const auto ptr = ai_index + (Tables::first_enemy + i) * 2;
        require(ai_base + read16(gba, ptr) == start);
        const auto end = i + 1 == enemy_count ? ai_end : ai_base + read16(gba, ptr + 2);
        require(start < end && end <= ai_end);
        append16(out, static_cast<std::uint16_t>(end - start));
        append(out, slice(gba, start, end - start));
        start = end;
    }
    decode_advance_formations(out);
    return out;
}

AdvanceFormations decode_advance_formations(ByteView data) {
    require(data.size() == 5154 && hex(sha256(data)) == advance_formations_hash);
    Tables out{};
    for (std::size_t i = 0; i < count; ++i) {
        out.formations[i] = decode_formation_record(data.subspan(i * 4, 4),
            data.subspan(count * 4 + i * 15, 15), Tables::first_enemy + enemy_count);
    }
    data = data.subspan(count * 19);
    auto groups = [&](auto& table) {
        for (auto& row : table)
            for (auto& identity : row) {
                identity = read16(data, 0);
                require(identity < Tables::first + count);
                data = data.subspan(2);
            }
    };
    groups(out.event_groups);
    groups(out.random_groups);
    for (auto& program : out.ai) {
        const auto size = read16(data, 0);
        const auto script = slice(data, 2, size);
        const auto counter = script_part(script, 0);
        require(script_part(script, counter) == script.size());
        program.entry = static_cast<std::uint16_t>(out.scripts.size());
        if (script[counter] != 0xff)
            program.retaliation = static_cast<std::uint16_t>(out.scripts.size() + counter);
        append(out.scripts, script);
        data = data.subspan(2U + size);
    }
    require(data.empty());
    return out;
}
} // namespace ff6
