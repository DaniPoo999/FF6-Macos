#pragma once
#include "ff6/advance.hpp"
#include <optional>
#include <string>

namespace ff6 {
inline constexpr std::string_view advance_labels_resource = "mod_gba_magic_labels_v1";
inline constexpr std::string_view advance_book_resource = "mod_gba_bestiary_v1";
inline constexpr std::string_view advance_captions_resource = "mod_gba_book_captions_v1";
inline constexpr std::string_view advance_music_resource = "mod_gba_player_v1";

// Identities are source keys. Never use a book page as a monster number
// or a music player selection as a native song number.
struct AdvanceEntry {
    std::uint16_t identity;
    std::string text;
    std::optional<std::uint16_t> alternate{};
    // Magic category in the same order used by BattleCommandData.
    std::optional<std::uint8_t> category{};
    bool operator==(const AdvanceEntry&) const = default;
};
using AdvanceCatalog = std::vector<AdvanceEntry>;
// Physical monster records include entries without their own Bestiary page.
std::array<std::string, 39> extract_advance_monster_names(ByteView rom);
Bytes extract_advance_catalog(ByteView rom, AdvanceFeature feature, bool adventures);
AdvanceCatalog decode_advance_catalog(ByteView bytes, AdvanceFeature feature, bool adventures);
Bytes extract_advance_captions(ByteView rom);
std::string_view advance_caption(const ContentPack& pack, std::uint16_t id);
} // namespace ff6
