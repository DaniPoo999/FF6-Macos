#include "ff6/optional_mods.hpp"
#include <algorithm>
#include <bit>

namespace ff6 {
namespace {
// These are selectors/coordinates in the two ROM formats, never artwork bytes.
constexpr std::array<unsigned, 9> monsters{9, 106, 171, 190, 286, 296, 355, 387, 409};
constexpr std::array<unsigned, 3> backgrounds{63, 64, 66};
struct Sign { unsigned bank, us_tile, jp_tile, count; };
constexpr std::array<Sign, 4> signs{{{7,119,119,2}, {10,226,227,2},
                                    {43,193,193,2}, {45,233,233,4}}};
constexpr std::size_t restoration_size = 28789;
constexpr std::string_view restoration_hash = "2c1924a495d97ec1747a303eabeb063b6ce89ad7cf9535fd46e6cfa3b8525502";
void record(Bytes& out, RestoredArtKind kind, unsigned identity, ByteView data) {
    append16(out, static_cast<std::uint16_t>(kind));
    append16(out, static_cast<std::uint16_t>(identity));
    append32(out, static_cast<std::uint32_t>(data.size()));
    append(out, data);
}
template<class F> void visit_records(ByteView bytes, F visit) {
    std::size_t cursor = 0;
    while (cursor < bytes.size()) {
        const auto header = slice(bytes, cursor, 8);
        const auto size = read32(header, 4);
        const auto data = slice(bytes, cursor + 8, size);
        visit(static_cast<RestoredArtKind>(read16(header, 0)), read16(header, 2), data);
        cursor += 8 + size;
    }
}
}
bool has_japanese_restoration_mod(const ContentPack& pack) {
    return std::ranges::find(pack.resources, japanese_restoration_resource, &Resource::id) !=
           pack.resources.end();
}
void verify_japanese_restoration(ByteView bytes) {
    if (bytes.size() != restoration_size || hex(sha256(bytes)) != restoration_hash)
        throw std::runtime_error("Invalid Japanese SNES artwork restoration resource");
}
void add_japanese_restoration_mod(ContentPack& pack, Bytes source_rom) {
    verify_canonical(pack);
    if (has_japanese_restoration_mod(pack))
        throw std::runtime_error("Japanese artwork restoration is already installed");
    if (source_rom.size() == rom_size + 512)
        source_rom.erase(source_rom.begin(), source_rom.begin() + 512);
    if (source_rom.size() != rom_size || hex(sha256(source_rom)) != japanese_snes_rom_hash)
        throw std::runtime_error("Artwork restoration requires an unmodified Final Fantasy VI "
                                 "(Japan) SNES ROM (optionally with a 512-byte copier header).");
    Bytes data;
    // MonsterGfxProp / MonsterStencil / MonsterGfx. Palettes are identical in the
    // two supplied revisions, so retain the US palette identities and colors.
    for (const auto identity : monsters) {
        const auto source = slice(source_rom, 0x127000 + identity * 5, 5);
        const bool large = (source[2] & 0x80U) != 0;
        const auto stencil = slice(source_rom,
            (large ? 0x12ac24U : 0x12a824U) + source[4] * (large ? 32U : 8U), large ? 32 : 8);
        unsigned count = 0;
        for (unsigned y = 0; y < (large ? 16U : 8U); ++y) {
            const auto row = large ? (unsigned{stencil[y*2]} << 8U) | stencil[y*2+1]
                                   : unsigned{stencil[y]};
            if (row == 0) break;
            count += static_cast<unsigned>(std::popcount(row));
        }
        const auto encoded = read16(source, 0);
        Bytes image{0, static_cast<std::uint8_t>(source[1] & 0x80U), source[2], source[3], 0};
        append(image, stencil);
        append(image, slice(source_rom, 0x297000 + (encoded & 0x7fffU) * 8,
                            count * ((encoded & 0x8000U) ? 24U : 32U)));
        record(data, RestoredArtKind::monster, identity, image);
    }
    // The Warring Triad tower is background art, not monster graphics. Keep the
    // English tilemaps/palettes; resolve JP compressed sources through its table.
    for (const auto identity : backgrounds) {
        const auto pointer = read24(source_rom, 0x271650 + identity * 3);
        if (pointer < 0xe7a9e7U || pointer >= 0xe96300U)
            throw std::runtime_error("Japanese background pointer outside graphics");
        const auto start = pointer - 0xc00000U;
        const auto tiles = decompress_lzss(slice(source_rom, start, read16(source_rom, start)), 8192);
        record(data, RestoredArtKind::background, identity, tiles);
    }
    // Copy only PUB signs, not whole regional banks. Town bank 10 has an extra
    // Japanese tile BEFORE the sign; its indices and later bank bases differ.
    // Zozo's battle background aliases the same field graphics as its town.
    const auto us_pointers = pack.get("map_graphics_map_gfx_ptr_bin");
    for (const auto sign : signs) {
        const auto jp_start = read24(source_rom, 0x1fda00 + sign.bank * 3) + sign.jp_tile * 32;
        const auto us_start = read24(us_pointers, sign.bank * 3) + sign.us_tile * 32;
        record(data, RestoredArtKind::field, us_start / 32,
               slice(source_rom, 0x1fdb00 + jp_start, sign.count * 32));
    }
    verify_japanese_restoration(data);
    pack.resources.push_back({std::string(japanese_restoration_resource), std::move(data)});
}
ByteView japanese_restored_art(const ContentPack& pack, RestoredArtKind kind, unsigned identity) {
    if (!has_japanese_restoration_mod(pack)) return {};
    ByteView result;
    visit_records(pack.get(japanese_restoration_resource), [&](auto type, auto id, auto data) {
        if (kind == type && identity == id) result = data;
    });
    return result;
}
std::vector<Tile> load_field_graphics_tiles(const ContentPack& pack, std::size_t offset,
                                           std::size_t length) {
    if (offset % 32 != 0 || length % 32 != 0)
        throw std::runtime_error("Field graphics must select complete tiles");
    auto tiles = decode_tiles(slice(pack.get("map_graphics_map_gfx_4bpp"), offset, length), 4);
    if (!has_japanese_restoration_mod(pack)) return tiles;
    visit_records(pack.get(japanese_restoration_resource), [&](auto kind, auto id, auto data) {
        if (kind != RestoredArtKind::field) return;
        const auto replacements = decode_tiles(data, 4);
        for (std::size_t i = 0; i < replacements.size(); ++i)
            if (id + i >= offset / 32 && id + i - offset / 32 < tiles.size())
                tiles[id + i - offset / 32] = replacements[i];
    });
    return tiles;
}
} // namespace ff6
