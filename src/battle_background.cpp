#include "ff6/battle_background.hpp"
#include "ff6/optional_mods.hpp"
#include <algorithm>

namespace ff6 {
namespace {
void require(bool value, const char* why) {
    if (!value)
        throw std::invalid_argument(why);
}
Bytes compressed(ByteView data, std::size_t start, std::size_t maximum) {
    const auto size = read16(data, start);
    return decompress_lzss(slice(data, start, size), maximum);
}
unsigned wrapped(std::int64_t value, unsigned extent) {
    const auto remainder = value % extent;
    return static_cast<unsigned>(remainder < 0 ? remainder + extent : remainder);
}
} // namespace
BattleBackgroundDefinition decode_battle_background_definition(ByteView record) {
    require(record.size() == 6, "Invalid battle background definition extent");
    BattleBackgroundDefinition result;
    for (unsigned i = 0; i < 3; ++i) {
        if (record[i] == 255)
            continue;
        const auto identity = static_cast<std::uint8_t>(record[i] & 127U);
        require(identity < 75, "Invalid battle background graphics selector");
        result.graphics[i] = BattleBackgroundGraphics{
            identity, static_cast<std::uint16_t>((record[i] & 128U) ? 256 : 128)};
    }
    for (unsigned i = 0; i < 2; ++i) {
        if (record[i + 3] == 255)
            continue;
        require(record[i + 3] < 112, "Invalid battle background layout selector");
        result.layouts[i] = record[i + 3];
    }
    result.palette = record[5] & 127U;
    result.wave = (record[5] & 128U) != 0;
    require(result.palette < 53, "Invalid battle background palette selector");
    return result;
}
BattleBackgroundLayout decode_battle_background_layout(ByteView bytes) {
    require(bytes.size() == 2048, "Invalid battle background layout extent");
    BattleBackgroundLayout result;
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto word = read16(bytes, i * 2);
        result[i] = {static_cast<std::uint16_t>(word & 1023U),
                     static_cast<std::uint8_t>((word >> 10U) & 7U), (word & 0x2000U) != 0,
                     (word & 0x4000U) != 0, (word & 0x8000U) != 0};
    }
    return result;
}
BattleBackgroundGraphicsData load_battle_background_graphics(const ContentPack& pack,
                                                             std::uint8_t identity) {
    const auto pointers = pack.get("background_tables_gfx_pointers");
    require(identity < 75 && pointers.size() == 225, "Invalid battle graphics pointer table");
    const auto restored = japanese_restored_art(pack, RestoredArtKind::background, identity);
    if (!restored.empty()) return {decode_tiles(restored, 4), true};
    const auto pointer = read24(pointers, std::size_t{identity} * 3);
    // Only the serialized data adapter knows original address conventions.
    // Raw field aliases select an 8 KiB window, even for a 4 KiB destination.
    if (pointer < 0xe70000U) {
        require(pointer >= 0xdfdb00U, "Battle graphics alias outside field resources");
        const auto raw = pack.get("map_graphics_map_gfx_4bpp");
        const auto start = std::size_t{pointer - 0xdfdb00U};
        require(start < raw.size() && raw.size() % 32 == 0 && start % 32 == 0,
                "Invalid field graphics alias extent");
        // The last field resource ends before the original blind 8 KiB read.
        // Preserve only extracted graphics; unowned trailing bytes stay unknown.
        return {load_field_graphics_tiles(pack, start, std::min<std::size_t>(8192, raw.size() - start)),
                false};
    }
    require(pointer >= 0xe7a9e7U, "Battle graphics pointer outside compressed resources");
    return {decode_tiles(compressed(pack.get("battle_background_battle_bg_gfx_4bpp_lz"),
                                    pointer - 0xe7a9e7U, 8192),
                         4),
            true};
}
BattleBackgroundLayout load_battle_background_layout(const ContentPack& pack,
                                                     std::uint8_t identity) {
    const auto pointers = pack.get("background_tables_tiles_pointers");
    require(identity < 112 && pointers.size() == 224, "Invalid battle layout pointer table");
    const auto pointer = read16(pointers, std::size_t{identity} * 2);
    require(pointer >= 0x1928U, "Battle layout pointer outside resource");
    return decode_battle_background_layout(
        compressed(pack.get("battle_background_battle_bg_tiles_scr_lz"), pointer - 0x1928U, 2048));
}
namespace {
bool same_scenery_cell(const BattleBackgroundCell& a,const BattleBackgroundCell& b){
    return a.character==b.character&&a.palette==b.palette&&a.flip_x==b.flip_x&&a.flip_y==b.flip_y;
}
std::shared_ptr<const AdaptiveGroundArt> make_special_ground(const ContentPack& pack,const BattleBackground& bg){
    const bool stairs=bg.identity==4||bg.identity==43;
    const bool ship=bg.identity==37||bg.identity==41||bg.identity==48;
    const bool arcade=bg.identity==8||bg.identity==19;
    if((!stairs&&!ship&&!arcade)||!bg.layouts[0]||bg.layouts[0]!=bg.layouts[1])return {};
    const auto& own=*bg.layouts[0];
    auto art=std::make_shared<AdaptiveGroundArt>();
    art->laid_floor=ship;
    art->tiles.resize(bg.characters.size());
    for(unsigned t=0;t<bg.characters.size();++t)if(bg.characters[t])art->tiles[t]=*bg.characters[t];
    const auto get=[&](unsigned y,int x){return own[y*32+wrapped(x,32)];};
    BattleBackgroundLayout clouds{},whole{};
    if(ship){
        // The real cloud map is a source layout identity, not a battle
        // background ID. Its ten-row cycle below is measured by matching
        // each original airship row's decoded cell identities.
        clouds=load_battle_background_layout(pack,31);
        const auto definitions=pack.get("background_tables_properties");
        const auto whole_def=decode_battle_background_definition(slice(definitions,37U*6U,6));
        if(!whole_def.layouts[0])return {};
        whole=load_battle_background_layout(pack,*whole_def.layouts[0]);
    }
    constexpr std::array<unsigned,10> cloud_rows{7,8,9,10,29,2,3,4,5,6};
    const int cloud_shift=bg.identity==37?0:5;
    const auto cloud_at=[&](unsigned y,int x,int shift){
        return clouds[cloud_rows[y%cloud_rows.size()]*32+wrapped(x+shift,32)];
    };
    const auto deck=[&](unsigned y,int x){
        if(bg.identity!=37&&y==19)return get(19,x);
        const unsigned last=bg.identity==37?18:19;
        const unsigned step=(y-19+(bg.identity==37?0U:3U))%4;
        auto cell=get(step<2?last-step:last-3+step,x);
        if(step<2)cell.flip_y=!cell.flip_y;
        return cell;
    };
    const auto street_side=[&](unsigned y,int x){
        if(x<0){auto c=get(y,-x-1);c.flip_x=!c.flip_x;return c;}
        // The staircase exits the right edge diagonally, so a mirrored
        // continuation creates a pointed, floating roof. Complete it with
        // the verified local six-tile staircase sequence and brick art.
        constexpr std::array<unsigned,6> steps{178,177,171,170,177,178};
        const int position=x-static_cast<int>(y)-28;
        if(y<=7&&position>=0&&position<static_cast<int>(steps.size())&&
           (y<7||(position>0&&position<5))){
            const bool turned=position>=4;
            return BattleBackgroundCell{static_cast<std::uint16_t>(steps[static_cast<unsigned>(position)]),
                                        6,false,!turned,turned};
        }
        if(y>=7)return get(y,30+(x-32)%2);
        return BattleBackgroundCell{static_cast<std::uint16_t>(y==6?161:160),6,false,false,false};
    };
    const auto arcade_side=[&](unsigned y,int x){
        // Both streets end inside a shaded wall on the left and halfway
        // through a timber post on the right. Reflecting the entire picture
        // makes the wall taper to a point and duplicates the cut post.
        // The layout ends at row 18. Lower slots reference an unloaded
        // character, so continue the two pavement courses in the wings.
        if(y>=19)y=17+(y-19)%2;
        if(x<0){
            // Continue the dark arch down to street level. Its base and
            // crates sit four rows nearer than the far side of the street.
            if(x>=-6&&y<13){
                if(y>=8)y-=4;
                else if(y>=3)y=x==-6?3U:2U;
                return get(y,24+x);
            }
            if(y<11)return get(y,24+x);
            return get(y,bg.identity==8?std::min(31,38+x):32+x);
        }
        // Complete the post before the next row of houses. Continue
        // pavement separately so the snow stays on the ground.
        if(y>=11&&bg.identity==19)return get(y,x-16);
        if(y<11&&x<34)return get(y,x-16);
        if(y<11&&x>=45)return get(y,x-41);
        auto cell=get(y,y<11?48-x:63-x);
        cell.flip_x=!cell.flip_x;
        return cell;
    };
    for(unsigned y=0;y<32;++y)for(int x=-16;x<48;++x){
        BattleBackgroundCell raw{};
        if(stairs||arcade){
            if(x>=0&&x<32)raw=get(y,x);
            else raw=arcade?arcade_side(y,x):street_side(y,x);
        }else if(y<19&&x>=0&&x<32){
            raw=get(y,x);
        }else{
            raw=cloud_at(y,x,cloud_shift);
            if(y<19&&x>=32&&x<40&&bg.identity!=37){
                const int aligned=x-11;
                const auto bow=whole[y*32+static_cast<unsigned>(aligned)];
                if(!same_scenery_cell(bow,cloud_at(y,aligned,0)))raw=bow;
            }else if(y>=19){
                if(x>=0&&x<32&&!same_scenery_cell(get(19,x),cloud_at(19,x,cloud_shift)))
                    raw=deck(y,x);
                else if(x>=32&&x<40&&bg.identity!=37){
                    const int inner=53-x;
                    if(!same_scenery_cell(get(19,inner),cloud_at(19,inner,cloud_shift))){
                        raw=deck(y,inner);raw.flip_x=!raw.flip_x;
                    }
                }
            }
        }
        RasterCell cell{raw.character,raw.palette>=5?unsigned(raw.palette)-5U:0U,
            static_cast<std::uint16_t>(raw.priority?7:4),raw.flip_x,raw.flip_y,false};
        if(raw.character<bg.characters.size()&&bg.characters[raw.character]){
            const auto& tile=*bg.characters[raw.character];
            if(raw.palette>=5||std::ranges::all_of(tile,[](auto px){return px==0;}))cell.available=true;
        }
        // Unknown retained data must not replace original art. If the unique
        // decoration needs an unavailable tile, retain the previous generic
        // overscan policy for this background rather than breaking Classic.
        if(!cell.available&&(x<0||x>=32||(ship&&y>=19)))return {};
        art->cells.push_back(cell);
    }
    return art;
}
} // namespace
BattleBackground load_battle_background(const ContentPack& pack, std::uint8_t identity,
                                        std::span<const std::optional<Tile>> retained_terrain) {
    const auto definitions = pack.get("background_tables_properties");
    require(identity < 56 && definitions.size() == 336, "Invalid battle background identity/table");
    BattleBackground result;
    require(retained_terrain.empty() || retained_terrain.size() == 256,
            "Invalid retained battle terrain extent");
    std::ranges::copy(retained_terrain, result.characters.begin());
    result.identity = identity;
    result.definition =
        decode_battle_background_definition(slice(definitions, std::size_t{identity} * 6, 6));
    // Initial scene construction clears these character ranges before loading.
    // The other holes belong to retained earlier content; never invent pixels.
    for (unsigned i = 448; i < 480; ++i)
        result.characters[i] = Tile{};
    for (unsigned i = 768; i < 1024; ++i)
        result.characters[i] = Tile{};
    std::array<std::optional<Tile>, 256> workspace;
    constexpr std::array<unsigned, 3> starts{0, 128, 896};
    for (unsigned group = 0; group < 3; ++group) {
        const auto& selection = result.definition.graphics[group];
        if (!selection)
            continue;
        const auto tiles = load_battle_background_graphics(pack, selection->identity);
        require(tiles.tiles.size() <= workspace.size(), "Oversized battle graphics selection");
        // Decompression replaces its produced prefix. A shorter next block can
        // reuse the preceding decoded tail; zero-padding would change that data.
        if (!tiles.retains_tail)
            workspace.fill(std::nullopt);
        std::ranges::copy(tiles.tiles, workspace.begin());
        const auto count = std::min<unsigned>(selection->tile_count, 1024U - starts[group]);
        for (unsigned i = 0; i < count; ++i)
            result.characters[starts[group] + i] = workspace[i];
    }
    for (unsigned i = 0; i < 2; ++i)
        if (const auto layout = result.definition.layouts[i])
            result.layouts[i] = load_battle_background_layout(pack, *layout);
    const auto palettes = pack.get("battle_background_battle_bg_pal_pal");
    require(palettes.size() == 53 * 96, "Invalid battle background palette extent");
    for (unsigned p = 0; p < 3; ++p)
        for (unsigned c = 0; c < 16; ++c)
            result.colors[p][c] =
                read16(palettes, std::size_t{result.definition.palette} * 96 + p * 32 + c * 2) &
                0x7fffU;
    try {result.adaptive_art=make_special_ground(pack,result);}
    catch(const std::invalid_argument&) { /* optional scenery must not break canonical data */ }
    return result;
}
TileLayer make_battle_background_layer(const BattleBackground& background,
                                       BattleBackgroundView view) {
    require(view.width > 0 && view.width <= 512 && view.height > 0 && view.height <= 256,
            "Invalid battle background viewport");
    const auto x = wrapped(view.x, 512), y = wrapped(view.y, 256);
    TileLayer result;
    result.columns = static_cast<std::uint16_t>((view.width + x % 8 + 7) / 8);
    result.rows = static_cast<std::uint16_t>((view.height + y % 8 + 7) / 8);
    result.wrap_x = result.wrap_y = false;
    result.palettes.assign(background.colors.begin(), background.colors.end());
    result.lines.resize(view.height);
    for (auto& line : result.lines) {
        line.right = view.width;
        line.offset_x = static_cast<std::int32_t>(x % 8);
        line.offset_y = static_cast<std::int32_t>(y % 8);
    }
    for (unsigned row = 0; row < result.rows; ++row)
        for (unsigned column = 0; column < result.columns; ++column) {
            const auto source_x = (x / 8 + column) % 64, source_y = (y / 8 + row) % 32;
            const auto& layout = background.layouts[source_x / 32];
            require(layout.has_value(), "Battle view requires an unrepresented retained layout");
            const auto cell = (*layout)[source_y * 32 + source_x % 32];
            require(cell.character < background.characters.size(),
                    "Invalid background character identity");
            const auto& tile = background.characters[cell.character];
            require(tile.has_value(), "Battle view requires an unrepresented retained character");
            const bool transparent =
                std::ranges::all_of(*tile, [](auto pixel) { return pixel == 0; });
            require(cell.palette >= 5 || transparent, "Battle view requires another scene palette");
            require(cell.palette < 8, "Invalid background cell palette");
            // Mode 1 background-two depths, preserving gaps for the scene's
            // other planes and objects. Index zero remains transparent.
            result.cells.push_back({static_cast<std::uint32_t>(result.tiles.size()),
                                    cell.palette >= 5 ? unsigned{cell.palette} - 5U : 0U,
                                    static_cast<std::uint16_t>(cell.priority ? 7 : 4), cell.flip_x,
                                    cell.flip_y});
            result.tiles.push_back(*tile);
        }
    return result;
}
TileLayer make_battle_background_plane(const BattleBackground& background,
                                       BattleBackgroundView view) {
    require(view.width > 0 && view.width <= 512 && view.height > 0 && view.height <= 256,
            "Invalid battle background viewport");
    TileLayer result;
    result.adaptive_ground_art=background.adaptive_art;
    const bool repeated = background.layouts[0] && background.layouts[1] &&
                          background.layouts[0] == background.layouts[1];
    result.columns = repeated ? 32 : 64;
    result.rows = 32;
    result.palettes.assign(background.colors.begin(), background.colors.end());
    result.tiles.emplace_back();
    for (unsigned row = 0; row < 32; ++row)
        for (unsigned column = 0; column < result.columns; ++column) {
            RasterCell cell;
            cell.available = false;
            cell.depth = 7; // Conservative until a retained layout owns priority.
            const auto& layout = background.layouts[column / 32];
            if (layout) {
                const auto source = (*layout)[row * 32 + column % 32];
                require(source.character < background.characters.size() && source.palette < 8,
                        "Invalid battle background cell");
                cell.depth = source.priority ? 7 : 4;
                cell.flip_x = source.flip_x;
                cell.flip_y = source.flip_y;
                if (const auto& tile = background.characters[source.character]) {
                    const bool transparent =
                        std::ranges::all_of(*tile, [](auto pixel) { return pixel == 0; });
                    if (source.palette >= 5 || transparent) {
                        cell.available = true;
                        cell.palette = source.palette >= 5 ? source.palette - 5U : 0U;
                        cell.tile = static_cast<std::uint32_t>(result.tiles.size());
                        result.tiles.push_back(*tile);
                    }
                }
            }
            result.cells.push_back(cell);
        }
    result.lines.resize(view.height);
    for (auto& line : result.lines) {
        line.right = view.width;
        line.offset_x = static_cast<std::int32_t>(wrapped(view.x, result.columns * 8U));
        line.offset_y = static_cast<std::int32_t>(wrapped(view.y, 256));
    }
    return result;
}
RasterScene make_battle_background_study(const BattleBackground& background,
                                         BattleBackgroundView view) {
    RasterScene scene;
    scene.width = view.width;
    scene.height = view.height;
    scene.intensity.assign(scene.height, 15);
    scene.layers.push_back(make_battle_background_layer(background, view));
    return scene;
}
std::array<Tile, 256> assemble_battle_train_graphics(const BattleBackgroundLayout& layout,
                                                     std::span<const Tile> first,
                                                     std::span<const Tile> third) {
    std::array<Tile, 256> result;
    for (unsigned i = 0; i < result.size(); ++i) {
        const auto character = unsigned{layout[i].character} & 511U;
        const bool use_third = character >= 256;
        // The original subtracts 128 from the second range's low byte. Values
        // 256..383 would underflow into unowned data, so malformed templates fail.
        require(!use_third || character >= 384, "Invalid train graphics selector");
        const auto index = use_third ? character - 384 : character;
        const auto source = use_third ? third : first;
        require(index < source.size(), "Train graphics selector outside resource");
        result[i] = source[index];
    }
    return result;
}
BattleTrainGraphics load_battle_train_graphics(const ContentPack& pack) {
    const auto definitions = pack.get("background_tables_properties");
    require(definitions.size() == 336, "Invalid background definition table");
    const auto definition = decode_battle_background_definition(slice(definitions, 50 * 6, 6));
    require(definition.graphics[0] && definition.graphics[2] && definition.layouts[0],
            "Incomplete train assembly template");
    const auto first = load_battle_background_graphics(pack, definition.graphics[0]->identity);
    const auto third = load_battle_background_graphics(pack, definition.graphics[2]->identity);
    // LoadTrainGfx reads these sources directly. A compressed selector is not
    // interchangeable with the decoded background-loader workspace.
    require(!first.retains_tail && !third.retains_tail, "Train graphics must be raw resources");
    BattleTrainGraphics result;
    result.tiles = assemble_battle_train_graphics(
        load_battle_background_layout(pack, *definition.layouts[0]), first.tiles, third.tiles);
    const auto properties = pack.get("monster_tables_properties");
    require(properties.size() == 416 * 5, "Invalid monster graphics property table");
    constexpr std::size_t train = 262 * 5;
    const auto palette = ((unsigned{properties[train + 2]} << 8U) | properties[train + 3]) & 1023U;
    // Monster palette identities advance eight colors; sixteen colors are read,
    // preserving overlapping palette records rather than treating them as slots.
    const auto colors = slice(pack.get("monster_graphics_monster_pal_pal"), palette * 16, 32);
    for (unsigned i = 0; i < result.colors.size(); ++i)
        result.colors[i] = read16(colors, i * 2) & 0x7fffU;
    return result;
}
RasterScene make_battle_train_study(const BattleTrainGraphics& graphics) {
    RasterScene scene;
    scene.width = 256;
    scene.height = 152;
    scene.intensity.assign(scene.height, 15);
    TileLayer layer;
    layer.columns = 16;
    layer.rows = 16;
    layer.wrap_x = layer.wrap_y = false;
    layer.tiles.assign(graphics.tiles.begin(), graphics.tiles.end());
    layer.palettes.push_back(graphics.colors);
    layer.lines.resize(scene.height);
    for (auto& line : layer.lines) {
        line.right = scene.width;
        line.offset_x = -64; // Center the monster's 128-pixel graphics allocation.
    }
    for (std::uint32_t i = 0; i < graphics.tiles.size(); ++i)
        layer.cells.push_back({i, 0, 4, false, false});
    scene.layers.push_back(std::move(layer));
    return scene;
}
} // namespace ff6
