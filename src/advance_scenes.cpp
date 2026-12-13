#include "ff6/advance_scenes.hpp"
#include "ff6/advance.hpp"
#include <algorithm>
#include <array>

namespace ff6 {
namespace {
struct Fragment {
    std::uint32_t start, end;
};
// Field dispatch uses bank-relative offsets. Keep the case table and its
// party-selector subroutines together so branches and object scripts retain
// their original destinations. The intervening events are unrelated.
constexpr Fragment fragments[]{
    {0x2e604, 0x31357}, // Den and Shrine startups, party setup, exits, puzzles and awards
    {0x31361, 0x31362}, // ordinary empty return
    {0x313ea, 0x313f8}, // Jidoor rumor availability
    {0x313fb, 0x3140f}, // rumor and auction helper return
    {0x3147d, 0x31498}, // auction chest
    {0x318be, 0x3192f}, // refund partial payment when the final bid fails
    {0x31c07, 0x31df2}, // additional World of Ruin auction lot
    {0x3272a, 0x327b4}, // arena, return, reward
    {0x32856, 0x32be7}, // port, deck, desert rumor and reward
    {0x32c1c, 0x32cd6}, // party composition and selectors
    {0x32d57, 0x32d6b}, // reunite and display party
    {0x32dc8, 0x33478}, // Shrine attendant, return, rounds and award
    {0x468fc, 0x4690b}, // Coliseum reward visibility after an unrelated NPC redirect
};
// Only the exterior startup overlaps the tail of the SNES script.
// Its branches leave the fragment. Place it in the gap after the empty return.
constexpr Fragment exterior{0x2e5e4, 0x2e604};
constexpr unsigned relocated = 0x31362;
constexpr unsigned exterior_size = exterior.end - exterior.start;
constexpr std::uint32_t chains = std::end(fragments)[-1].end;
constexpr std::array<std::uint16_t, 6> startup_maps{74, 284, 198, 413, 11, 199};
constexpr std::array<std::uint32_t, startup_maps.size()> supplemental{
    0x32856, 0x32b86, 0x313ea, 0x468fc, 0x2ed9a, 0x2ea12};
constexpr unsigned chain_size = 9;
void require(bool ok) {
    if (!ok) throw std::invalid_argument("Invalid Advance field scene data");
}
void call(Bytes& program, std::uint32_t entry) {
    require(entry < program.size());
    program.push_back(0xb2);
    append16(program, wrap16(entry));
    program.push_back(wrap8(entry >> 16U));
}
} // namespace

Bytes extract_advance_scenes(ByteView rom) {
    require(rom.size() == advance_rom_size);
    const auto origin = read32(rom, 0x4addc);
    require(origin == 0x087a0000 && read32(rom, 0x5204) == origin);
    const auto script = rom.subspan(origin - 0x08000000U);
    Bytes out;
    for (const auto& fragment : fragments)
        append(out, slice(script, fragment.start, fragment.end - fragment.start));
    append(out, slice(script, exterior.start, exterior_size));
    require(hex(sha256(out)) == advance_scenes_hash);
    return out;
}

std::uint32_t advance_scene_startup(std::uint32_t offset) {
    return offset == exterior.start ? relocated : offset;
}

bool advance_scene_address(std::uint32_t offset) {
    return std::ranges::any_of(fragments, [=](auto f) {
        return offset >= f.start && offset < f.end;
    }) || (offset >= relocated && offset < relocated + exterior_size) ||
           (offset >= chains && offset < chains + startup_maps.size() * chain_size);
}

std::uint32_t advance_startup_chain(std::uint16_t map) {
    for (unsigned i = 0; i < startup_maps.size(); ++i)
        if (startup_maps[i] == map) return chains + chain_size * i;
    throw std::invalid_argument("No supplemental startup for field map");
}

void append_advance_scenes(Bytes& program, ByteView records, ByteView startups) {
    require(hex(sha256(records)) == advance_scenes_hash);
    const auto original_size = program.size();
    require(original_size == 189934);
    for (const auto& f : fragments) {
        program.resize(f.start, 0xff);
        const auto count = f.end - f.start;
        append(program, records.first(count));
        records = records.subspan(count);
    }
    require(records.size() == exterior_size && program[relocated] == 0xff);
    std::ranges::copy(records, program.begin() + relocated);
    const auto redirect = [&](unsigned operand, unsigned expected, unsigned target) {
        require(read24(program, operand) == expected && target < program.size());
        for (unsigned i = 0; i < 3; ++i)
            program[operand + i] = wrap8(target >> (8U * i));
    };
    // Both editions use B7 condition 40 followed by the shared defeat path.
    constexpr auto check = 0x5ea9U;
    require(program[check] == 0xb7 && program[check + 1] == 0x40);
    for (const auto call_at : {0x2f5bbU, 0x2f63cU, 0x2fab0U, 0x2fc80U, 0x3027aU,
                               0x3033fU, 0x30870U, 0x30fe4U, 0x31000U, 0x3101cU,
                               0x31038U, 0x31054U, 0x31197U, 0x31266U, 0x3129eU,
                               0x32751U, 0x32ad6U}) {
        require(program[call_at] == 0xb2);
        redirect(call_at + 1, 0x31357, check);
    }

    // The projected rounds in advance_events validate each of the 128
    // calls. Bind the same shared loss check after direct and paired fights.
    unsigned checks = 0;
    for (unsigned at = 0x32fca; at + 4 <= 0x33478; ++at) {
        if (program[at] != 0xb2 || read24(program, at + 1) != 0x31357) continue;
        redirect(at + 1, 0x31357, check);
        ++checks;
    }
    require(checks == 128);

    // CB/4ECC and Advance +31498 select the World of Ruin pool after
    // identical admission and seating. Keep the existing usher and all
    // ordinary lots. The Advance lot rolls BD *before* checking the flags.
    constexpr auto ordinary = 0x155b0U;
    require(program[0x14ecc] == 0xc0 && read16(program, 0x14ecd) == 0x80a4 &&
            program[ordinary] == 0xbd && program[0x31c07] == 0xbd && program[0x31c0b] == 0xc1);
    redirect(0x14ecf, ordinary, 0x31c07);
    redirect(0x31c08, 0x31df2, ordinary);
    redirect(0x31c10, 0x31df2, ordinary);

    // US Advance 0801522C runs the map's original initialization first.
    for (unsigned i = 0; i < startup_maps.size(); ++i) {
        const auto base = read24(startups, startup_maps[i] * 3U);
        require(base < original_size && program.size() == advance_startup_chain(startup_maps[i]));
        call(program, base);
        call(program, supplemental[i]);
        program.push_back(0xfe);
    }

    // US Advance 0800B7A2 calls the tablet scene after granting Crusader.
    // Replace just the sound and grant with a call. Keep the existing
    // notice, dragon check and control-restoring 3A/FE in place.
    constexpr auto sound = 0x22042U;
    require(program[0x2203f] == 0x4b && program[sound] == 0xf4 &&
            program[0x22044] == 0x86 && program[0x22045] == 54 + 15 &&
            program[0x22046] == 0x3a && program[0x22047] == 0xfe);
    const auto grant = static_cast<std::uint32_t>(program.size());
    const Bytes original(program.begin() + sound, program.begin() + sound + 4);
    append(program, original);
    call(program, 0x2ea66);
    program.push_back(0xfe);
    program[sound] = 0xb2;
    for (unsigned i = 0; i < 3; ++i)
        program[sound + 1 + i] = wrap8(grant >> (8U * i));
}
} // namespace ff6
