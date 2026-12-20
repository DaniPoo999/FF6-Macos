#include "ff6/advance_animations.hpp"
#include "ff6/advance.hpp"
#include <algorithm>

namespace ff6 {
namespace {
using Tables = AdvanceAnimations;
constexpr std::size_t spells = 0x98a20, summons = 0x9a1ea;
constexpr std::size_t script_bank = 0x620000, entries = 0x6207b2, graphics = 0x63e81b;
constexpr std::size_t frame_bank = 0x670000, frames = 0x67e008, offsets = 0x67eed2;
constexpr std::size_t images = 0x6f9866, image_size = 128 * 32 + 16 * 2;
constexpr std::size_t script_count = std::tuple_size_v<decltype(Tables::entries)>;
constexpr std::size_t frame_count = 77;
// US script bank: the 25 adjacent added programs and their two shared
// summon subroutines. Preserve branch operands within their own bank.
constexpr std::size_t start = 0x33ea, end = 0x4143, calls = 0x7135, returns = 0x719b;
// US Advance 080D3B90/080D3CA4. The added weapons reuse sprite sheets,
// but their hand scripts can change the attacker priority before the swing.
constexpr std::size_t hand_count = std::tuple_size_v<decltype(Tables::weapon_entries)>;
constexpr std::size_t hand_calls = 0x8d65, hand_returns = 0x8dbf;
constexpr std::size_t swings = 0x9935, swings_end = 0x9caa;
constexpr std::size_t resource_size = 11 * 15 + script_count * (6 + 2) +
    (frame_count + 1) * 2 + (offsets - frames) + (end - start) + (returns - calls) + 4 * image_size +
    hand_count * 2 + (hand_returns - hand_calls) + (swings_end - swings);
static_assert(spells + 406 * 15 == summons);
static_assert(graphics + 677 * 6 == 0x63f7f9);
static_assert(images + 4 * image_size == 0x6fd8e6);

void require(bool ok) {
    if (!ok) throw std::invalid_argument("Invalid Advance animation data");
}

// The GBA tile indices differ from the US SNES ones. The selected pixels,
// flip bits and palette colors are identical after resolving the indices.
// Verify the GBA side here and share the native art. The two-ROM test
// independently compares every selected pixel against the US planar tiles.
void verify_shared_art(ByteView gba, const Tables& data) {
    Bytes art;
    append(art, slice(gba, 0x6e6000, 240 * 16));
    for (std::size_t i = 0; i < script_count; ++i) {
        const auto& row = data.graphics[i];
        const auto layer_uses = [&](unsigned layer) {
            return std::ranges::any_of(data.definitions, [&](const auto& action) {
                return (read16(action, 2 * layer) & 0x7fffU) == Tables::first_script + i;
            });
        };
        // US Advance 080D53E4 tests the graphics flag on every overlay load.
        const bool two = (row[0] & 0x80U) != 0;
        const auto group = unsigned{row[1]} + ((row[0] & 64U) << 2U);
        const auto count = layer_uses(1) ? 160U : 128U;
        const auto directory = two ? 0x64c244U : 0x750000U;
        const auto pixels = two ? 0x640f04U : 0x650858U;
        require(group * 32 + count <= (two ? 4096U : 12288U));
        for (unsigned j = 0; j < count; ++j) {
            const auto entry = read16(gba, directory + 64 * group + j * 2);
            const auto tile = entry & 0x3fffU;
            require(tile < (two ? 1434U : 4881U));
            append16(art, static_cast<std::uint16_t>(entry & 0xc000U));
            append(art, slice(gba, pixels + 32 * tile, 32));
        }
    }
    require(hex(sha256(art)) == "48981a79b9196d4edca918c54e377c965e9278b8c7aa543159ab104eea5f82ae");
}
} // namespace

Bytes extract_advance_animations(ByteView gba) {
    require(gba.size() == advance_rom_size);
    auto address = [&](std::size_t literal, std::size_t target) {
        require(read32(gba, literal) == 0x08000000U + target);
    };
    // US action property readers use separate spell and summon indices.
    address(0xd38ec, spells);
    address(0xd3784, summons);
    address(0x9e100, entries);
    address(0x9e124, script_bank);
    address(0xd52fc, graphics);
    address(0xd4ec0, offsets);
    address(0xd55b8, 0x750000);
    address(0xd5748, 0x64c244);
    address(0x144798, 0x650858);
    address(0xd5744, 0x640f04);
    address(0xd32f0, 0x6e6000);
    // Supplemental image loaders and the palette readers for each one.
    address(0x147214, images);
    address(0xea414, images + image_size);
    address(0x1471e0, images + 2 * image_size);
    address(0x147248, images + 3 * image_size);
    address(0xea724, images + 4096);
    address(0xea408, images + image_size + 4096);
    address(0xea63c, images + 2 * image_size + 4096);
    address(0xea534, images + 3 * image_size + 4096);
    Bytes out;
    out.reserve(resource_size);
    append(out, slice(gba, spells + 54 * 15, 3 * 15));
    append(out, slice(gba, summons + 27 * 15, 8 * 15));
    append(out, slice(gba, graphics + Tables::first_script * 6, script_count * 6));
    const auto index = entries + Tables::first_script * 2;
    require(read16(gba, index + script_count * 2) == end);
    append(out, slice(gba, index, script_count * 2));
    // D4D52/D4D70 use a second frame directory beyond the common frames.
    // Its last frame runs up to the directory itself.
    for (std::size_t i = 0; i < frame_count; ++i) {
        const auto pos = frame_bank + read16(gba, offsets + i * 2);
        require(pos >= frames && pos < offsets);
        append16(out, static_cast<std::uint16_t>(pos - frames));
    }
    append16(out, offsets - frames);
    append(out, slice(gba, frames, offsets - frames));
    append(out, slice(gba, script_bank + start, end - start));
    append(out, slice(gba, script_bank + calls, returns - calls));
    append(out, slice(gba, images, 4 * image_size));
    append(out, slice(gba, entries, hand_count * 2));
    append(out, slice(gba, script_bank + hand_calls, hand_returns - hand_calls));
    append(out, slice(gba, script_bank + swings, swings_end - swings));
    verify_shared_art(gba, decode_advance_animations(out));
    return out;
}

AdvanceAnimations decode_advance_animations(ByteView data) {
    // Pin the reviewed data language, including internal branch tables.
    require(data.size() == resource_size && hex(sha256(data)) == advance_animations_hash);
    Tables result;
    auto take = [&](std::size_t n) {
        require(n <= data.size());
        const auto part = data.first(n);
        data = data.subspan(n);
        return part;
    };
    for (auto& action : result.definitions) {
        std::ranges::copy(take(action.size()), action.begin());
        for (unsigned index : {0U, 2U, 4U, 11U}) {
            const auto selection = read16(action, index);
            if (selection == 0xffff) continue;
            const auto script = selection & 0x7fffU;
            require(script >= Tables::first_script && script < Tables::first_script + script_count);
        }
    }
    for (auto& row : result.graphics) {
        std::ranges::copy(take(row.size()), row.begin());
        const auto first = read16(row, 2);
        const auto count = row[0] & 63U;
        require(count && first + count <= Tables::first_frame + frame_count);
    }
    for (auto& entry : result.entries) {
        entry = read16(take(2), 0);
        require(entry >= start && entry + 2U < end);
    }
    for (std::size_t i = 0; i <= frame_count; ++i) {
        const auto at = read16(take(2), 0);
        require(at % 2 == 0 && at <= offsets - frames);
        result.frame_offsets.push_back(at);
    }
    require(result.frame_offsets.front() == 0 && result.frame_offsets.back() == offsets - frames);
    append(result.frame_data, take(offsets - frames));
    result.programs.resize(start);
    append(result.programs, take(end - start));
    result.programs.resize(calls);
    append(result.programs, take(returns - calls));
    for (auto& image : result.summon_images)
        append(image, take(image_size));
    for (auto& entry : result.weapon_entries) {
        const auto address = read16(take(2), 0);
        if (address >= swings && address < swings_end)
            entry = address;
    }
    result.programs.resize(hand_calls);
    append(result.programs, take(hand_returns - hand_calls));
    result.programs.resize(swings);
    append(result.programs, take(swings_end - swings));
    require(data.empty());
    return result;
}
} // namespace ff6
