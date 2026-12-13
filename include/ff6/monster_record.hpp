#pragma once
#include "ff6/battle_stats.hpp"

namespace ff6 {
// Shared cartridge table layout. Names, grouping keys and presentation
// selectors must be supplied by the owning version, outside this decoder.
inline MonsterStatsRecord decode_monster_record(ByteView p, ByteView items) {
    if (p.size() != 32 || items.size() != 4)
        throw std::invalid_argument("Invalid monster record extent");
    MonsterStatsRecord m{};
    m.speed = p[0];
    m.attack = p[1];
    m.hit_rate = p[2];
    m.evade = p[3];
    m.magic_evade = p[4];
    m.defense = p[5];
    m.magic_defense = p[6];
    m.magic_power = p[7];
    m.hp = read16(p, 8);
    m.mp = read16(p, 10);
    m.experience = read16(p, 12);
    m.gil = read16(p, 14);
    m.level = p[16];
    m.metamorph = p[17];
    m.flags = p[18];
    m.behavior = p[19];
    m.blocked_status = read16(p, 20) | (std::uint32_t{p[22]} << 16U);
    m.absorbed = p[23];
    m.nullified = p[24];
    m.weak = p[25];
    m.attack_item = p[26];
    m.initial_status = read32(p, 27);
    m.special = p[31];
    m.steal_items = {items[0], items[1]};
    m.drop_items = {items[2], items[3]};
    return m;
}
} // namespace ff6
