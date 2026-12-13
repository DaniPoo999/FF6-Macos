#pragma once
#include "ff6/content.hpp"

namespace ff6 {
enum class AdvanceFeature : std::uint8_t { adventures = 1, bestiary = 2, music_player = 4 };
inline constexpr std::size_t advance_rom_size = 8U * 1024U * 1024U;
inline constexpr std::string_view advance_rom_hash =
    "1310f2ad3c13f5446cf6c43d01d48aad640d6b8a4fbba2b92c776f4f6d90e6ff";
inline constexpr std::uint8_t advance_mask = 7;
std::vector<Resource> extract_advance_resources(ByteView rom, std::uint8_t flags);
void add_advance_mods(ContentPack& pack, ByteView rom, std::uint8_t flags);
std::uint8_t advance_features(const ContentPack& pack);
bool has_advance_feature(const ContentPack& pack, AdvanceFeature feature);
void verify_advance_resources(std::span<const Resource> resources);
} // namespace ff6
