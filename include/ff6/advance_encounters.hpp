#pragma once
#include "ff6/advance_events.hpp"
#include "ff6/advance_progress.hpp"
#include "ff6/world_map.hpp"

namespace ff6 {
struct AdvanceDen;
// The event owns the battle on the ferry, and both awards. The world
// supplies the scene entry and the crossing direction, never the Esper.
struct AdvanceSceneEntry {
    AdvanceEvents::Tile scene;
    std::optional<bool> ferry_direction;
};

// The desert battle interrupts world travel before its reward scene.
struct AdvanceEncounter {
    FieldBattleRequest battle;
    AdvanceEvents::Tile reward;
    AdvanceEvents::Award award;
    std::uint16_t required_defeat;

    std::optional<AdvanceSceneEntry> return_from_battle(
        const AdvanceProgress&, std::uint16_t formation, bool won) const;
};

// Query after an authored ship movement, including intermediate tile edges
// within a multi-tile command. Suspend the script at the first matching edge.
std::optional<AdvanceSceneEntry> advance_ferry_encounter(
    const AdvanceEvents&, const AdvanceProgress&, const FieldFlags&, const WorldState&,
    const WorldScriptState&);

// Query on a legal landing, after the base game's special landing sites.
std::optional<AdvanceSceneEntry> advance_airship_landing(
    const AdvanceDen&, const AdvanceProgress&, const FieldState&, const WorldState&);

// Query in the on-foot completed-step path, after entrances and tile events,
// before select_world_encounter. A forced encounter consumes no random draw.
std::optional<AdvanceEncounter> advance_desert_encounter(
    const AdvanceEvents&, const AdvanceProgress&, const FieldFlags&, const WorldAssets&,
    const WorldState&, bool blocked_by_event);
} // namespace ff6
