#include "ff6/advance_graphics.hpp"
#include "ff6/advance.hpp"
#include <algorithm>
#include <bit>

namespace ff6 {
namespace {
// US 11E138 adds 36 for enemy IDs above 383. Four new summon images fit
// directly before that range. The 11D3E4 and 11D918 loaders share 6-byte
// records. No addresses from the cartridge are serialized.
constexpr std::size_t directory = 0x6e7004, palettes = 0x6e7ad0, stencils = 0x6eaa90;
constexpr std::size_t pixels = 0x58ff64, first = 416, end = 459;
constexpr std::size_t overlap = 0x5fc120;
constexpr std::uint8_t shared_image = 0xff;
constexpr std::size_t monster_begin = first + std::tuple_size_v<decltype(AdvanceGraphics::summons)>;
static_assert(first + std::tuple_size_v<decltype(AdvanceGraphics::summons)> +
              std::tuple_size_v<decltype(AdvanceGraphics::monsters)> == end);

void require(bool ok) {
    if (!ok)
        throw std::invalid_argument("Invalid Advance monster graphic");
}

std::size_t shape(MonsterGraphic& image, std::uint8_t flags, ByteView stencil) {
    require(flags < 4);
    const bool large = flags & 1;
    image.stencil_extent = large ? 16 : 8;
    unsigned combined = 0;
    std::size_t tiles = 0;
    for (unsigned y = 0; y < image.stencil_extent; ++y) {
        const auto row = large ? read16(stencil, 2 * y)
                               : static_cast<std::uint16_t>(unsigned{stencil[y]} << 8);
        if (!row)
            continue;
        require(y == image.dimensions.height);
        image.stencil[y] = row;
        ++image.dimensions.height;
        combined |= row;
        tiles += static_cast<unsigned>(std::popcount(row));
    }
    require(combined);
    image.dimensions.width = static_cast<std::uint8_t>(16 - std::countr_zero(combined));
    return tiles;
}

// Compare the cartridge's own base and extension banks. Several different
// monsters share tiles and a stencil, so also require every visible color.
// The transparent entry and the location of the palette are immaterial.
std::optional<std::uint16_t> shared_monster(ByteView gba, std::size_t graphic) {
    const auto row = slice(gba, directory + 6 * graphic, 6);
    const auto colors = [&](ByteView record) {
        return slice(gba, palettes + (read16(record, 2) & 0xfff0U) + 2,
                     (record[2] & 2) ? 14 : 30);
    };
    std::optional<std::uint16_t> match;
    for (std::uint16_t id = 0; id < 384; ++id) {
        const auto base = slice(gba, directory + 6 * id, 6);
        if (read16(row, 0) != read16(base, 0) || read16(row, 4) != read16(base, 4) ||
            (row[2] & 15) != (base[2] & 15) || !std::ranges::equal(colors(row), colors(base)))
            continue;
        require(!match);
        match = id;
    }
    return match;
}

MonsterGraphic read_image(ByteView& data) {
    const auto take = [&](std::size_t n) {
        require(n <= data.size());
        const auto bytes = data.first(n);
        data = data.subspan(n);
        return bytes;
    };
    MonsterGraphic image;
    const auto flags = take(1).front();
    const auto count = shape(image, flags, take((flags & 1) ? 32 : 8));
    const unsigned colors = (flags & 2) ? 8 : 16;
    for (unsigned i = 0; i < colors; ++i) {
        image.colors[i] = read16(take(2), 0);
        require(image.colors[i] <= 0x7fff);
    }
    // Even the eight-color images are packed as 4bpp, low nibble first.
    image.packed_tiles.resize(count);
    for (auto& tile : image.packed_tiles) {
        const auto src = take(32);
        for (unsigned i = 0; i < src.size(); ++i) {
            require(colors == 16 || !(src[i] & 0x88));
            tile[2 * i] = src[i] & 15;
            tile[2 * i + 1] = src[i] >> 4;
        }
    }
    return image;
}
} // namespace

AdvanceGraphics decode_advance_graphics(ByteView data) {
    AdvanceGraphics result;
    for (auto& sprite : result.summons)
        sprite = read_image(data);
    for (std::size_t i = 0; i < result.monsters.size(); ++i) {
        require(!data.empty());
        if (data.front() == shared_image) {
            require(data.size() >= 3 && read16(data, 1) < 384);
            result.shared_monsters[i] = read16(data, 1);
            data = data.subspan(3);
        } else {
            result.monsters[i] = read_image(data);
        }
    }
    for (auto& sprite : result.other_summons)
        sprite = read_image(data);
    require(data.size() == result.monsters.size() * 3);
    for (std::size_t i = 0; i < result.monsters.size(); ++i) {
        const auto palette = read16(data, 2 * i);
        require(palette < (stencils - palettes) / 16);
        // Native palettes occupy a 10-bit namespace. Distinct palettes must
        // stay distinct even in mixed formations with the same numeric keys.
        result.monsters[i].palette_identity = static_cast<std::uint16_t>(1024 + palette);
        result.monsters[i].dimensions.overlap_y = data[2 * result.monsters.size() + i];
    }
    return result;
}

Bytes extract_advance_graphics(ByteView gba) {
    require(gba.size() == advance_rom_size);
    require(read32(gba, 0x11e148) == 383 && gba[0x11e140] == 36);
    require(read32(gba, 0x11d44c) == 0x08000000U + directory &&
            read32(gba, 0x11d450) == 0x08000000U + stencils &&
            read32(gba, 0x11d4d8) == 0x08000000U + pixels);
    require(read16(gba, directory - 4) == end &&
            directory + read16(gba, directory - 2) == palettes);
    Bytes out;
    const auto copy = [&](std::size_t start, std::size_t size, std::size_t limit) {
        require(start < limit && size <= limit - start);
        const auto block = slice(gba, start, size);
        out.insert(out.end(), block.begin(), block.end());
        return block;
    };
    const auto write_image = [&](std::size_t i) {
        const auto record = slice(gba, directory + i * 6, 6);
        const auto attributes = read16(record, 2);
        const auto flags = static_cast<std::uint8_t>(attributes & 15);
        out.push_back(flags);
        const auto stencil = copy(stencils + read16(record, 4), (flags & 1) ? 32 : 8, 0x6eb5b0);
        MonsterGraphic image;
        const auto tiles = shape(image, flags, stencil);
        copy(palettes + (attributes & 0xfff0U), (flags & 2) ? 16 : 32, stencils);
        copy(pixels + 16U * read16(record, 0), tiles * 32, 0x5d0000);
    };
    for (std::size_t i = first; i < monster_begin; ++i)
        write_image(i);
    for (std::size_t i = monster_begin; i < end; ++i) {
        if (const auto shared = shared_monster(gba, i)) {
            out.push_back(shared_image);
            append16(out, *shared);
        } else {
            write_image(i);
        }
    }
    write_image(76);
    write_image(415);
    constexpr std::size_t count = std::tuple_size_v<decltype(AdvanceGraphics::monsters)>;
    for (std::size_t i = end - count; i < end; ++i)
        append16(out, static_cast<std::uint16_t>(read16(gba, directory + i * 6 + 2) >> 4));
    // DF6F0 reads by monster ID, independent of the graphic directory.
    require(read32(gba, 0xdf744) == 0x08000000U + overlap);
    append(out, slice(gba, overlap + 384, count));
    require(hex(sha256(out)) == advance_graphics_hash);
    return out;
}
} // namespace ff6
