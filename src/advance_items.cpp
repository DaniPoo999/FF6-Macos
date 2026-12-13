#include "ff6/advance_items.hpp"
#include <algorithm>

namespace ff6 {
AdvanceItems decode_advance_items(ByteView resource) {
    auto take = [&](std::size_t count) {
        const auto value = slice(resource, 0, count);
        resource = resource.subspan(count);
        return value;
    };
    auto text = [&]() {
        const auto bytes = take(take(1).front());
        if (bytes.empty() || !std::ranges::all_of(bytes, [](auto c) { return c >= 32 && c < 127; }))
            throw std::invalid_argument("Invalid Advance item text");
        return std::string(bytes.begin(), bytes.end());
    };
    AdvanceItems rows;
    for (auto& row : rows) {
        std::ranges::copy(take(row.wager.size()), row.wager.begin());
        std::ranges::copy(take(row.properties.size()), row.properties.begin());
        std::ranges::copy(take(row.weapon_animation.size()), row.weapon_animation.begin());
        row.throw_jump = take(1).front();
        row.icon_item = take(1).front();
        if (row.icon_item == 255 || (row.properties[0] & 7U) > 5)
            throw std::invalid_argument("Invalid Advance equipment");
        row.name = text();
        row.description = text();
    }
    if (!resource.empty()) throw std::invalid_argument("Trailing Advance item data");
    return rows;
}

Bytes load_item_properties(const ContentPack& pack) {
    const auto native = pack.get("data_d85000_item_prop");
    if (native.size() != native_item_count * 30)
        throw std::invalid_argument("Invalid native equipment extent");
    Bytes out(native.begin(), native.end());
    const auto extra = std::ranges::find(pack.resources, advance_items_resource, &Resource::id);
    if (extra != pack.resources.end()) {
        out.reserve(item_count * 30);
        for (const auto& row : decode_advance_items(extra->bytes)) append(out, row.properties);
    }
    return out;
}
} // namespace ff6
