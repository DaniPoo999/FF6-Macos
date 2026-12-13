#pragma once
#include "ff6/content.hpp"

namespace ff6 {
inline constexpr std::string_view advance_scenes_resource = "mod_gba_scenes_v1";
inline constexpr std::string_view advance_scenes_hash =
    "cda5c3e440c7c9919a5b572a68e940899843d6252506f8f1e684d5b9ff011361";

// Only the reviewed event-language records are exported. No ARM routines,
// dispatch or ROM addresses are needed to play the added scenes.
Bytes extract_advance_scenes(ByteView rom);
void append_advance_scenes(Bytes& program, ByteView records, ByteView startups);
std::uint32_t advance_startup_chain(std::uint16_t map);
std::uint32_t advance_scene_startup(std::uint32_t offset);
bool advance_scene_address(std::uint32_t offset);
} // namespace ff6
