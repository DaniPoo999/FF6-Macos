#pragma once
#include "ff6/advance_progress.hpp"
#include "ff6/esper.hpp"
#include "ff6/party.hpp"

namespace ff6 {
using AdvanceEspers = std::array<Esper, 4>;
// Grants use the extension-local ID from an Advance event. Equipment selection
// uses one menu identity space, base IDs first and then the extra Espers.
bool grant_advance_esper(AdvanceProgress& progress, std::uint8_t local_id);
bool owns_esper(const Roster&, const AdvanceProgress*, std::uint8_t id);
std::optional<std::uint8_t> equipped_esper(const Roster&, const AdvanceProgress*, std::uint8_t slot);
bool equip_esper(Roster&, AdvanceProgress*, std::uint8_t slot, std::optional<std::uint8_t> id);

// The native and Advance equipment banks share an actor's AP and level-up
// visit. New spell IDs occupy a separate array, never the SNES attack bank.
const Esper* active_esper(const Roster&, const AdvanceProgress*, std::uint8_t slot,
                          const EsperData&, const std::optional<AdvanceEspers>&);
bool learn_esper_magic(const Esper&, std::uint8_t ap, std::array<std::uint8_t, 54>& magic,
                       std::array<std::uint8_t, 3>* extra);
bool learn_magic_points(std::uint8_t& value, std::uint8_t rate, std::uint8_t ap);
void apply_esper_bonus(Character&, std::uint8_t bonus, unsigned& hp_growth, unsigned& mp_growth);
} // namespace ff6
