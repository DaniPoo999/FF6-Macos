#include "ff6/battle_actor_background.hpp"
#include <algorithm>
#include <stdexcept>

namespace ff6 {
namespace {
void require(bool ok, const char* why) {
    if (!ok)
        throw std::invalid_argument(why);
}
} // namespace
const Tile& battle_character_background_tile(const BattlePublishedCharacterFrames& frames,
                                             unsigned tile) {
    require(tile < 32, "Character background references an unowned published tile");
    // UpdateCharGfxBuf publishes pairs 0/1, 4/5 in the upper row and pairs
    // 2/3, 6/7 in the lower row. TfrCharGfx preserves this interleaving.
    const unsigned column = tile & 15U;
    return frames[column / 4][(column & 1U) + ((column & 2U) ? 4U : 0U) + (tile >= 16 ? 2U : 0U)];
}
const Tile& battle_actor_background_tile(const BattlePublishedCharacterFrames& frames,
    const BattlePublishedStatusTiles& statuses, unsigned tile) {
    require(tile < 64, "Actor background references an unowned published tile");
    return tile < 32 ? battle_character_background_tile(frames, tile) : statuses[tile - 32];
}
BattleMonsterBackgroundSource
make_battle_monster_background_source(const BattleActorSceneAssets& assets,
                                      const BattleActorPublication& publication) {
    BattleMonsterBackgroundSource result;
    result.tiles = publication.monster_tiles ? *publication.monster_tiles : assets.monsters.tiles;
    for (unsigned slot = 0; slot < 6; ++slot)
        if (!assets.monster_pieces[0][slot].empty())
            result.first_tiles[slot] = assets.monster_pieces[0][slot].front().first_tile;
    for(const auto& item:publication.visible)
        if(const auto* piece=std::get_if<BattleMonsterScenePiece>(&item);piece&&piece->side)
            result.sides[piece->slot]=piece->side->image;
    if(publication.visible.empty()&&assets.monster_graphics_selection&&assets.monster_graphics_data)
        for(unsigned slot=0;slot<6;++slot){
            const auto& selected=*assets.monster_graphics_selection;
            if(selected.imp[slot])continue;
            if(selected.identities[slot]==262)result.sides[slot]=assets.monster_graphics_data->train_side;
            if(selected.identities[slot]==297)result.sides[slot]=assets.monster_graphics_data->poltergeist_side;
        }
    return result;
}
BattleMonsterBackground
copy_battle_monsters_to_background(const BattleMonsterBackgroundSource& source,
                                   const BattleMonsterBackgroundRequest& request) {
    BattleMonsterBackground result;
    result.copied = request.selected & request.shown & request.displayed & request.visible;
    // A sixth destination crosses the original background palette range and
    // reads a retained unrelated bank. Require its separate owner, not black.
    require(result.copied.count() <= 5, "Six monster copies need retained background palette zero");
    auto& image = result.image;
    image.columns = image.rows = 32;
    image.cells.resize(32 * 32);
    image.tiles.assign(source.tiles.begin(), source.tiles.end());
    image.tiles.emplace_back(); // Explicit transparent clear tile.
    image.palettes.emplace_back();
    for (unsigned cell = 0; cell < image.cells.size(); ++cell) {
        image.cells[cell].tile = 256;
        image.cells[cell].available = cell < 32 * 19;
    }
    auto side_art=std::make_shared<AdaptiveGroundArt>();
    side_art->enemy_side=true;
    side_art->cells.resize(64*32);
    for(auto& c:side_art->cells)c.available=false;
    for (unsigned slot = 0; slot < 6; ++slot) {
        if (!result.copied[slot])
            continue;
        require(source.first_tiles[slot].has_value(), "Monster background image has no tile owner");
        const unsigned width = request.widths[slot], height = request.heights[slot];
        const unsigned x = (request.positions[slot].x & 255U) / 8U;
        const unsigned y = (request.positions[slot].y & 255U) / 8U;
        require(width && height && width <= 16 && height <= 16 && y < 19,
                "Invalid monster background rectangle");
        const unsigned palette = request.palette_slots[slot];
        require(palette < request.colors.size(), "Unowned monster background palette");
        image.palettes.push_back(request.colors[palette]);
        const bool flip = ((request.positions[slot].flip ^ request.facing[slot]) & 1U) != 0;
        for (unsigned row = 0; row < std::min(height, 19U - y); ++row)
            for (unsigned column = 0; column < std::min(width, 32U - x); ++column) {
                const unsigned tile =
                    *source.first_tiles[slot] + row * 16U + (flip ? width - 1U - column : column);
                require(tile < source.tiles.size(), "Monster background leaves its tile owner");
                // Later slots overwrite earlier rectangles, including holes.
                image.cells[(y + row) * 32 + x + column] = {
                    tile, static_cast<std::uint32_t>(image.palettes.size() - 1), 8, flip, false};
            }
        if(const auto& side=source.sides[slot]){
            const int origin=flip?int(x+width):int(x)-int(side->width/8);
            for(unsigned row=0;row<std::min(side->height/8,19U-y);++row)
                for(unsigned col=0;col<side->width/8;++col){
                    const int logical=origin+int(col);
                    // Signed view has at most 128 extra dots on each side.
                    if(logical< -16||logical>=48)continue;
                    Tile tile{};
                    for(unsigned py=0;py<8;++py)for(unsigned px=0;px<8;++px){
                        const unsigned ax=col*8+px;
                        tile[py*8+px]=side->pixels[std::size_t{row*8+py}*side->width+
                            (flip?side->width-1-ax:ax)];
                    }
                    if(std::ranges::none_of(tile,[](auto index){return index!=0;}))continue;
                    const auto page=static_cast<unsigned>((logical+64)%64);
                    side_art->cells[(y+row)*64+page]={
                        static_cast<std::uint32_t>(side_art->tiles.size()),
                        static_cast<std::uint32_t>(image.palettes.size()-1),8,false,false,true};
                    side_art->tiles.push_back(tile);
                }
        }
    }
    if(!side_art->tiles.empty()){
        image.adaptive_ground_art=std::move(side_art);
        image.adaptive_battle_preference=AdaptiveTileMode::finite_effect;
    }
    return result;
}
} // namespace ff6
