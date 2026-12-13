#include "ff6/advance_events.hpp"
#include "ff6/advance.hpp"
#include "ff6/advance_magic.hpp"
#include <bit>

namespace ff6 {
namespace {
void require(bool valid) {
    if (!valid)
        throw std::invalid_argument("Invalid Advance event data");
}

// The US script bank is relative to the pointer shared by the field
// dispatcher, extra tile lookup and ferry callback. The projection stores
// neither these pointers nor script bytes. All offsets are file offsets.
constexpr std::size_t bank = 0x7a0000;
constexpr std::uint32_t cartridge = 0x08000000;
constexpr std::size_t check_battle = 0x31357;

std::uint8_t bit_number(std::uint32_t byte, std::uint32_t mask) {
    require(byte < 32 && mask <= 255 && std::has_single_bit(mask));
    return wrap8(byte * 8 + static_cast<unsigned>(std::countr_zero(mask)));
}

// Direct formation and battle pack calls share a continuation. Never
// collapse a pack into a fixed encounter or truncate the high formation ID.
std::size_t battle(Bytes& out, ByteView script, std::size_t p, bool allow_pack = false) {
    const auto row = slice(script, p, 7);
    const bool pack = row[0] == 0x4d;
    require(pack ? allow_pack : row[0] == 0x69 && row[1] == 0);
    append16(out, pack ? row[1] : read16(row, 3));
    out.push_back(row[2]);
    out.push_back(static_cast<std::uint8_t>(pack));
    p += pack ? 3U : 5U;
    require(slice(script, p, 1)[0] == 0xb2 && read24(script, p + 1) == check_battle);
    return p + 4;
}

void rounds(Bytes& out, ByteView script) {
    // Follow each dispatch target and its completion branch. The final round
    // clears the shared battle switch *before* its last encounter.
    std::size_t dispatch = 0x32f06;
    std::size_t end = 0x32fca;
    constexpr auto count = std::tuple_size_v<decltype(AdvanceEvents{}.shrine.rounds)>;
    for (std::size_t i = 0; i < count; ++i) {
        const bool last = i + 1 == count;
        const auto call = dispatch + (last ? 0U : 6U);
        require(script[call] == 0xb2 && read24(script, call + 1) == end);
        const auto flag = script[0x32f9c + 2 * i];
        require(script[0x32f9b + 2 * i] == 0xe6 && script[0x32e51 + 2 * i] == 0xe6 &&
                script[0x32e52 + 2 * i] == flag);
        if (!last) {
            require(script[dispatch] == 0xc0 && read16(script, dispatch + 1) == (0xc000U | flag) &&
                    read24(script, dispatch + 3) == dispatch + 15 &&
                    script[call + 4] == 0xb2 && read24(script, call + 5) == 0x32fbf &&
                    script[call + 8] == 0xfe);
            dispatch += 15;
        }
        // Keep malformed counts from crossing into an adjacent script.
        constexpr std::size_t limit = 0x33478;
        require(end + 4 < limit && script[end] == 0xd4 && script[end + 2] == 0xf0);
        const auto sequence_flag = script[end + 1];
        out.push_back(flag);
        out.push_back(script[end + 3]);
        const auto size = out.size();
        out.push_back(0);
        end += 4;
        while (end < limit && (script[end] == 0x69 || script[end] == 0x4d)) {
            require(out[size] < 255);
            end = battle(out, script, end, true);
            ++out[size];
        }
        require(end + 7 <= limit && out[size]);
        if (last) {
            require(script[end] == 0xd5 && script[end + 1] == sequence_flag && out[size] < 255);
            end = battle(out, script, end + 2);
            ++out[size];
        }
        require(script[end] == 0xe5 && script[end + 1] == flag);
        end += 2;
        if (!last) {
            require(script[end] == 0xd5 && script[end + 1] == sequence_flag);
            end += 2;
        }
        require(script[end] == 0xf0 && !script[end + 1] && script[end + 2] == 0xfe);
        end += 3;
    }
    require(end == 0x33478);
}
} // namespace

Bytes extract_advance_events(ByteView gba) {
    require(gba.size() == advance_rom_size && read32(gba, 0x5204) == cartridge + bank &&
            read32(gba, 0x108ac) == cartridge + bank && read32(gba, 0x4addc) == cartridge + bank);
    const auto e = gba.subspan(bank);
    require(e[check_battle] == 0xb7);
    Bytes out;
    auto tile = [&](std::uint16_t map, std::uint8_t x, std::uint8_t y) {
        append16(out, map);
        out.push_back(x);
        out.push_back(y);
    };
    auto trigger = [&](std::size_t p, std::uint32_t event) {
        require(read32(gba, p + 4) == event);
        tile(read16(gba, p), gba[p + 2], gba[p + 3]);
    };
    auto npc = [&](std::size_t p, std::uint32_t event) {
        require((read32(gba, p) & 0x3ffffU) == event);
        tile(read16(gba, p + 9), gba[p + 4] & 0x7fU, gba[p + 5] & 0x3fU);
    };
    auto destination = [&](std::size_t p, std::uint8_t op) {
        const auto item = slice(e, p, 6);
        require(item[0] == op);
        tile(read16(item, 1) & 0x1ffU, item[3], item[4]);
    };
    auto flag = [&](std::size_t p) {
        require(e[p] == 0xe5);
        out.push_back(e[p + 1]);
    };
    auto award = [&](std::size_t p, std::size_t set) {
        require(e[p] == 0x86 && read32(gba, 0xb818) == AdvanceMagic::first_spell);
        const auto first = AdvanceMagic::first_spell + AdvanceMagic::first_esper;
        require(e[p + 1] >= first && e[p + 1] < first + std::tuple_size_v<decltype(AdvanceMagic::espers)>);
        out.push_back(wrap8(e[p + 1] - static_cast<unsigned>(first)));
        flag(set);
    };
    // These are operand reads from fixed, reviewed US Thumb locations.
    auto literal = [&](std::size_t p) {
        const auto value = read32(gba, p);
        require(value <= 255);
        return wrap8(value);
    };
    auto operand = [&](std::size_t p, std::uint8_t op) {
        require(gba[p + 1] == op);
        return gba[p];
    };
    auto word = [&](std::size_t p) {
        return wrap16(unsigned(operand(p, 0x20)) * 256 + operand(p + 4, 0x30));
    };

    // Ferry hook at 4ABF8. Direction is cleared before trying either crossing.
    const auto byte = operand(0x4abfe, 0x30);
    require(read32(gba, 0x4adb0) == read32(gba, 0xe0a4) &&
            bit_number(byte, literal(0x4adc8)) == e[0x32b55]);
    const auto falcon = bit_number(read32(gba, 0x4adb8) - read32(gba, 0xe160), literal(0x4adc4));
    require(e[0x484f] == 0xd0 && e[0x4850] == falcon);
    append16(out, falcon);
    const auto direction = bit_number(byte, operand(0x4ad16, 0x21));
    require(e[0x32b60] == 0xc0 && read16(e, 0x32b61) == (0xc000U | direction));
    out.push_back(direction);
    auto crossing = [&](std::size_t x, std::size_t y, std::size_t p) {
        const auto parent = slice(e, p, 12);
        tile(read16(parent, 1) & 0x1ffU, literal(x), literal(y));
        destination(p, 0x6c);
        destination(p + 6, 0x6b);
    };
    crossing(0x4add4, 0x4add0, 0x32b66);
    crossing(0x4add8, 0x4adcc, read24(e, 0x32b63));
    require(read16(gba, 0x30adc) == operand(0x4ad32, 0x30) &&
            read16(gba, 0x3129a) == read16(gba, 0x30adc) && read32(gba, 0x3129c) == 0x32869 &&
            e[0x32870] == 0xd5 && read16(e, 0x32871) == read16(gba, 0x30ade));
    trigger(0x30adc, 0x329e1);
    battle(out, e, 0x32ad1);
    award(0x32b52, 0x32b54);

    // World encounter 356F8 and victory return 4AE76 index the same
    // halfword counter table by byte offset. Convert to monster identities.
    require(read32(gba, 0x357dc) == read32(gba, 0xe0a4) &&
            bit_number(operand(0x356fe, 0x30), literal(0x357e0)) == e[0x32bd7] &&
            e[0x32be3] == literal(0x357e4) && e[0x32be4] == literal(0x357e8) &&
            read16(gba, 0x30ad4) == word(0x4af00) && word(0x357b2) == read32(gba, 0x4aefc));
    destination(0x32be0, 0x6b);
    trigger(0x30ad4, 0x32bb7);
    append16(out, literal(0x357f0));
    const auto counted = operand(0x3572a, 0x30);
    const auto defeated = word(0x4ae9e);
    require(!(counted % 2) && !(defeated % 2));
    append16(out, counted / 2);
    append16(out, defeated / 2);
    append16(out, word(0x357b2));
    award(0x32bd4, 0x32bd6);

    // Auction, Coliseum victory and the pickup have separate state.
    require(e[0x31de4] == 0x83 && e[0x32772] == 0xb2 && read24(e, 0x32773) == 0x32788 &&
            e[0x32788] == 0xc1 && read16(e, 0x32789) == (0x4000U | e[0x32771]) &&
            read16(e, 0x3278b) == (0xc000U | e[0x327ab]));
    append16(out, read16(e, 0x31de5));
    flag(0x31def);
    flag(0x32770);
    trigger(0x30acc, 0x3272d);
    npc(0x311a0, 0x32788);
    battle(out, e, 0x3274c);
    award(0x327a5, 0x327aa);

    trigger(0x30aa4, 0x311cb);
    battle(out, e, 0x31192);
    battle(out, e, 0x31261);
    flag(0x311c5);
    flag(0x3128a);
    award(0x311ed, 0x311f3);

    npc(0x311e2, 0x32dc8);
    trigger(0x3047c, 0x32e2c);
    destination(0x32fbf, 0x6b);
    require(e[0x32faf] == 0xc0 && e[0x32fb5] == 0xd2 &&
            read16(e, 0x32fb0) == (0x8100U | e[0x32fb6]));
    append16(out, read16(e, 0x32fb0) & 0x3fffU);
    rounds(out, e);
    decode_advance_events(out);
    return out;
}

AdvanceEvents decode_advance_events(ByteView data) {
    // This resource describes a single verified US script revision. Reject
    // reordered encounters and swapped flags even if the shape is valid.
    require(data.size() == 645 && hex(sha256(data)) == advance_events_hash);
    auto byte = [&]() {
        auto value = slice(data, 0, 1)[0];
        data = data.subspan(1);
        return value;
    };
    auto word = [&]() {
        auto value = read16(data, 0);
        data = data.subspan(2);
        return value;
    };
    auto tile = [&]() { return AdvanceEvents::Tile{word(), byte(), byte()}; };
    auto award = [&]() { return AdvanceEvents::Award{byte(), byte()}; };
    auto fight = [&]() { return AdvanceEvents::Battle{word(), byte(), byte() != 0}; };
    AdvanceEvents events{};
    events.ferry.falcon_flag = word();
    events.ferry.direction_flag = byte();
    for (auto& route : events.ferry.routes)
        route = {tile(), tile(), tile()};
    events.ferry.deck = tile();
    events.ferry.battle = fight();
    events.ferry.award = award();
    events.desert = {tile(), tile(), word(), word(), word(), word(), award()};
    events.coliseum = {word(), byte(), byte(), tile(), tile(), fight(), award()};
    events.den = {tile(), fight(), fight(), byte(), byte(), award()};
    events.shrine.attendant = tile();
    events.shrine.exit = tile();
    events.shrine.lobby = tile();
    events.shrine.reward_flag = word();
    for (auto& wave : events.shrine.rounds) {
        wave.complete_flag = byte();
        wave.music = byte();
        const auto count = byte();
        for (unsigned i = 0; i < count; ++i)
            wave.battles.push_back(fight());
    }
    require(data.empty());
    return events;
}
} // namespace ff6
