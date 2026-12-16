#pragma once
#include "ff6/pixel_text.hpp"
#include <functional>

namespace ff6 {
class SwitchMusicPackage;
// Builder only. The optional switch language resource is independent of audio.
void add_switch_text(ContentPack& pack, SwitchMusicPackage& package,
                     const std::function<void()>& checkpoint);
} // namespace ff6
