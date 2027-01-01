#pragma once
#include "ff6/battle_entrance.hpp"
#include "rom-materials/final_battle_schedule.macros.inc"

namespace ff6 {
std::optional<std::uint16_t> next_final_battle(std::uint16_t formation);
BattlePartyContext final_battle_party_context(const BattleState& battle, const BattleParty& party);
std::array<std::uint32_t, 4> final_battle_statuses(const BattleState& previous,
                                                   const BattlePartyContext& retained);
BattleState initialize_final_battle_state(const BattlePreparation& preparation, const BattleParty& party,
                                          const BattleState& previous, const BattlePartyContext& retained);
void resume_final_battle_jumps(BattleState& battle);
struct BattleTierPicture {
    RasterScene terrain;
    std::vector<BattleActorSpriteGroup> actors;
};
BattleTierPicture final_tier_picture(const BattleEntranceAssets& assets, const BattleEntranceSeed& seed);
// C1/004B keeps horizontal terrain shake enabled across both fades and
// the moving seam. The final displacement survives the command handoff.
class BattleTierShake {
  public:
    BattleTierShake(ByteView table, std::uint8_t clock);
    std::int16_t fraction(unsigned elapsed) const { return fractions_[elapsed & 15U]; }
    int offset(unsigned elapsed) const { return offsets_[elapsed & 15U]; }
  private:
    std::array<int, 16> offsets_{};
    std::array<std::int16_t, 16> fractions_{};
};
// Native scene transition; no register streams or original graphics execution.
class BattleFinalTransition {
  public:
    static constexpr unsigned duration = FF6_ROM_VALUE_FINAL_BATTLE_SCHEDULE_6;
    BattleFinalTransition(BattleTierPicture outgoing, BattleTierPicture incoming,
                          bool last, BattleTierShake shake);
    std::vector<MusicPlayerCommand> advance();
    RasterScene scene() const;
    bool complete() const { return age_ >= duration; }
    unsigned elapsed() const { return age_; }
  private:
    BattleTierPicture outgoing_, incoming_;
    bool last_;
    BattleTierShake shake_;
    unsigned age_ = 0;
};
} // namespace ff6
