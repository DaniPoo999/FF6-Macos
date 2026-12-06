#include "ff6/title_mod.hpp"
#include "ff6/optional_mods.hpp"
#include <algorithm>
#include "rom-materials/title_tile_adjustments.macros.inc"

namespace ff6 {
namespace {
CutscenePalette colors(ByteView bytes) {
    CutscenePalette result{};
    for (unsigned i = 0; i < result.size(); ++i)
        result[i] = read16(bytes, i * 2) & 0x7fffU;
    return result;
}
RasterCell cell(std::uint16_t word, unsigned layer) {
    return {word & 1023U, (word >> 10U) & 7U,
            static_cast<std::uint16_t>(layer == 0 ? ((word & 8192U) ? 11 : 7)
                                     : layer == 1 ? ((word & 8192U) ? 10 : 6)
                                                  : ((word & 8192U) ? 3 : 1)),
            (word & 16384U) != 0, (word & 32768U) != 0};
}
}
std::optional<TitleArtwork> apply_optional_title_art(const ContentPack& pack, TitleAssets& assets) {
    if (!has_japanese_title_mod(pack))
        return std::nullopt;
    verify_optional_mods(pack);
    const auto mod = pack.get(japanese_title_resource);
    const auto graphics = mod.first(0x3110);
    const auto parameters = mod.last(14);
    TitleArtwork art{};
    art.initial = colors(mod.subspan(0x329e, 32));
    art.illustration = colors(mod.subspan(0x315e, 32));
    art.height = parameters[4];
    art.reveal_rows = parameters[5] / 4;
    art.fade_period = parameters[6];
    art.band_end = parameters[7];
    art.underline_start = parameters[8];
    art.underline_rows = parameters[9];
    for (unsigned i = 0; i < assets.palettes.size(); ++i)
        assets.palettes[i] = colors(mod.subspan(0x317e + i * 32, 32));

    // JP LoadTitleGfx: replace only the title pools; town, clouds and lightning
    // retain their US assets. Physical offsets below address reviewed graphics.
    const auto logo_tiles = decode_tiles(graphics.subspan(0x8ce0 - 0x7930, 0xc00), 4);
    std::copy(logo_tiles.begin(), logo_tiles.end(), assets.backgrounds[0].tiles.begin() + 896);
    Bytes effects(256 * 32);
    std::ranges::copy(graphics.subspan(0x7af0 - 0x7930, 0x6b0), effects.begin());
    std::ranges::copy(graphics.subspan(0x8360 - 0x7930, 0x800), effects.begin() + 128 * 32);
    assets.backgrounds[1].tiles = decode_tiles(effects, 4);
    assets.backgrounds[2].tiles = decode_tiles(effects, 2);
    const auto objects = decode_tiles(graphics.subspan(0x98e0 - 0x7930, 0x1160), 4);
    std::copy(objects.begin(), objects.end(), assets.sprite_tiles.begin() + 256);
    auto& town = assets.backgrounds[0].cells;
    const auto blank = cell(read16(parameters, 10), 0);
    for (unsigned y = 0; y < 64; ++y)
        std::fill_n(town.begin() + y * 64 + 32, 32, blank);
    for (unsigned i = 0; i < 192; ++i) {
        const auto word = wrap16(read16(graphics, 0x8b60 - 0x7930 + i * 2) +
                                 unsigned{read16(parameters, 12)});
        const auto decoded = cell(word, 0);
        if (i < 160)
            town[(8 + i / 32) * 64 + 32 + i % 32] = decoded;
        else
            art.underline[i - 160] = decoded;
    }
    for (unsigned layer = 1; layer < 3; ++layer) {
        auto& cells = assets.backgrounds[layer].cells;
        std::fill(cells.begin(), cells.end(), cell(0, layer));
        for (unsigned i = 0; i < 224; ++i) {
            const unsigned offset = layer == 1 ? 0x81a0U - 0x7930U : 0U;
            const auto adjustment = layer == 1 ? static_cast<unsigned>(FF6_ROM_VALUE_TITLE_TILE_ADJUSTMENTS_1)
                                               : static_cast<unsigned>(FF6_ROM_VALUE_TITLE_TILE_ADJUSTMENTS_2);
            cells[256 + i] = cell(wrap16(read16(graphics, offset + i * 2) + adjustment), layer);
        }
    }
    assets.legal_text.clear();
    const auto descriptors = mod.subspan(0x3110, 78);
    std::size_t cursor = 0;
    for (unsigned group = 0; group < 2; ++group) {
        const auto count = slice(descriptors, cursor++, 1)[0];
        for (unsigned i = 0; i < count; ++i) {
            const auto item = slice(descriptors, cursor, 4);
            cursor += 4;
            const unsigned side = (item[0] & 128U) ? 32 : 16;
            const unsigned first = item[2] + ((item[3] & 1U) * 256U);
            art.sprite_palettes[group] = ((item[3] >> 1U) & 7U) + 8U;
            RasterSprite sprite;
            sprite.x = wrap8((item[0] & 127U) + parameters[group * 2]);
            sprite.y = wrap8(item[1] + parameters[group * 2 + 1]);
            sprite.width = sprite.height = static_cast<std::uint16_t>(side);
            constexpr std::array<std::uint16_t, 4> depths{2, 5, 8, 12};
            sprite.depth = depths[(item[3] >> 4U) & 3U];
            sprite.flip_x = (item[3] & 64U) != 0;
            sprite.flip_y = (item[3] & 128U) != 0;
            sprite.pixels.resize(side * side);
            for (unsigned y = 0; y < side; ++y)
                for (unsigned x = 0; x < side; ++x) {
                    const auto tile = (first & ~15U) + ((first + x / 8) & 15U) + (y / 8) * 16;
                    sprite.pixels[y * side + x] = assets.sprite_tiles.at(tile)[(y % 8) * 8 + x % 8];
                }
            assets.legal_text.push_back(std::move(sprite));
        }
        if (group == 0)
            assets.first_legal_group_size = assets.legal_text.size();
    }
    return art;
}
} // namespace ff6
