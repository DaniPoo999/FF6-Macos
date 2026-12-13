#include "ff6/advance_den.hpp"
#include "ff6/advance.hpp"
#include "advance_text.hpp"
#include <algorithm>

namespace ff6 {
namespace {
void require(bool ok) {
    if (!ok) throw std::invalid_argument("Invalid Advance dungeon records");
}
} // namespace

Bytes extract_advance_den(ByteView gba) {
    // World positions use sixteenths of a tile. The Falcon staging scene
    // has its own trigger, distinct from the ordinary walkable deck.
    require(gba.size() == advance_rom_size &&
            read32(gba, 0x10870) == 0x080303ac && read32(gba, 0x261bc) == 0x08030dee &&
            read32(gba, 0x15364) == 0x0803123a && read32(gba, 0x16a5c) == 0x085fd5d2 &&
            read32(gba, 0x2530) == 0x08712870 && read32(gba, 0x1e34) == 0x087378fa);
    Bytes out;
    append(out, slice(gba, 0x44b38, 16));
    constexpr auto deck = 0x30ae4;
    require(read16(gba, deck) == gba[0x44a74] && gba[deck + 2] == gba[0x2d944] &&
            gba[deck + 3] == gba[0x2d952]);
    append(out, slice(gba, deck, 8));
    // The second landing test stores Y before X. Both flight paths
    // use the same bounds, then the world transition supplies the spawn.
    for (auto p : {0x44cd0U, 0x44cd4U, 0x44cc8U, 0x44cccU}) {
        require(read32(gba, p) == read32(gba, p + 0x531c));
        append(out, slice(gba, p, 4));
    }
    require(read32(gba, 0x2d9f0) == gba[0x44bd0]);
    append16(out, read16(gba, 0x2d9f0));
    out.push_back(gba[0x2d9ac]);
    out.push_back(gba[0x2d9ba]);
    auto room = [&](unsigned map) {
        const auto start = out.size();
        for (auto p = 0x3123aU; p < 0x313f0; p += 6)
            if (read16(gba, p) == map) append(out, slice(gba, p + 2, 4));
        require(out.size() == start + 4);
        out.push_back(gba[0x712870 + map]);
        out.push_back((gba[0x7378fa + 128 + map / 4] >> (2 * (map % 4))) & 3U);
        // Keep the relative selector order used by object action queues.
        auto count = out.size();
        out.push_back(0);
        for (auto p = 0x303acU; p < 0x30dec; p += 8)
            if (read16(gba, p) == map) {
                append(out, slice(gba, p + 2, 6));
                ++out[count];
            }
        count = out.size();
        out.push_back(0);
        for (auto p = 0x30deeU; p < 0x3122f; p += 11)
            if (read16(gba, p + 9) == map) {
                append(out, slice(gba, p, 9));
                ++out[count];
            }
        constexpr unsigned table = 0x5fd5d2;
        const auto first = read16(gba, table + 2 * map);
        const auto end = read16(gba, table + 2 * map + 2);
        require(first <= end && (end - first) % 7 == 0 && end - first < 256 * 7);
        out.push_back(wrap8((end - first) / 7));
        append(out, slice(gba, table + first, end - first));
    };
    for (unsigned map = 415; map <= 430; ++map) room(map);
    for (unsigned map : {229U, 230U}) room(map);
    // Field TEXT map names follow the original 73 records. The shared
    // locations still use the game's selected English translation.
    const AdvanceText text(gba);
    for (unsigned map : {416U, 230U}) {
        const auto title = text.entry(0x1562 + gba[0x6e1880 + map * 33]);
        require(title.size() > 3 && title.size() < 35 &&
                read16(title, title.size() - 3) == 0x8fc4 && title.back() == 14);
        out.push_back(static_cast<std::uint8_t>(title.size() - 3));
        for (auto c : title.first(title.size() - 3))
            out.push_back(static_cast<std::uint8_t>(text.glyph(c)));
    }
    for (const auto& award : extract_advance_rare_items(gba)) {
        for (const auto* line : {&award.name, &award.description}) {
            require(!line->empty() && line->size() < 161);
            out.push_back(static_cast<std::uint8_t>(line->size()));
            out.insert(out.end(), line->begin(), line->end());
        }
    }
    require(hex(sha256(out)) == advance_den_hash);
    return out;
}

AdvanceDen decode_advance_den(ByteView data) {
    require(hex(sha256(data)) == advance_den_hash);
    auto take = [&](std::size_t n) {
        const auto part = slice(data, 0, n);
        data = data.subspan(n);
        return part;
    };
    AdvanceDen den{};
    for (auto& limit : den.landing) limit = read32(take(4), 0);
    const auto deck = take(8);
    den.deck = {read16(deck, 0), deck[2], deck[3]};
    den.entry = read32(deck, 4);
    for (auto& limit : den.shrine_landing) limit = read32(take(4), 0);
    const auto start = take(4);
    den.shrine_start = {read16(start, 0), start[2], start[3]};
    auto load = [&](AdvanceDen::Room& room) {
        room.startup = read32(take(4), 0);
        room.group = take(1).front();
        room.rate = take(1).front();
        room.tiles.resize(take(1).front());
        for (auto& tile : room.tiles) {
            const auto row = take(6);
            tile = {row[0], row[1], read32(row, 2)};
        }
        room.npcs.resize(take(1).front());
        for (auto& actor : room.npcs)
            std::ranges::copy(take(actor.size()), actor.begin());
        append(room.exits, take(7U * take(1).front()));
    };
    for (auto& room : den.rooms) load(room);
    for (auto& room : den.shrine) load(room);
    auto text = [&] {
        const auto bytes = take(take(1).front());
        return std::string(bytes.begin(), bytes.end());
    };
    den.title = text();
    den.shrine_title = text();
    for (auto& award : den.awards) award = {text(), text()};
    require(data.empty());
    return den;
}
} // namespace ff6
