#pragma once
#include "ff6/battle_actor_scene.hpp"
#include "ff6/music_player.hpp"
#include <bitset>

namespace ff6 {
using BattleMonsterDeathPalette = std::array<Rgb555, 16>;
BattleMonsterDeathPalette load_battle_monster_death_palette(const ContentPack& pack);

// Ordinary deaths share one palette and one sound, even when several monsters
// die together. The caller selects shown, eligible, newly dead monsters. Boss,
// cleave and escape presentation require their separate owners.
class BattleMonsterDeath {
  public:
    BattleMonsterDeath(BattleMonsterDeathPalette colors, std::bitset<6> targets,
                       const std::array<BattleMonsterPosition, 6>& positions,
                       bool flashback = false);
    std::optional<GameSoundEffect> advance();
    bool complete() const;
    bool fading() const {
        return ticks_ >= 5 && !complete();
    }
    std::bitset<6> hidden() const {
        return complete() ? targets_ : std::bitset<6>{};
    }
    unsigned elapsed() const {
        return ticks_;
    }
    const auto& colors() const {
        return colors_;
    }
    // Apply to actor pieces BEFORE adding numerals: those retain their own
    // palette, foreground priority and preceding-frame publication.
    void apply_to(std::vector<BattleActorSpriteGroup>& actors) const;
    // Fresh ordinary battlefield scene; layer zero is its terrain surface.
    void compose(RasterScene& scene) const;

  private:
    BattleMonsterDeathPalette colors_;
    std::bitset<6> targets_;
    unsigned ticks_ = 0;
    std::uint8_t pan_ = 0;
};
} // namespace ff6
