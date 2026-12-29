#include "ff6/switch_package.hpp"
#include "ff6/sha256.hpp"
#include <CommonCrypto/CommonCryptor.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace ff6 {
namespace {
constexpr std::uint64_t ffvi_switch_title = 0x0100aa001415e000ULL;
constexpr std::size_t maximum_asset = 128U * 1024U * 1024U;
constexpr std::string_view asset_directory = "/Data/StreamingAssets/aa/Switch/";
constexpr std::string_view message_name = "message_switch_assets_all.bundle";
constexpr std::string_view catalog_name = "master_assets_all.bundle";
[[noreturn]] void fail(const char* message) { throw std::runtime_error(message); }
void require(bool condition, const char* message) { if (!condition) fail(message); }
bool inside(std::uint64_t start, std::uint64_t count, std::uint64_t length) {
    return start <= length && count <= length - start;
}
std::uint64_t u64(ByteView b, std::size_t at) {
    return std::uint64_t{read32(b, at)} | (std::uint64_t{read32(b, at + 4)} << 32U);
}
std::uint64_t big(ByteView b, std::size_t at, std::size_t width) {
    std::uint64_t value = 0;
    for (const auto c : slice(b, at, width)) value = (value << 8U) | c;
    return value;
}
void clear(Bytes& bytes) {
    // Key files and derived AES keys never enter diagnostics or output resources.
    volatile std::uint8_t* p = bytes.data();
    for (std::size_t i = 0; i < bytes.size(); ++i) p[i] = 0;
}
struct Secret {
    Bytes bytes;
    ~Secret() { clear(bytes); }
};
Bytes aes(ByteView key, ByteView input, bool decrypt) {
    require((key.size() == 16 || key.size() == 32) && input.size() % 16 == 0,
            "Invalid AES block input");
    Bytes result(input.size());
    std::size_t written = 0;
    const auto status = CCCrypt(decrypt ? kCCDecrypt : kCCEncrypt, kCCAlgorithmAES,
                                kCCOptionECBMode, key.data(), key.size(), nullptr,
                                input.data(), input.size(), result.data(), result.size(), &written);
    require(status == kCCSuccess && written == result.size(), "Unable to decrypt Switch package");
    return result;
}
Bytes xts_header(ByteView key, ByteView input) {
    require(key.size() == 32 && input.size() == 0xc00, "Invalid Switch header input");
    Bytes result(input.size());
    // Standard XTS-AES over 512-byte sectors; this format encodes the sector
    // number at the big-endian end of its 128-bit tweak input.
    for (std::size_t sector = 0; sector < 6; ++sector) {
        std::array<std::uint8_t, 16> index{};
        index.back() = static_cast<std::uint8_t>(sector);
        Secret tweak{aes(key.subspan(16), index, false)};
        Bytes masked(512), tweaks(512);
        for (std::size_t block = 0; block < 32; ++block) {
            for (std::size_t j = 0; j < 16; ++j) {
                tweaks[block * 16 + j] = tweak.bytes[j];
                masked[block * 16 + j] = input[sector * 512 + block * 16 + j] ^ tweak.bytes[j];
            }
            unsigned carry = 0;
            for (auto& c : tweak.bytes) {
                const unsigned next = c >> 7U;
                c = static_cast<std::uint8_t>((unsigned{c} << 1U) | carry);
                carry = next;
            }
            if (carry) tweak.bytes[0] ^= 0x87U;
        }
        const auto plain = aes(key.first(16), masked, true);
        for (std::size_t i = 0; i < 512; ++i) result[sector * 512 + i] = plain[i] ^ tweaks[i];
        clear(masked); clear(tweaks);
    }
    return result;
}
std::string checked_name(ByteView data, std::size_t offset, std::size_t count) {
    require(count <= 512, "Switch package name is too long");
    std::string result;
    for (auto c : slice(data, offset, count)) {
        require(c >= 32 && c < 127 && c != '/' && c != '\\', "Invalid Switch package entry name");
        result.push_back(static_cast<char>(c));
    }
    require(result != "." && result != "..", "Unsafe Switch package entry name");
    return result;
}
std::string zero_name(ByteView data, std::size_t offset) {
    const auto tail = slice(data, offset, data.size() - offset);
    const auto end = std::find(tail.begin(), tail.end(), 0);
    require(end != tail.end(), "Unterminated Switch package entry name");
    return checked_name(data, offset, static_cast<std::size_t>(end - tail.begin()));
}
Bytes read_file(std::ifstream& file, std::uint64_t length, std::uint64_t at, std::size_t count) {
    require(inside(at, count, length) && at <= std::uint64_t(std::numeric_limits<std::streamoff>::max()),
            "Switch package range exceeds input");
    Bytes result(count);
    file.clear(); file.seekg(static_cast<std::streamoff>(at));
    if (count) file.read(reinterpret_cast<char*>(result.data()), static_cast<std::streamsize>(count));
    require(bool(file), "Unable to read Switch package");
    return result;
}
std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}
unsigned nibble(char c) {
    if (c >= '0' && c <= '9') return unsigned(c - '0');
    if (c >= 'a' && c <= 'f') return unsigned(c - 'a') + 10U;
    if (c >= 'A' && c <= 'F') return unsigned(c - 'A') + 10U;
    fail("Invalid selected key encoding");
}
Bytes selected_key(ByteView file, std::string_view wanted, std::size_t length) {
    Secret selected;
    auto& result = selected.bytes;
    const std::string_view text(reinterpret_cast<const char*>(file.data()), file.size());
    std::size_t cursor = 0;
    while (cursor < text.size()) {
        auto end = text.find('\n', cursor);
        if (end == std::string_view::npos) end = text.size();
        auto row = trim(text.substr(cursor, end - cursor)); cursor = end + 1;
        const auto eq = row.find('=');
        if (eq == std::string_view::npos || trim(row.substr(0, eq)) != wanted) continue;
        require(result.empty(), "Duplicate required key in supplied key file");
        auto value = trim(row.substr(eq + 1));
        require(value.size() == length * 2, "Required key has invalid length");
        result.resize(length);
        for (std::size_t i = 0; i < length; ++i)
            result[i] = static_cast<std::uint8_t>(nibble(value[i * 2]) * 16U + nibble(value[i * 2 + 1]));
    }
    require(!result.empty(), "Required decryption key is missing from supplied key file");
    return std::move(result);
}
struct Cursor {
    ByteView data;
    std::size_t at = 0;
    bool little = true;
    ByteView take(std::size_t n) { const auto out = slice(data, at, n); at += n; return out; }
    std::uint64_t integer(std::size_t width) {
        auto value = take(width);
        if (!little) return big(value, 0, width);
        std::uint64_t result = 0;
        for (std::size_t i = 0; i < width; ++i) result |= std::uint64_t{value[i]} << (i * 8U);
        return result;
    }
    void align(std::size_t n) { take((n - at % n) % n); }
    std::string zero() {
        const auto start = at;
        while (integer(1) != 0) require(at - start < 512, "Unity string exceeds bound");
        const auto bytes = slice(data, start, at - start - 1);
        return std::string(bytes.begin(), bytes.end());
    }
};
Bytes decompress(ByteView input, std::size_t size, unsigned codec) {
    require(size <= maximum_asset, "Unity block exceeds allocation limit");
    if (codec == 0) {
        require(input.size() == size, "Invalid uncompressed Unity block size");
        return Bytes(input.begin(), input.end());
    }
    require(codec == 2 || codec == 3, "Unsupported Unity bundle compression");
    Bytes result; result.reserve(size);
    std::size_t at = 0;
    auto extended = [&](unsigned base) {
        std::size_t n = base;
        if (base == 15) {
            unsigned extra;
            do {
                require(at < input.size(), "Truncated LZ4 length");
                extra = input[at++]; n += extra;
                require(n <= size, "Oversized LZ4 length");
            } while (extra == 255);
        }
        return n;
    };
    while (at < input.size()) {
        const auto token = input[at++];
        const auto literals = extended(token >> 4U);
        require(inside(at, literals, input.size()) && literals <= size - result.size(), "Invalid LZ4 literals");
        result.insert(result.end(), input.begin() + static_cast<std::ptrdiff_t>(at),
                      input.begin() + static_cast<std::ptrdiff_t>(at + literals));
        at += literals;
        if (at == input.size()) break;
        require(inside(at, 2, input.size()), "Truncated LZ4 match");
        const auto distance = read16(input, at); at += 2;
        require(distance != 0 && distance <= result.size(), "Invalid LZ4 match distance");
        const auto count = extended(token & 15U) + 4;
        require(count <= size - result.size(), "Oversized LZ4 match");
        for (std::size_t i = 0; i < count; ++i) result.push_back(result[result.size() - distance]);
    }
    require(result.size() == size, "Unity decompressed block size differs");
    return result;
}
std::vector<UnityTextAsset> serialized_texts(ByteView bytes) {
    require(bytes.size() >= 48 && big(bytes, 8, 4) == 22 && bytes[16] == 0,
            "Unsupported Unity serialized asset format");
    const auto metadata_size = big(bytes, 20, 4), total = big(bytes, 24, 8), body = big(bytes, 32, 8);
    require(total == bytes.size() && body <= total && inside(48, metadata_size, body),
            "Invalid Unity serialized asset bounds");
    Cursor c{bytes.first(static_cast<std::size_t>(48 + metadata_size)), 48};
    (void)c.zero();
    require(c.integer(4) == 38, "Unity asset is not from the reviewed Switch platform");
    const auto trees = c.integer(1);
    require(trees <= 1, "Invalid Unity type-tree flag");
    const auto type_count = c.integer(4);
    require(type_count > 0 && type_count <= 4096, "Invalid Unity type count");
    std::vector<std::uint32_t> classes;
    for (std::uint64_t i = 0; i < type_count; ++i) {
        const auto identity = static_cast<std::uint32_t>(c.integer(4));
        classes.push_back(identity);
        require(c.integer(1) <= 1, "Invalid Unity stripped-type flag");
        (void)c.integer(2);
        if (identity == 114) c.take(16);
        c.take(16);
        if (trees) {
            const auto nodes = c.integer(4), strings = c.integer(4);
            require(nodes <= 65536 && strings <= 4U * 1024U * 1024U, "Unity type tree exceeds bound");
            c.take(static_cast<std::size_t>(nodes * 32U + strings));
            const auto dependencies = c.integer(4);
            require(dependencies <= 4096, "Invalid Unity type dependencies");
            c.take(static_cast<std::size_t>(dependencies * 4U));
        }
    }
    const auto count = c.integer(4);
    require(count <= 100000, "Unity object count exceeds bound");
    std::vector<UnityTextAsset> out;
    std::size_t extracted_size = 0;
    std::set<std::uint64_t> ids;
    std::set<std::string> names;
    for (std::uint64_t i = 0; i < count; ++i) {
        c.align(4);
        require(ids.insert(c.integer(8)).second, "Duplicate Unity object identity");
        const auto offset = c.integer(8), size = c.integer(4), type = c.integer(4);
        require(type < classes.size() && inside(offset, size, total - body), "Invalid Unity object bounds");
        if (classes[static_cast<std::size_t>(type)] != 49) continue;
        Cursor object{slice(bytes, static_cast<std::size_t>(body + offset), static_cast<std::size_t>(size))};
        const auto name_size = object.integer(4);
        require(name_size > 0 && name_size <= 512, "Invalid Unity TextAsset name");
        const auto name_bytes = object.take(static_cast<std::size_t>(name_size));
        const auto name = checked_name(name_bytes, 0, name_bytes.size());
        require(names.insert(name).second, "Duplicate Unity TextAsset name");
        object.align(4);
        const auto data_size = object.integer(4);
        require(data_size <= maximum_asset - extracted_size && out.size() < 4096,
                "Unity TextAssets exceed aggregate bound");
        extracted_size += static_cast<std::size_t>(data_size);
        const auto data = object.take(static_cast<std::size_t>(data_size));
        require(object.data.size() - object.at <= 3, "Unexpected Unity TextAsset fields");
        for (auto padding : object.data.subspan(object.at)) require(padding == 0, "Invalid Unity TextAsset padding");
        out.push_back({name, Bytes(data.begin(), data.end())});
    }
    return out;
}
} // namespace

struct SwitchMusicPackage::Impl {
    std::ifstream input;
    std::uint64_t package_size = 0, nca_start = 0;
    Secret body_key;
    struct Section {
        std::uint64_t start = 0, size = 0;
        std::array<std::uint8_t, 8> nonce{};
    } program, assets;
    struct Level { std::uint64_t offset = 0, size = 0; std::size_t block = 0; };
    std::array<Level, 6> levels{};
    Digest root_hash{};
    std::map<std::pair<std::size_t, std::uint64_t>, Bytes> verified_hash_blocks;
    struct File { std::string path; std::uint64_t offset = 0, size = 0; };
    std::map<std::string, File> selected;
    std::vector<SwitchMusicBundle> bundles;
    std::function<void()> check_cancelled;

    Bytes decrypted(const Section& section, std::uint64_t at, std::size_t size) {
        require(inside(at, size, section.size), "Encrypted Switch range exceeds section");
        const auto absolute = section.start + at, aligned = absolute & ~std::uint64_t{15};
        const auto skip = static_cast<std::size_t>(absolute - aligned);
        auto data = read_file(input, package_size, nca_start + aligned, size + skip);
        const auto blocks = (data.size() + 15U) / 16U;
        Bytes counters(blocks * 16U);
        for (std::size_t i = 0; i < blocks; ++i) {
            std::copy(section.nonce.begin(), section.nonce.end(), counters.begin() + static_cast<std::ptrdiff_t>(i * 16U));
            auto value = aligned / 16U + i;
            for (std::size_t j = 0; j < 8; ++j) {
                counters[i * 16U + 15U - j] = static_cast<std::uint8_t>(value & 255U); value >>= 8U;
            }
        }
        Secret stream{aes(body_key.bytes, counters, false)};
        for (std::size_t i = 0; i < data.size(); ++i) data[i] ^= stream.bytes[i];
        return Bytes(data.begin() + static_cast<std::ptrdiff_t>(skip), data.end());
    }
    Bytes block(std::size_t level, std::uint64_t number) {
        const auto key = std::pair{level, number};
        if (const auto found = verified_hash_blocks.find(key); found != verified_hash_blocks.end()) return found->second;
        const auto& desc = levels.at(level);
        require(number <= desc.size / desc.block && number * desc.block < desc.size, "Invalid IVFC block number");
        const auto offset = number * desc.block;
        auto bytes = decrypted(assets, desc.offset + offset, static_cast<std::size_t>(std::min<std::uint64_t>(desc.block, desc.size - offset)));
        bytes.resize(desc.block, 0);
        Digest expected = root_hash;
        if (level != 0) {
            const auto position = number * 32U;
            const auto& parent = levels[level - 1];
            require(inside(position, 32, parent.size), "IVFC parent does not cover child");
            const auto hashes = block(level - 1, position / parent.block);
            const auto at = static_cast<std::size_t>(position % parent.block);
            std::copy_n(hashes.begin() + static_cast<std::ptrdiff_t>(at), 32, expected.begin());
        }
        require(sha256(bytes) == expected, "Switch package integrity check failed");
        if (level != levels.size() - 1) {
            require(verified_hash_blocks.size() < 4096, "IVFC cache exceeds bound");
            verified_hash_blocks.emplace(key, bytes);
        }
        return bytes;
    }
    Bytes romfs(std::uint64_t at, std::size_t size) {
        const auto& data = levels.back();
        require(size <= maximum_asset && inside(at, size, data.size), "RomFS range exceeds bound");
        Bytes result; result.reserve(size);
        while (result.size() < size) {
            if (check_cancelled) check_cancelled();
            const auto position = at + result.size();
            auto bytes = block(levels.size() - 1, position / data.block);
            const auto skip = static_cast<std::size_t>(position % data.block);
            const auto count = std::min(size - result.size(), bytes.size() - skip);
            result.insert(result.end(), bytes.begin() + static_cast<std::ptrdiff_t>(skip),
                          bytes.begin() + static_cast<std::ptrdiff_t>(skip + count));
        }
        return result;
    }
    void inventory() {
        const auto header = romfs(0, 80);
        require(u64(header, 0) == 80, "Unsupported RomFS header");
        const auto dir_offset = u64(header, 24), dir_size = u64(header, 32);
        const auto file_offset = u64(header, 56), file_size = u64(header, 64), data_offset = u64(header, 72);
        require(dir_size <= 16U * 1024U * 1024U && file_size <= 32U * 1024U * 1024U && data_offset < levels.back().size,
                "RomFS metadata exceeds bounds");
        const auto dirs = romfs(dir_offset, static_cast<std::size_t>(dir_size));
        const auto files = romfs(file_offset, static_cast<std::size_t>(file_size));
        struct Pending { std::uint32_t offset; std::string parent; unsigned depth; };
        std::vector<Pending> pending{{0, "", 0}};
        std::set<std::uint32_t> visited_dirs, visited_files;
        while (!pending.empty()) {
            auto item = std::move(pending.back()); pending.pop_back();
            require(item.depth <= 32 && visited_dirs.size() < 65536 && visited_dirs.insert(item.offset).second,
                    "Invalid RomFS directory graph");
            const auto d = slice(dirs, item.offset, 24);
            const auto name = checked_name(dirs, std::size_t{item.offset} + 24U, read32(d, 20));
            const auto path = name.empty() ? item.parent : item.parent + "/" + name;
            require(path.size() <= 2048 && pending.size() < 65536, "RomFS path graph exceeds bound");
            if (const auto sibling = read32(d, 4); sibling != 0xffffffffU)
                pending.push_back({sibling, item.parent, item.depth});
            if (const auto child = read32(d, 8); child != 0xffffffffU)
                pending.push_back({child, path, item.depth + 1U});
            for (auto at = read32(d, 12); at != 0xffffffffU;) {
                require(visited_files.size() < 100000 && visited_files.insert(at).second, "Invalid RomFS file graph");
                const auto f = slice(files, at, 32);
                const auto filename = checked_name(files, std::size_t{at} + 32U, read32(f, 28));
                const auto full = path + "/" + filename;
                const auto offset = u64(f, 8), size = u64(f, 16);
                require(inside(offset, size, levels.back().size - data_offset), "RomFS file exceeds data region");
                const bool music = filename.starts_with("ff6_bgm_") && filename.ends_with("_assets_all.bundle");
                if (full.starts_with(asset_directory) && (music || filename == catalog_name || filename == message_name)) {
                    require(size <= maximum_asset, "Switch music bundle exceeds limit");
                    require(selected.emplace(full, File{full, data_offset + offset, size}).second,
                            "Duplicate Switch music bundle");
                    if (music) bundles.push_back({full, size});
                }
                at = read32(f, 4);
            }
        }
        require(!bundles.empty() && selected.contains(std::string(asset_directory) + std::string(catalog_name)),
                "FFVI music bundles or catalog are missing");
        std::sort(bundles.begin(), bundles.end(), [](const auto& a, const auto& b) { return a.path < b.path; });
    }
    Impl(const std::filesystem::path& path, const std::filesystem::path& keys_path,
         std::function<void()> cancellation)
        : input(path, std::ios::binary), check_cancelled(std::move(cancellation)) {
        if (check_cancelled) check_cancelled();
        require(bool(input), "Unable to open supplied NSP");
        package_size = std::filesystem::file_size(path);
        require(package_size >= 16 && package_size <= 16ULL * 1024ULL * 1024ULL * 1024ULL, "NSP size exceeds supported range");
        std::ifstream key_file(keys_path, std::ios::binary);
        require(bool(key_file), "Unable to open supplied key file");
        const auto key_size = std::filesystem::file_size(keys_path);
        require(key_size > 0 && key_size <= 1024U * 1024U, "Key file size exceeds bound");
        Secret supplied{read_file(key_file, key_size, 0, static_cast<std::size_t>(key_size))};
        Secret header_key{selected_key(supplied.bytes, "header_key", 32)};
        const auto pfs = read_file(input, package_size, 0, 16);
        require(std::equal(pfs.begin(), pfs.begin() + 4, "PFS0"), "Input is not an NSP/PFS0 package");
        const auto count = read32(pfs, 4), string_size = read32(pfs, 8);
        require(count > 0 && count <= 4096 && string_size <= 1024U * 1024U, "NSP directory exceeds bound");
        const auto entries = read_file(input, package_size, 16, std::size_t{count} * 24U);
        const auto names = read_file(input, package_size, 16U + std::uint64_t{count} * 24U, string_size);
        const auto base = 16U + std::uint64_t{count} * 24U + string_size;
        std::vector<std::pair<std::uint64_t, std::uint64_t>> extents;
        bool found = false;
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto e = slice(entries, std::size_t{i} * 24U, 24);
            const auto offset = u64(e, 0), size = u64(e, 8);
            require(inside(base, offset, package_size) && inside(base + offset, size, package_size), "NSP member exceeds input");
            for (const auto& [a, b] : extents) require(!(offset < b && a < offset + size), "Overlapping NSP members");
            extents.emplace_back(offset, offset + size);
            const auto name = zero_name(names, read32(e, 16));
            if (!name.ends_with(".nca")) continue;
            require(size >= 0xc00, "Truncated NCA member");
            const auto raw = read_file(input, package_size, base + offset, 0xc00);
            Secret header{xts_header(header_key.bytes, raw)};
            const auto h = ByteView(header.bytes);
            require(std::equal(h.begin() + 0x200, h.begin() + 0x204, "NCA3"), "Key file cannot decrypt supported NCA3 header");
            require(u64(h, 0x208) == size, "NCA size disagrees with NSP member");
            if (h[0x205] != 0) continue;
            require(!found, "Multiple program NCAs are not supported");
            require(u64(h, 0x210) == ffvi_switch_title, "NSP is not the supported Final Fantasy VI base game");
            require(std::all_of(h.begin() + 0x230, h.begin() + 0x240, [](auto b) { return b == 0; }),
                    "Ticket/title-key encrypted NSP is not supported by this extractor yet");
            require(h[0x207] == 0, "Unsupported NCA key area");
            const auto raw_generation = std::max(h[0x206], h[0x220]);
            const unsigned generation = raw_generation > 0 ? unsigned(raw_generation) - 1U : 0U;
            require(generation <= 255, "Unsupported NCA key generation");
            constexpr char digits[] = "0123456789abcdef";
            std::string key_name = "key_area_key_application_";
            key_name += digits[generation >> 4U]; key_name += digits[generation & 15U];
            Secret area{selected_key(supplied.bytes, key_name, 16)};
            Secret keys{aes(area.bytes, h.subspan(0x300, 64), true)};
            body_key.bytes.assign(keys.bytes.begin() + 32, keys.bytes.begin() + 48);
            nca_start = base + offset;
            for (std::size_t s = 0; s < 4; ++s) {
                const auto start = std::uint64_t{read32(h, 0x240 + s * 16)} * 512U;
                const auto end = std::uint64_t{read32(h, 0x244 + s * 16)} * 512U;
                if (!start) continue;
                require(start >= 0xc00 && end >= start && end <= size, "NCA section exceeds member");
                const auto fs = h.subspan(0x400 + s * 512, 512);
                const auto digest = sha256(fs);
                require(std::equal(digest.begin(), digest.end(), h.begin() + static_cast<std::ptrdiff_t>(0x280 + s * 32)),
                        "NCA section-header hash differs");
                Section section{start, end - start};
                std::reverse_copy(fs.begin() + 0x140, fs.begin() + 0x148, section.nonce.begin());
                if (s == 0 && fs[2] == 1 && fs[3] == 2 && fs[4] == 3)
                    program = section;
                if (fs[2] != 0 || fs[3] != 3) continue;
                require(!found && fs[4] == 3, "Unsupported or duplicate NCA RomFS encryption profile");
                require(std::equal(fs.begin() + 8, fs.begin() + 12, "IVFC") && read32(fs, 12) == 0x20000 &&
                            read32(fs, 16) == 32 && read32(fs, 20) == 7,
                        "Unsupported IVFC profile");
                assets = section;
                for (std::size_t l = 0; l < 6; ++l) {
                    const auto p = 24 + l * 24;
                    const auto exponent = read32(fs, p + 16);
                    require(exponent >= 9 && exponent <= 16, "Unsupported IVFC block size");
                    levels[l] = {u64(fs, p), u64(fs, p + 8), std::size_t{1} << exponent};
                    require(levels[l].size > 0 && inside(levels[l].offset, levels[l].size, assets.size), "IVFC level exceeds section");
                }
                require(levels[0].size <= levels[0].block, "IVFC root spans multiple blocks");
                std::copy_n(fs.begin() + 0xc8, 32, root_hash.begin());
                found = true;
            }
            require(found, "FFVI program NCA has no supported base RomFS");
        }
        require(found, "NSP has no supported FFVI program NCA");
        inventory();
    }
};
SwitchMusicPackage::SwitchMusicPackage(const std::filesystem::path& nsp, const std::filesystem::path& keys,
                                     std::function<void()> check_cancelled)
    : impl_(std::make_unique<Impl>(nsp, keys, std::move(check_cancelled))) {}
SwitchMusicPackage::~SwitchMusicPackage() = default;
std::span<const SwitchMusicBundle> SwitchMusicPackage::music_bundles() const { return impl_->bundles; }
Bytes SwitchMusicPackage::read_music_bundle(std::string_view path) {
    const auto item = impl_->selected.find(std::string(path));
    require(item != impl_->selected.end(), "Requested file is not selected music data");
    return impl_->romfs(item->second.offset, static_cast<std::size_t>(item->second.size));
}
Bytes SwitchMusicPackage::read_music_catalog_bundle() {
    return read_music_bundle(std::string(asset_directory) + std::string(catalog_name));
}
Bytes SwitchMusicPackage::read_message_bundle() {
    return read_music_bundle(std::string(asset_directory) + std::string(message_name));
}
Bytes SwitchMusicPackage::controller_text() {
    // Base release, ExeFS/main NSO text. Authenticate the compressed range
    // before decoding any operands. No executable data is installed or run.
    constexpr std::size_t offset = 0x81c1, length = 0x179e654;
    Bytes compressed;
    compressed.reserve(length);
    while (compressed.size() < length) {
        if (impl_->check_cancelled) impl_->check_cancelled();
        append(compressed, impl_->decrypted(impl_->program, offset + compressed.size(),
               std::min<std::size_t>(length - compressed.size(), 1U << 20)));
    }
    require(hex(sha256(compressed)) ==
                "b84dfe5e5d01987b4860a0852296647df0cd71d6bf18f7206c5582bffe41e32f",
            "Unsupported Switch controller revision");
    return decompress(compressed, 0x2ccb238, 2);
}

Bytes SwitchMusicPackage::diagonal_rules() {
    // The revision check in controller_text pins GetAngleDir8 and MoveTo.
    // Read the two half-widths in degrees. Travel uses the native grid and
    // the geometric diagonal length, independent of the Switch walk rate.
    const auto text = controller_text();
    const auto operand = [&](unsigned pos) { return (read32(text, pos) >> 5U) & 0xffffU; };
    const auto length = std::bit_cast<float>(operand(0x1f97f20) | (operand(0x1f97f24) << 16U));
    const auto sector = std::bit_cast<float>(operand(0x195439c) << 16U);
    const auto imm = (read32(text, 0x1954398) >> 13U) & 255U;
    require(imm >= 32 && imm < 64, "Unsupported direction adjustment");
    const auto adjustment = std::bit_cast<float>(0x41000000U | ((imm - 32U) << 19U));
    require(sector == 45 && adjustment == 15 && length == std::sqrt(2.0f),
            "Unsupported diagonal movement rules");
    return {static_cast<std::uint8_t>((sector + adjustment) / 2),
            static_cast<std::uint8_t>((sector - adjustment) / 2)};
}

Bytes SwitchMusicPackage::dash_timing() {
    // The compressed section digest above pins the controller, instructions
    // and item predicate. Only four semantic durations leave this reader.
    const auto text = controller_text();
    const auto scalar = [&](unsigned address) {
        const auto low = (read32(text, address) >> 5U) & 0xffffU;
        const auto high = (read32(text, address + 4) >> 5U) & 0xffffU;
        return std::bit_cast<float>(low | (high << 16U));
    };
    // FieldPlayer.GetMoveSpeed divides the base interval by the movement
    // multiplier. CanDash doubles Walk by addition, but scales Dash by FMOV.
    const auto interval = scalar(0x25c7120);
    const auto walk = scalar(0x25c67f4), dash = scalar(0x25c6858);
    const auto immediate = (read32(text, 0x25c68a0) >> 13U) & 255U;
    require((immediate & 0xf0U) == 0x70U, "Unexpected movement multiplier range");
    const auto boost = std::bit_cast<float>(0x3f800000U | ((immediate & 15U) << 19U));
    Bytes durations;
    for (const float rate : {walk, dash, walk + walk, dash * boost}) {
        require(rate > 0 && interval > 0, "Invalid movement rate");
        const auto ticks = std::lround(60.0 * interval / rate);
        require(ticks >= 1 && ticks <= 16, "Unsupported movement duration");
        durations.push_back(static_cast<std::uint8_t>(ticks));
    }
    return durations;
}

SwitchOperaTiming SwitchMusicPackage::opera_timing() {
    const auto text = controller_text();
    const auto half = [&](unsigned pos) { return (read32(text, pos) >> 5U) & 0xffffU; };
    const auto scalar = [&](unsigned pos) {
        return std::bit_cast<float>(half(pos) | (half(pos + 4) << 16U));
    };
    const auto clock = [&](unsigned pos) {
        return std::bit_cast<double>((std::uint64_t{half(pos)} << 16U) |
               (std::uint64_t{half(pos + 4)} << 32U) | (std::uint64_t{half(pos + 8)} << 48U));
    };
    // These FMOV single-precision operands all lie in the same exponent range.
    const auto immediate = [&](unsigned pos) {
        const auto bits = (read32(text, pos) >> 13U) & 255U;
        require(bits < 64, "Unexpected Opera timer operand");
        return std::bit_cast<float>(0x40000000U | (bits << 19U));
    };
    const auto ms = [](double s) { return static_cast<std::uint32_t>(std::lround(s * 1000)); };
    SwitchOperaTiming timing;
    // PlayDanceStage uses one timeline, including a lead-in before PlayBgm.
    const auto start = clock(0x2439088);
    unsigned i = 0;
    for (auto pos : {0x2439110U, 0x243919cU, 0x2439228U, 0x24392b4U, 0x2439340U})
        timing.duet_ms[i++] = ms(clock(pos) - start);
    // PlayOperaEvent resets local time at scene cuts. Map the three relevant
    // clip origins to the uncut English recording, calibrated against the
    // vocal entry and matching accompaniment. Preserve intra-clip intervals.
    const double lead = scalar(0x243a93c);
    const double first = 20.0 - lead, second = 55.55 - lead, balcony = 149.0 - lead;
    timing.aria_ms = {ms(first + immediate(0x243c77c)), ms(second),
                      ms(second + scalar(0x243c92c)), ms(balcony + scalar(0x243bc24)),
                      ms(balcony + scalar(0x243bca0))};
    timing.second_prompt_ms = ms(immediate(0x243c7f0) - immediate(0x243c77c));
    i = 0;
    for (auto pos : {0x243c684U, 0x243ca44U, 0x243c8c4U})
        timing.choice_quarters[i++] = static_cast<std::uint8_t>(immediate(pos) * 4);
    return timing;
}
std::vector<UnityTextAsset> extract_unity_text_assets(ByteView input) {
    require(input.size() <= maximum_asset, "Unity bundle exceeds size bound");
    Cursor header{input, 0, false};
    require(header.zero() == "UnityFS", "Unsupported Unity bundle signature");
    const auto version = header.integer(4);
    require(version == 7 || version == 8, "Unsupported Unity bundle version");
    (void)header.zero(); (void)header.zero();
    require(header.integer(8) == input.size(), "Unity bundle size differs");
    const auto packed = header.integer(4), unpacked = header.integer(4), flags = header.integer(4);
    require(packed <= maximum_asset && unpacked <= 16U * 1024U * 1024U && (flags & ~0x3ffU) == 0 && (flags & 0x40U),
            "Unsupported Unity bundle flags");
    header.align(16);
    ByteView info_bytes;
    const bool at_end = (flags & 0x80U) != 0;
    if (at_end) {
        require(packed <= input.size() - header.at, "Unity block directory exceeds input");
        info_bytes = input.last(static_cast<std::size_t>(packed));
    } else info_bytes = header.take(static_cast<std::size_t>(packed));
    const auto info_data = decompress(info_bytes, static_cast<std::size_t>(unpacked), static_cast<unsigned>(flags & 0x3fU));
    Cursor info{info_data, 16, false};
    const auto count = info.integer(4);
    require(count > 0 && count <= 65536, "Unity block count exceeds limit");
    struct Block { std::size_t size, packed; unsigned flags; };
    std::vector<Block> blocks;
    std::size_t output_size = 0;
    for (std::uint64_t i = 0; i < count; ++i) {
        const auto size = info.integer(4), compressed = info.integer(4), codec = info.integer(2);
        require(size <= maximum_asset - output_size && compressed <= maximum_asset && (codec & ~0x7fU) == 0,
                "Unity block sizes or flags exceed limit");
        output_size += static_cast<std::size_t>(size);
        blocks.push_back({static_cast<std::size_t>(size), static_cast<std::size_t>(compressed), static_cast<unsigned>(codec)});
    }
    const auto files = info.integer(4);
    require(files > 0 && files <= 1024, "Unity directory count exceeds limit");
    struct Entry { std::size_t offset, size; unsigned flags; std::string name; };
    std::vector<Entry> directory;
    for (std::uint64_t i = 0; i < files; ++i) {
        const auto offset = info.integer(8), size = info.integer(8), kind = info.integer(4);
        require(inside(offset, size, output_size), "Unity directory range exceeds data");
        directory.push_back({static_cast<std::size_t>(offset), static_cast<std::size_t>(size), static_cast<unsigned>(kind), info.zero()});
    }
    require(info.at == info.data.size(), "Unexpected Unity block metadata tail");
    if (flags & 0x200U) header.align(16);
    Bytes decoded; decoded.reserve(output_size);
    for (const auto& b : blocks) {
        const auto raw = header.take(b.packed);
        const auto bytes = decompress(raw, b.size, b.flags & 0x3fU);
        decoded.insert(decoded.end(), bytes.begin(), bytes.end());
    }
    require(header.at == input.size() - (at_end ? static_cast<std::size_t>(packed) : 0), "Unexpected Unity data tail");
    std::vector<UnityTextAsset> result;
    std::size_t extracted_size = 0;
    std::set<std::string> asset_names;
    for (const auto& file : directory) {
        if ((file.flags & 4U) == 0) continue;
        auto assets = serialized_texts(slice(decoded, file.offset, file.size));
        for (const auto& asset : assets) {
            require(asset.data.size() <= maximum_asset - extracted_size &&
                        asset_names.size() < 4096 && asset_names.insert(asset.name).second,
                    "Duplicate or oversized Unity TextAssets");
            extracted_size += asset.data.size();
        }
        result.insert(result.end(), std::make_move_iterator(assets.begin()), std::make_move_iterator(assets.end()));
    }
    require(!result.empty(), "Unity music bundle contains no TextAssets");
    return result;
}
} // namespace ff6
