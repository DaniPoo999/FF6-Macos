#include "ff6/advance_den_maps.hpp"
#include "ff6/advance.hpp"
#include "ff6/codecs.hpp"
#include <algorithm>

namespace ff6 {
namespace {
constexpr std::size_t row_size = 33;
constexpr std::size_t first_layout = 350;
constexpr std::size_t layout_count = 39;
constexpr std::size_t row_count = 18;
constexpr std::size_t rows_size = row_count * row_size;
constexpr std::size_t style_size = 4; // Three composition masks and a layer-order flag.
constexpr std::size_t composition_size = row_count * style_size;
constexpr std::size_t directory_size = (layout_count + 1) * 3;
void require(bool valid) {
    if (!valid)
        throw std::invalid_argument("Invalid Advance field map data");
}

// US Advance 08015D3C initializes the three masks from the field style.
// 0813C314 then runs the room initializer at 0813AE48. Resolve its overrides
// here so the native renderer only consumes ordinary field composition data.
void append_composition(Bytes& out, ByteView gba, std::size_t id, unsigned style) {
    require(style < 19);
    const auto at = out.size();
    append(out, slice(gba, 0x1ce28 + style * 3, 3));
    out.push_back(0);
    if (id > 420) return;
    const auto handler = read32(gba, 0x13ae88 + (id - 6) * 4);
    if (handler == 0x0813b5a8) {
        // Water overlays the scenery and actors below it.
        require(gba[0x13b5ad] == 0x20 && gba[0x13b5b3] == 0x20);
        out[at + 2] = gba[0x13b5ac];
        out[at] = gba[0x13b5b2];
        // 0813B76A places both low terrain layers behind the water,
        // which shares priority with (and therefore loses to) the party.
        require(gba[0x13b76d] == 0x20 && gba[0x13b773] == 0x20);
        out[at + 3] = gba[0x13b76c] > gba[0x13b772];
    } else if (handler == 0x0813b658) {
        // The Shrine clears both the second screen and the blend operation.
        require(gba[0x13b65b] == 0x22);
        out[at + 2] = out[at] = gba[0x13b65a];
    } else {
        require(handler == 0x0813b7c2);
    }
}
} // namespace

Bytes extract_advance_den_maps(ByteView gba) {
    // US Advance 08017C9C selects the normal 33-byte field record.
    // 0801BA90 and 0801BAB4 select the 24-bit offset directory and the
    // compressed tilemaps. Preserve just its extra rows and end marker.
    constexpr std::size_t properties = 0x6e1880, directory = 0x7ff3fc, payload = 0x548446;
    require(gba.size() == advance_rom_size &&
            read32(gba, 0x17c9c) == 0x08000000 + properties &&
            read32(gba, 0x1ba90) == 0x08000000 + directory &&
            read32(gba, 0x1bab4) == 0x08000000 + payload);
    const auto offsets = slice(gba, directory + 3 * first_layout, directory_size);
    const auto begin = read24(offsets, 0), end = read24(offsets, layout_count * 3);
    require(begin < end && end <= gba.size() - payload);
    Bytes out;
    append(out, slice(gba, properties + 415 * row_size, 16 * row_size));
    append(out, slice(gba, properties + 229 * row_size, 2 * row_size));
    append(out, offsets);
    append(out, slice(gba, payload + begin, end - begin));
    for (std::size_t row = 0; row < row_count; ++row) {
        const auto id = row < 16 ? 415 + row : 229 + (row - 16);
        append_composition(out, gba, id, out[row * row_size + 32]);
    }
    require(hex(sha256(out)) == advance_den_maps_hash);
    return out;
}

AdvanceDenMap decode_advance_den_map(ByteView resource, std::uint16_t identity) {
    require(is_advance_extra_map(identity) && hex(sha256(resource)) == advance_den_maps_hash);
    const auto row = identity >= 415 ? identity - 415U : 16U + identity - 229U;
    const auto properties = slice(resource, row_size * row, row_size);
    const auto offsets = slice(resource, rows_size, directory_size);
    const auto payload = resource.first(resource.size() - composition_size)
                             .subspan(rows_size + directory_size);
    const auto base = read24(offsets, 0);
    AdvanceDenMap result;
    std::ranges::copy(properties, result.properties.begin());
    const auto style = slice(resource.last(composition_size), row * style_size, style_size);
    std::ranges::copy(style.first(3), result.composition.begin());
    result.background3_below_actors = style[3] != 0;
    const auto layers = read32(properties, 13);
    for (unsigned layer = 0; layer < result.layouts.size(); ++layer) {
        const auto id = (layers >> (layer * 10U)) & 1023U;
        if (!id) continue;
        require(id >= first_layout && id < first_layout + layout_count);
        const auto at = 3 * (id - first_layout);
        const auto start = read24(offsets, at), end = read24(offsets, at + 3);
        require(start >= base && end > start && end - base <= payload.size());
        result.layouts[layer] = decompress_lzss(slice(payload, start - base, end - start), 8192);
    }
    return result;
}
} // namespace ff6
