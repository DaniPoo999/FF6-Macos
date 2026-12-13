#include "ff6/advance_combat.hpp"
#include "ff6/advance_den_treasures.hpp"
#include "ff6/advance_den_maps.hpp"
#include "ff6/advance_den.hpp"
#include "ff6/advance_battle_dialogue.hpp"
#include "ff6/advance_auction.hpp"
#include "ff6/advance_items.hpp"
#include "ff6/advance.hpp"
#include "ff6/advance_scenes.hpp"
#include "ff6/advance_deck.hpp"
#include "ff6/advance_dialogue.hpp"
#include "ff6/advance_enemy_actions.hpp"
#include "ff6/advance_animations.hpp"
#include "ff6/advance_catalog.hpp"
#include "ff6/advance_events.hpp"
#include "ff6/advance_magic.hpp"
#include "ff6/advance_credit.hpp"
#include "ff6/advance_monsters.hpp"
#include "ff6/advance_graphics.hpp"
#include "ff6/advance_formations.hpp"
#include "ff6/advance_clear.hpp"
#include <algorithm>
#include <iterator>

namespace ff6 {
namespace {
constexpr std::string_view labels_hash =
    "0acc619e115f4c8756ff1409f254418e5139bfc737e64c85525d152ffac75fe5";
constexpr std::string_view base_book_hash =
    "ebe1ea126c373e990bba362166a0e0b7611386368850148eefbecc6ba83b4777";
constexpr std::string_view full_book_hash =
    "271a7947589a7a67fa8210c705ed53297447e56d750626a1352f122930a29e43";
constexpr std::string_view captions_hash =
    "8f1d0aaa07eec75195483e911b31a11375209ad250376ed2864d74484d24f54a";
constexpr std::string_view music_hash =
    "f6943fcd4e5a96825338cef1030c43dbf471604fc80796d6463077109f4ac56a";

Bytes extract_advance_combat(ByteView rom) {
    // Shared enemies (080860C8) and common magic (080F551C). Store just
    // the version-sensitive columns, independent of translated names.
    Bytes out;
    out.reserve(AdvanceCombat::size);
    for (std::size_t id = 0; id < AdvanceCombat::monsters; ++id) {
        const auto row = slice(rom, 0x73798a + id * 32, 32);
        out.insert(out.end(), {row[18], row[20], row[31]});
    }
    for (std::size_t id = 0; id < AdvanceCombat::spells; ++id) {
        const auto row = slice(rom, 0x62bc34 + id * 14, 14);
        out.insert(out.end(), {row[3], row[13]});
    }
    return out;
}

bool enabled(std::uint8_t flags, AdvanceFeature feature) {
    return (flags & static_cast<std::uint8_t>(feature)) != 0;
}
} // namespace

std::uint8_t advance_features(const ContentPack& pack) {
    std::uint8_t flags = 0;
    for (const auto& r : pack.resources) {
        if (r.id == advance_magic_resource) flags |= static_cast<std::uint8_t>(AdvanceFeature::adventures);
        if (r.id == advance_book_resource) flags |= static_cast<std::uint8_t>(AdvanceFeature::bestiary);
        if (r.id == advance_music_resource) flags |= static_cast<std::uint8_t>(AdvanceFeature::music_player);
    }
    return flags;
}

bool has_advance_feature(const ContentPack& pack, AdvanceFeature feature) {
    return enabled(advance_features(pack), feature);
}

void verify_advance_resources(std::span<const Resource> resources) {
    const auto next = [&](std::string_view id) {
        return !resources.empty() && resources.front().id == id;
    };
    const auto take = [&](std::string_view id, std::string_view expected) {
        if (!next(id) || hex(sha256(resources.front().bytes)) != expected)
            throw std::invalid_argument("Invalid or missing Advance resource: " + std::string(id));
        ByteView data = resources.front().bytes;
        resources = resources.subspan(1);
        return data;
    };
    if (resources.empty()) return;
    decode_advance_clear(take(advance_clear_resource, advance_clear_hash));
    if (resources.empty()) throw std::invalid_argument("Missing Advance feature");
    const bool adventures = next(advance_magic_resource);
    if (adventures) {
        decode_advance_magic(take(advance_magic_resource, advance_magic_hash));
        decode_advance_catalog(take(advance_labels_resource, labels_hash), AdvanceFeature::adventures, true);
        decode_advance_events(take(advance_events_resource, advance_events_hash));
        take(advance_scenes_resource, advance_scenes_hash);
        decode_advance_battle_dialogue(take(advance_battle_dialogue_resource, advance_battle_dialogue_hash));
        decode_advance_auction(take(advance_auction_resource, advance_auction_hash));
        decode_advance_items(take(advance_items_resource, advance_items_hash));
        take(advance_den_resource, advance_den_hash);
        take(advance_den_maps_resource, advance_den_maps_hash);
        take(advance_den_treasures_resource, advance_den_treasures_hash);
        take(advance_den_rewards_resource, advance_den_rewards_hash);
        decode_advance_deck(take(advance_deck_resource, advance_deck_hash));
        decode_advance_dialogue(take(advance_dialogue_resource, advance_dialogue_hash));
        take(advance_combat_resource, advance_combat_hash);
        decode_advance_monsters(take(advance_monsters_resource, advance_monsters_hash));
        decode_advance_enemy_actions(take(advance_enemy_actions_resource, advance_enemy_actions_hash));
        decode_advance_graphics(take(advance_graphics_resource, advance_graphics_hash));
        decode_advance_formations(take(advance_formations_resource, advance_formations_hash));
        decode_advance_animations(take(advance_animations_resource, advance_animations_hash));
    }
    const bool credit = next(advance_credit_resource);
    if (credit) decode_advance_credit(take(advance_credit_resource, advance_credit_hash));
    if (credit != (adventures || next(advance_book_resource)))
        throw std::invalid_argument("Advance battle credit requires adventures or Bestiary");
    if (next(advance_book_resource)) {
        decode_advance_catalog(take(advance_book_resource, adventures ? full_book_hash : base_book_hash),
                               AdvanceFeature::bestiary, adventures);
        take(advance_captions_resource, captions_hash);
    }
    if (next(advance_music_resource))
        decode_advance_catalog(take(advance_music_resource, music_hash), AdvanceFeature::music_player, adventures);
    if (!resources.empty())
        throw std::invalid_argument("Unknown, duplicated or unordered Advance resource");
}

std::vector<Resource> extract_advance_resources(ByteView rom, std::uint8_t flags) {
    if (!flags) return {};
    if (flags & ~advance_mask)
        throw std::invalid_argument("Unknown Advance feature");
    if (rom.size() != advance_rom_size || hex(sha256(rom)) != advance_rom_hash)
        throw std::invalid_argument("Select an unmodified Final Fantasy VI Advance (USA) 8 MiB .gba file.");
    // Materialize the selected features in a temporary list. None can be
    // observed by the installer if any other projection fails validation.
    std::vector<Resource> extra;
    const auto put = [&](std::string_view id, Bytes bytes) {
        extra.push_back({std::string(id), std::move(bytes)});
    };
    put(advance_clear_resource, extract_advance_clear(rom));
    const bool adventures = enabled(flags, AdvanceFeature::adventures);
    if (adventures) {
        put(advance_magic_resource, extract_advance_magic(rom));
        put(advance_labels_resource, extract_advance_catalog(rom, AdvanceFeature::adventures, true));
        put(advance_events_resource, extract_advance_events(rom));
        put(advance_scenes_resource, extract_advance_scenes(rom));
        put(advance_battle_dialogue_resource, extract_advance_battle_dialogue(rom));
        put(advance_auction_resource, extract_advance_auction(rom));
        put(advance_items_resource, extract_advance_items(rom));
        put(advance_den_resource, extract_advance_den(rom));
        put(advance_den_maps_resource, extract_advance_den_maps(rom));
        put(advance_den_treasures_resource, extract_advance_den_treasures(rom));
        put(advance_den_rewards_resource, extract_advance_den_rewards(rom));
        put(advance_deck_resource, extract_advance_deck(rom));
        put(advance_dialogue_resource, extract_advance_dialogue(rom));
        put(advance_combat_resource, extract_advance_combat(rom));
        put(advance_monsters_resource, extract_advance_monsters(rom));
        put(advance_enemy_actions_resource, extract_advance_enemy_actions(rom));
        put(advance_graphics_resource, extract_advance_graphics(rom));
        put(advance_formations_resource, extract_advance_formations(rom));
        put(advance_animations_resource, extract_advance_animations(rom));
    }
    if (adventures || enabled(flags, AdvanceFeature::bestiary))
        put(advance_credit_resource, extract_advance_credit(rom));
    if (enabled(flags, AdvanceFeature::bestiary)) {
        put(advance_book_resource, extract_advance_catalog(rom, AdvanceFeature::bestiary, adventures));
        put(advance_captions_resource, extract_advance_captions(rom));
    }
    if (enabled(flags, AdvanceFeature::music_player))
        put(advance_music_resource, extract_advance_catalog(rom, AdvanceFeature::music_player, adventures));
    verify_advance_resources(extra);
    return extra;
}

void add_advance_mods(ContentPack& pack, ByteView rom, std::uint8_t flags) {
    if (!flags) return;
    if (advance_features(pack))
        throw std::invalid_argument("Duplicated Advance feature");
    verify_canonical(pack);
    auto extra = extract_advance_resources(rom, flags);
    pack.resources.insert(pack.resources.end(), std::make_move_iterator(extra.begin()),
                          std::make_move_iterator(extra.end()));
}
} // namespace ff6
