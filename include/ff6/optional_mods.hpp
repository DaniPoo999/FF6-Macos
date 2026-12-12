#pragma once
#include "ff6/content.hpp"
#include "ff6/codecs.hpp"

namespace ff6 {
inline constexpr std::string_view japanese_snes_rom_hash =
    "7187333502021addc80ce27d5b0b4316dcac9318871e1c3ed5ed474b10177b65";
inline constexpr std::string_view japanese_title_resource = "mod_jp_snes_title_v1";
// Appends a strictly identified data-only resource. The base US resources stay
// unchanged. Copier headers are accepted; patched/other revision inputs are not.
void add_japanese_title_mod(ContentPack& pack, Bytes source_rom);
bool has_japanese_title_mod(const ContentPack& pack);
inline constexpr std::string_view japanese_restoration_resource = "mod_jp_snes_restoration_v1";
void add_japanese_restoration_mod(ContentPack& pack, Bytes source_rom);
bool has_japanese_restoration_mod(const ContentPack& pack);
// Data-only records: a local monster descriptor/stencil/image, planar background
// tiles, or a field tile replacement addressed in the unchanged US graphics bank.
enum class RestoredArtKind : std::uint16_t { monster, background, field };
ByteView japanese_restored_art(const ContentPack& pack, RestoredArtKind kind, unsigned identity);
std::vector<Tile> load_field_graphics_tiles(const ContentPack& pack, std::size_t offset,
                                           std::size_t length);
void verify_japanese_restoration(ByteView bytes);
// Ten little-endian millisecond timestamps (Aria, duet), then a sequence
// of u16 dialogue IDs, u16 byte lengths and terminated US-font messages.
inline constexpr std::string_view pixel_opera_resource = "mod_pr_opera_en_v1";
inline constexpr std::size_t pixel_opera_cue_bytes = 2 * 5 * 4;
ByteView pixel_opera(const ContentPack& pack);
void verify_optional_mods(const ContentPack& pack);
} // namespace ff6
