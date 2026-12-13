#pragma once
#include "ff6/battle_background.hpp"
namespace ff6 {
// The final tower's monsters are portions of the battle scene. Their
// ordinary monster sprite records do not contain their visible artwork.
class AdvanceTierPortraits {
  public:
    explicit AdvanceTierPortraits(const ContentPack& pack);
    void draw(RasterScene& scene, std::uint16_t identity) const;
  private:
    std::array<TileLayer, 9> portraits_;
};
} // namespace ff6
