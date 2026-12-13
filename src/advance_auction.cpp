#include "ff6/advance_auction.hpp"
#include "ff6/advance.hpp"
#include <algorithm>

namespace ff6 {
namespace {
void require(bool valid) {
    if (!valid)
        throw std::invalid_argument("Invalid Advance auction projection");
}
} // namespace

Bytes extract_advance_auction(ByteView rom) {
    // US Advance supplemental NPC, tile and startup tables. The event operands
    // select the appended actor slots and persistent bits used by this quest.
    require(rom.size() == advance_rom_size && read32(rom, 0x261bc) == 0x08030dee &&
            read32(rom, 0x261ec) == 11 && read32(rom, 0x10870) == 0x080303ac &&
            read32(rom, 0x15364) == 0x0803123a && read32(rom, 0x17c9c) == 0x086e1880 &&
            read32(rom, 0x108ac) == 0x087a0000);
    const auto script = rom.subspan(0x7a0000);
    Bytes out;
    const auto actor = [&](std::size_t row, std::size_t hide) {
        require(script[hide] == 0x42);
        append(out, slice(rom, row, 11));
        out.push_back(script[hide + 1]);
    };
    actor(0x3117f, 0x313f3);
    actor(0x311a0, 0x46905);
    append(out, slice(rom, 0x30acc, 8));
    append(out, slice(rom, 0x3128e, 6));
    const auto map = read16(rom, 0x30acc);
    append(out, slice(rom, 0x6e1880 + 33U * map, 33));
    for (const auto offset : {0x31404U, 0x31defU, 0x32770U}) {
        require(script[offset] == 0xe5);
        out.push_back(script[offset + 1]);
    }
    (void)decode_advance_auction(out);
    return out;
}

AdvanceAuction decode_advance_auction(ByteView resource) {
    require(resource.size() == 74 && hex(sha256(resource)) == advance_auction_hash);
    AdvanceAuction result{};
    for (auto& actor : result.actors) {
        std::ranges::copy(resource.first(9), actor.npc.begin());
        actor.map = read16(resource, 9);
        actor.slot = resource[11];
        resource = resource.subspan(12);
    }
    result.arena = read16(resource, 0);
    result.x = resource[2];
    result.y = resource[3];
    result.trigger = read32(resource, 4);
    require(read16(resource, 8) == result.arena);
    result.startup = read32(resource, 10);
    std::ranges::copy(resource.subspan(14, 33), result.properties.begin());
    result.flags = {resource[47], resource[48], resource[49]};
    return result;
}
} // namespace ff6
