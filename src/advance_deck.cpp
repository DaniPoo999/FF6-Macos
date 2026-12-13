#include "ff6/advance_deck.hpp"
#include "ff6/advance.hpp"
#include <algorithm>

namespace ff6 {
namespace {
void require(bool valid) {
    if (!valid)
        throw std::invalid_argument("Invalid Advance field scene record");
}
constexpr std::size_t row_size = 57;
} // namespace

const AdvanceDeck::Scene* AdvanceDeck::find(std::uint16_t map) const {
    for (const auto& scene : scenes)
        if (scene.identity == map) return &scene;
    return nullptr;
}

Bytes extract_advance_deck(ByteView gba) {
    // US Advance 08017C9C map properties, 080261BC supplemental NPCs,
    // 08015364 startup and 08010870 tile tables. NPC records retain the
    // nine-byte native format followed by a two-byte logical map selector.
    require(gba.size() == advance_rom_size &&
            read32(gba, 0x17c9c) == 0x086e1880 && read32(gba, 0x261bc) == 0x08030dee &&
            read32(gba, 0x261ec) == 11 && read32(gba, 0x15364) == 0x0803123a &&
            read32(gba, 0x10870) == 0x080303ac && read32(gba, 0x108ac) == 0x087a0000);
    const auto script = gba.subspan(0x7a0000);
    const auto properties = [&](std::uint16_t map) {
        require(map < 512);
        return slice(gba, 0x6e1880 + std::size_t{map} * 33, 33);
    };
    Bytes out;
    const auto scene = [&](std::size_t actor, std::size_t slot,
                           std::size_t startup, std::size_t trigger) {
        const auto map = read16(gba, actor + 9);
        const auto record = properties(map);
        // The extra scenes reuse complete existing rows, including layout,
        // graphics, palette, scrolling and color math. Verify this again
        // against the actual native map resource at field entry.
        std::uint16_t scenery = 3;
        while (scenery < 415 && !std::ranges::equal(record, properties(scenery))) ++scenery;
        require(scenery < 415);
        append16(out, map);
        append16(out, scenery);
        append(out, record);
        append(out, slice(gba, actor, 9));
        out.push_back(script[slot]);
        require(!startup || read16(gba, startup) == map);
        append32(out, startup ? read32(gba, startup + 2) : 0U);
        if (trigger) {
            require(read16(gba, trigger) == map);
            append(out, slice(gba, trigger + 2, 6));
        } else {
            out.insert(out.end(), 6, 0);
        }
    };
    scene(0x311b6, 0x32af6, 0x3129a, 0x30adc);
    scene(0x311ab, 0x32bc5, 0,       0x30ad4);
    scene(0x311d7, 0x3285c, 0x31252, 0);
    scene(0x31195, 0x32b8d, 0x312ac, 0);
    // The first Den exit uses an otherwise empty location. Its startup
    // hides the actor until the returning party's scene calls it at +31108.
    scene(0x3115e, 0x2ea13, 0x31282, 0);
    (void)decode_advance_deck(out);
    return out;
}

AdvanceDeck decode_advance_deck(ByteView resource) {
    AdvanceDeck result{};
    require(resource.size() == row_size * result.scenes.size());
    for (auto& scene : result.scenes) {
        const auto row = resource.first(row_size);
        resource = resource.subspan(row_size);
        scene.identity = read16(row, 0);
        scene.scenery = read16(row, 2);
        std::ranges::copy(row.subspan(4, 33), scene.properties.begin());
        std::ranges::copy(row.subspan(37, 9), scene.npc.begin());
        scene.slot = row[46];
        scene.startup = read32(row, 47);
        const auto event = read32(row, 53);
        require(scene.identity >= 3 && scene.identity < 512 && result.find(scene.identity) == &scene &&
                scene.scenery >= 3 && scene.scenery < 415 &&
                scene.slot >= 16 && scene.slot < 48 && scene.startup < 0x40000);
        if (event) {
            require(event < 0x40000 && row[51] < 128 && row[52] < 64 &&
                    scene.slot == 16 && scene.identity != scene.scenery);
            scene.trigger = AdvanceDeck::Trigger{row[51], row[52], event};
        } else {
            require(!row[51] && !row[52] && scene.startup && scene.identity == scene.scenery);
        }
    }
    return result;
}
} // namespace ff6
