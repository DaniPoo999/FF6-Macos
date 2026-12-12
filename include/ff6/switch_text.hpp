#pragma once
#include "ff6/pixel_text.hpp"
#include <filesystem>
#include <functional>

namespace ff6 {
// Builder only. The optional switch language resource is independent of audio.
void add_switch_text(ContentPack& pack, const std::filesystem::path& nsp,
                     const std::filesystem::path& keys,
                     const std::function<void()>& checkpoint);
} // namespace ff6
