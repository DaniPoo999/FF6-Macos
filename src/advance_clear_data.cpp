#include "ff6/advance_clear.hpp"
#include "ff6/advance.hpp"
#include <bitset>

namespace ff6 {
namespace {
void require(bool ok) {
    if (!ok)
        throw std::invalid_argument("Invalid Advance clear-save data");
}
} // namespace

Bytes extract_advance_clear(ByteView gba) {
    require(gba.size() == advance_rom_size && read32(gba, 0x5204) == 0x087a0000);
    const auto e = gba.subspan(0x7a0000);
    // US Advance post-credits question, acceptance, party preparation and
    // Tower reset. Do not copy prompts, scripts, branches or addresses.
    auto call = [&](std::size_t p, std::size_t target) {
        require(e[p] == 0xb2 && read24(e, p + 1) == target);
    };
    call(0x33e23, 0x33e4f);
    call(0x33e4f, 0x33e5b);
    call(0x33e56, 0x33ea0);
    call(0x33e5e, 0x2ebea);
    call(0x33e91, 0x2ed27);
    call(0x33e95, 0x2ea75);
    require(e[0x33e2d] == 0xb6 && read24(e, 0x33e2e) == 0x33e35 &&
            e[0x33e37] == 0x6b && e[0x33e3f] == 0x67 && e[0x33e99] == 0x6c);
    Bytes out;
    const auto deck = read16(e, 0x33e38);
    append16(out, deck & 511U);
    out.push_back(e[0x33e3a]);
    out.push_back(e[0x33e3b]);
    out.push_back(wrap8((unsigned{deck} >> 12U) & 3U));
    append16(out, read16(e, 0x33e9a));
    out.push_back(e[0x33e9c]);
    out.push_back(e[0x33e9d]);
    out.push_back(e[0x33e9e]);
    require(e[0x33e5b] == 0x46 && e[0x33e62] == 0x3d && e[0x33e65] == 0x3f &&
            e[0x33e66] == e[0x33e63] && e[0x33e67] == e[0x33e5c] && e[0x33ea6] == 0xe5);
    out.push_back(e[0x33e5c]);
    out.push_back(e[0x33e63]);
    out.push_back(e[0x33ea7]);
    require(e[0x2ea75] == 0x8b && e[0x2ea81] == 0x8c && e[0x2ea8d] == 0x88);
    out.push_back(e[0x2ea77]);
    out.push_back(e[0x2ea83]);
    append16(out, read16(e, 0x2ea8f));

    // The full-party helper uses the first matching BE case, not slot order.
    std::bitset<14> actors;
    require(e[0x2ebf5] == 0xbe && e[0x2ebf6] == actors.size());
    for (unsigned i = 0; i < actors.size(); ++i) {
        const auto choice = read24(e, 0x2ebf7 + i * 3);
        const auto actor = choice >> 20U;
        const auto p = choice & 0x3ffffU;
        require(actor < actors.size() && !actors.test(actor) && e[p] == 0x3f &&
                e[p + 1] == actor && !e[p + 2]);
        actors.set(actor);
        out.push_back(wrap8(actor));
    }
    actors.reset();
    for (unsigned p = 0x33e68; p < 0x33e8f; p += 3) {
        require(e[p] == 0x3f && !e[p + 2] && e[p + 1] < actors.size());
        actors.set(e[p + 1]);
    }
    require(actors.count() == actors.size() - 1 && !actors.test(e[0x33e63]));
    auto flag = [&](std::size_t p) {
        const auto op = e[p];
        require(op >= 0xd0 && op <= 0xdd);
        const auto id = ((op - 0xd0U) / 2) * 256 + e[p + 1];
        append16(out, wrap16(id | (op % 2 ? 0U : 0x8000U)));
    };
    for (unsigned p = 0x33ea0; p < 0x33ee2; p += 2)
        if (p != 0x33ea6)
            flag(p);
    require(e[0x33ee2] == 0xc0 && (read16(e, 0x33ee3) & 0xc000U) == 0x8000U &&
            slice(e, read24(e, 0x33ee5), 1)[0] == 0xfe && e[0x33eec] == 0xfe);
    flag(0x33ee8);
    flag(0x33eea);
    append16(out, read16(e, 0x33ee3) & 0x3fffU);
    decode_advance_clear(out);
    return out;
}

AdvanceClear decode_advance_clear(ByteView data) {
    require(data.size() == 101 && hex(sha256(data)) == advance_clear_hash);
    AdvanceClear out{};
    auto location = [&](unsigned p) {
        return AdvanceClear::Location{read16(data, p), data[p + 2], data[p + 3], data[p + 4]};
    };
    out.destination = location(0);
    out.parent = location(5);
    out.party = data[10];
    out.leader = data[11];
    out.clear_flag = data[12];
    out.hp = data[13];
    out.mp = data[14];
    out.retain_status = read16(data, 15);
    std::size_t p = 17;
    for (auto& actor : out.release_priority)
        actor = data[p++];
    auto flag = [&]() {
        const auto encoded = read16(data, p);
        p += 2;
        return AdvanceClear::Flag{wrap16(encoded & 0x7fffU), (encoded & 0x8000U) != 0};
    };
    for (auto& entry : out.resets)
        entry = flag();
    for (auto& entry : out.conditional)
        entry = flag();
    out.skip_if = read16(data, p);
    return out;
}
} // namespace ff6
