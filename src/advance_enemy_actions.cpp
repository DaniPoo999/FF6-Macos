#include "ff6/advance_enemy_actions.hpp"
#include "ff6/advance.hpp"
#include <algorithm>

namespace ff6 {
namespace {
constexpr std::size_t control = 0x726b86, sketch = 0x5f78ee;
constexpr std::size_t control_size = 4 * AdvanceEnemyActions::count;
constexpr std::size_t sketch_size = 2 * AdvanceEnemyActions::count;
void require(bool ok) {
    if (!ok) throw std::invalid_argument("Invalid Advance enemy actions");
}
} // namespace

Bytes extract_advance_enemy_actions(ByteView gba) {
    // US Thumb 78E10/78E2E read both halves for deferred random actions.
    // Control (8D334) uses that same directory. Sketch (88CF4) doubles the
    // monster ID and adds the carry from its independent choice draw.
    require(gba.size() == advance_rom_size &&
            read32(gba, 0x78f34) == 0x08000000U + control &&
            read32(gba, 0x78f38) == 0x08000000U + control + 2 &&
            read32(gba, 0x8d334) == 0x08000000U + control &&
            read32(gba, 0x88d20) == 0x08000000U + sketch &&
            read32(gba, 0x88d34) == 64);
    Bytes result;
    append(result, slice(gba, control + AdvanceEnemyActions::first * 4, control_size));
    append(result, slice(gba, sketch + AdvanceEnemyActions::first * 2, sketch_size));
    require(hex(sha256(result)) == advance_enemy_actions_hash);
    return result;
}

AdvanceEnemyActions decode_advance_enemy_actions(ByteView resource) {
    require(resource.size() == control_size + sketch_size);
    AdvanceEnemyActions data;
    for (auto& row : data.control) {
        std::ranges::copy(resource.first(row.size()), row.begin());
        resource = resource.subspan(row.size());
        require(row.front() != 255);
        for (std::size_t i = 1; i < row.size(); ++i)
            require(row[i - 1] != 255 || row[i] == 255);
    }
    for (auto& row : data.sketch) {
        std::ranges::copy(resource.first(row.size()), row.begin());
        resource = resource.subspan(row.size());
        require(row[0] != 255 && row[1] != 255);
    }
    return data;
}

AdvanceEnemyActions load_advance_enemy_actions(const ContentPack& pack) {
    require(has_advance_feature(pack, AdvanceFeature::adventures));
    return decode_advance_enemy_actions(pack.get(advance_enemy_actions_resource));
}
} // namespace ff6
