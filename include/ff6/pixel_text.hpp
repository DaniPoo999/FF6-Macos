#pragma once
#include "ff6/content.hpp"

namespace ff6 {
inline constexpr std::string_view pixel_text_resource = "mod_pr_text_en_v1";
bool has_pixel_text(const ContentPack& pack);
// Views live as long as their pack. Missing tables and rows select the native
// wording. IDs are always SNES identities, never inventory or party positions.
std::string_view pixel_text(const ContentPack& pack, std::string_view table, std::size_t snes_id);
void verify_pixel_text(ByteView bytes);
} // namespace ff6
