#include "ff6/pixel_text.hpp"
#include <algorithm>

namespace ff6 {
namespace {
// Sorted directory of (name offset, length, row count, row index). Empty rows
// have identical endpoints. Only store the optional resource after base data.
ByteView resource(const ContentPack& pack) {
    if (pack.resources.size() <= inventory().size()) return {};
    for (auto i = inventory().size(); i < pack.resources.size(); ++i)
        if (pack.resources[i].id == pixel_text_resource) return pack.resources[i].bytes;
    return {};
}
std::string_view text(ByteView bytes, std::size_t start, std::size_t length) {
    if (!length) return {};
    auto view = slice(bytes, start, length);
    return {reinterpret_cast<const char*>(view.data()), view.size()};
}
} // namespace
bool has_pixel_text(const ContentPack& pack) { return !resource(pack).empty(); }

std::string_view pixel_text(const ContentPack& pack, std::string_view table, std::size_t id) {
    const auto bytes = resource(pack);
    if (bytes.empty()) return {};
    std::size_t lo = 0, hi = read16(bytes, 0);
    while (lo < hi) {
        const auto mid = (lo + hi) / 2, at = 2 + mid * 12;
        auto name = text(bytes, read32(bytes, at), read16(bytes, at + 4));
        if (name < table) lo = mid + 1;
        else if (table < name) hi = mid;
        else {
            if (id >= read16(bytes, at + 6)) return {};
            const auto offset = read32(bytes, at + 8) + id * 4;
            const auto begin = read32(bytes, offset), end = read32(bytes, offset + 4);
            return text(bytes, begin, end - begin);
        }
    }
    return {};
}
void verify_pixel_text(ByteView bytes) {
    const auto count = read16(bytes, 0);
    auto require = [](bool ok) {
        if (!ok) throw std::runtime_error("Invalid English translation resource");
    };
    require(count && count <= 512 && bytes.size() <= 2 * 1024 * 1024);
    std::size_t next = 2 + count * 12U;
    std::string_view previous;
    for (unsigned i = 0; i < count; ++i) {
        const auto at = 2 + i * 12;
        require(read32(bytes, at) == next);
        auto name = text(bytes, next, read16(bytes, at + 4));
        require(name > previous && name.size() <= 100);
        previous = name;
        next += name.size();
        const auto rows = read16(bytes, at + 6);
        require(rows && rows <= 4096 && read32(bytes, at + 8) == next);
        auto index = next;
        next += 4U * (rows + 1U);
        require(read32(bytes, index) == next);
        for (unsigned row = 0; row < rows; ++row) {
            index += 4;
            const auto end = read32(bytes, index);
            require(end >= next && end - next <= 16384 && end <= bytes.size());
            next = end;
        }
    }
    require(next == bytes.size());
}
} // namespace ff6
