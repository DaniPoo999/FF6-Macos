#include "ff6/pixel_music.hpp"
#include "ff6/io.hpp"
#include <algorithm>
#include <set>

namespace ff6 {
namespace {
[[noreturn]] void invalid(std::string_view reason) {
    throw std::runtime_error("Pixel Remaster music: " + std::string(reason));
}
bool tag(ByteView b, std::size_t at, std::string_view value) {
    const auto bytes = slice(b, at, value.size());
    return std::equal(bytes.begin(), bytes.end(), value.begin(), value.end());
}
std::uint16_t be16(ByteView b, std::size_t at) {
    const auto s = slice(b, at, 2);
    return static_cast<std::uint16_t>((std::uint32_t{s[0]} << 8U) | s[1]);
}
std::uint32_t be32(ByteView b, std::size_t at) {
    return (std::uint32_t{be16(b, at)} << 16U) | be16(b, at + 2);
}
std::uint64_t read64(ByteView b, std::size_t at) {
    return read32(b, at) | (std::uint64_t{read32(b, at + 4)} << 32U);
}
void append64(Bytes& b, std::uint64_t n) {
    append32(b, static_cast<std::uint32_t>(n));
    append32(b, static_cast<std::uint32_t>(n >> 32U));
}
constexpr auto crc_table() {
    std::array<std::uint16_t, 256> result{};
    for (std::uint32_t n = 0; n < result.size(); ++n) {
        std::uint32_t c = n << 8U;
        for (unsigned bit = 0; bit < 8; ++bit)
            c = ((c << 1U) ^ ((c & 0x8000U) ? 0x8005U : 0U)) & 0xffffU;
        result[n] = static_cast<std::uint16_t>(c);
    }
    return result;
}
bool valid_crc(ByteView b) {
    static constexpr auto table = crc_table();
    std::uint16_t crc = 0;
    for (const auto byte : b)
        crc = static_cast<std::uint16_t>((crc << 8U) ^ table[(crc >> 8U) ^ byte]);
    return crc == 0;
}
void validate_info(const StreamedMusicInfo& info) {
    if (info.sample_rate < 8000 || info.sample_rate > 192000 ||
        info.frame_count == 0 || info.frame_count > std::uint64_t{info.sample_rate} * 3600U)
        invalid("invalid sample rate or duration");
    if (info.loop && ((*info.loop)[0] >= (*info.loop)[1] ||
                      (*info.loop)[1] > info.frame_count))
        invalid("invalid sample loop");
}
struct Material {
    ByteView hca;
    std::uint16_t header_size = 0;
    std::uint16_t block_size = 0;
    std::uint32_t blocks = 0;
    std::uint32_t sample_rate = 0;
    std::uint8_t key_start = 0;
    bool wrapped = false;
};
// Independently implemented format reader. Layout references: vgmstream's
// src/meta/sqex_sead.c (MAB/HCA framing) and FFmpeg's libavformat/hca.c.
// No decoder, key table, artwork, recording or original program code is stored.
Material material(ByteView mab) {
    if (mab.size() > pixel_music_file_limit || mab.size() < 0x50 ||
        !tag(mab, 0, "mabf") || mab[4] != 2 || read16(mab, 6) != 0x10 ||
        read32(mab, 12) != mab.size()) invalid("unsupported MAB header");
    const auto name_length = mab[9] == 0 ? 15U : unsigned{mab[9]};
    const auto sections = (0x10U + name_length + 1U + 15U) & ~15U;
    if (!tag(mab, sections, "musc") || !tag(mab, sections + 16, "inst") ||
        !tag(mab, sections + 32, "mtrl")) invalid("missing MAB material table");
    const auto table_offset = read32(mab, sections + 40);
    const auto table = slice(mab, table_offset, 20);
    if (read16(table, 2) != 16 || read16(table, 4) != 1)
        invalid("only single-material music is supported");
    const auto relative = read32(table, 16);
    if (relative < 20) invalid("invalid MAB material pointer");
    const auto m = slice(mab, std::size_t{table_offset} + relative, 32);
    if (m[0] != 1 || read16(m, 2) != 32 || m[4] != 2 || m[5] != 7)
        invalid("music requires a stereo HCA material");
    const auto extra_length = read32(m, 20);
    const auto stream_length = read32(m, 24);
    if (extra_length < 16 || stream_length > pixel_music_file_limit)
        invalid("invalid MAB audio lengths");
    const auto extra_offset = std::size_t{table_offset} + relative + 32;
    const auto extra = slice(mab, extra_offset, extra_length);
    if (extra[0] != 1 || extra[1] != 16 || extra[13] > 1)
        invalid("unsupported MAB audio wrapper");
    Material result;
    result.hca = slice(mab, extra_offset + 16,
                       std::size_t{extra_length} - 16 + stream_length);
    const auto parsed = inspect_pixel_music_hca(result.hca, result.hca.size());
    result.header_size = parsed.header_size;
    result.block_size = parsed.block_size;
    result.blocks = static_cast<std::uint32_t>(parsed.encoded_frame_count / 1024U);
    result.sample_rate = parsed.info.sample_rate;
    if (result.header_size + 16U != extra_length || result.header_size != read16(extra, 2) ||
        result.block_size != read16(extra, 4) || result.sample_rate != read32(m, 8))
        invalid("MAB and HCA formats differ");
    result.wrapped = extra[13] != 0;
    result.key_start = static_cast<std::uint8_t>(read16(m, 28));
    return result;
}
PixelMusicXorKey derive_key(const Material& m) {
    PixelMusicXorKey key{};
    if (!m.wrapped) return key;
    std::array<bool, 256> found{};
    for (std::size_t block = 0; block < m.blocks; ++block) {
        for (std::size_t byte = 0; byte < 2; ++byte) {
            const auto displacement = block * m.block_size + byte;
            const auto slot = (m.key_start + displacement) % key.size();
            const auto value = static_cast<std::uint8_t>(m.hca[m.header_size + displacement] ^ 0xffU);
            if (found[slot] && key[slot] != value)
                invalid("inconsistent HCA wrapper frame markers");
            found[slot] = true;
            key[slot] = value;
        }
    }
    if (std::find(found.begin(), found.end(), false) != found.end())
        invalid("HCA wrapper needs a table inferred from a longer compatible track");
    return key;
}
PixelMusicHca extract(const Material& m, ByteView wrapper_key) {
    PixelMusicHca result;
    result.bytes.assign(m.hca.begin(), m.hca.end());
    if (m.wrapped) {
        PixelMusicXorKey inferred{};
        if (wrapper_key.empty()) {
            inferred = derive_key(m);
            wrapper_key = inferred;
        }
        if (wrapper_key.size() != 256) invalid("invalid inferred HCA wrapper table");
        for (std::size_t i = m.header_size; i < result.bytes.size(); ++i)
            result.bytes[i] ^= wrapper_key[(m.key_start + i - m.header_size) % 256];
    }
    for (std::size_t block = 0; block < m.blocks; ++block) {
        const auto frame = slice(result.bytes, m.header_size + block * m.block_size, m.block_size);
        if (frame[0] != 0xff || frame[1] != 0xff || !valid_crc(frame))
            invalid("HCA frame checksum failed");
    }
    static_cast<PixelMusicHcaHeader&>(result) = inspect_pixel_music_hca(result.bytes, result.bytes.size());
    return result;
}
void validate_hca_rate(std::uint32_t rate) {
    // The v1 HCA decoder only accepts the source soundtrack's native rate.
    if (rate != 44100) invalid("unsupported HCA sample rate");
}
void validate_entry(const PixelMusicEntry& e) {
    if (e.file.format == PixelMusicFormat::hca) validate_hca_rate(e.file.info.sample_rate);
    else if (e.file.format != PixelMusicFormat::caf) invalid("unknown recording format");
    validate_info(e.file.info);
    if (!e.file.byte_size || e.file.byte_size > pixel_music_file_limit)
        invalid("invalid indexed audio size");
}
std::size_t block_count(const PixelMusicFile& file) {
    return (static_cast<std::size_t>(file.byte_size) + pixel_music_block_size - 1) / pixel_music_block_size;
}
} // namespace

PixelMusicHcaHeader inspect_pixel_music_hca(ByteView header, std::uint64_t size) {
    PixelMusicHcaHeader result;
    if (header.size() < 42) invalid("truncated HCA header");
    if (!tag(header, 0, std::string_view("HCA\0", 4)) ||
        !tag(header, 8, std::string_view("fmt\0", 4)) ||
        !tag(header, 24, "comp") || header[12] != 2)
        invalid("unsupported HCA header");
    result.header_size = be16(header, 6);
    const auto blocks = be32(header, 16);
    result.block_size = be16(header, 28);
    result.info.sample_rate = (std::uint32_t{header[13]} << 16U) |
                         (std::uint32_t{header[14]} << 8U) | header[15];
    validate_hca_rate(result.info.sample_rate);
    if (be16(header, 4) != 0x0200 || result.header_size < 42 ||
        result.block_size < 8 || blocks == 0 ||
        std::uint64_t{result.header_size} +
            std::uint64_t{blocks} * result.block_size != size ||
        !valid_crc(slice(header, 0, result.header_size)))
        invalid("invalid HCA framing or checksum");
    header = header.first(result.header_size);
    result.encoder_delay = be16(header, 20);
    result.encoder_padding = be16(header, 22);
    result.encoded_frame_count = std::uint64_t{blocks} * 1024U;
    if (result.encoder_delay + result.encoder_padding >= result.encoded_frame_count)
        invalid("invalid HCA encoder padding");
    result.info.frame_count = result.encoded_frame_count - result.encoder_delay - result.encoder_padding;
    bool cipher = false;
    bool loop = false;
    for (std::size_t at = 40; at < result.header_size - 2U;) {
        if (at + 4 > result.header_size - 2U) invalid("truncated HCA metadata chunk");
        const auto id = slice(header, at, 4);
        if (tag(id, 0, std::string_view("pad\0", 4))) break;
        if (tag(id, 0, "loop")) {
            if (loop) invalid("duplicate HCA loop");
            loop = true;
            const auto start = std::uint64_t{be32(header, at + 4)} * 1024U +
                               be16(header, at + 12);
            const auto end_block = be32(header, at + 8);
            const auto end_pad = be16(header, at + 14);
            const auto end = (std::uint64_t{end_block} + 1U) * 1024U;
            if (start < result.encoder_delay || end < end_pad + result.encoder_delay ||
                end_block >= blocks) invalid("invalid HCA loop framing");
            result.info.loop = std::array<std::uint64_t, 2>{
                start - result.encoder_delay, end - end_pad - result.encoder_delay};
            at += 16;
        } else if (tag(id, 0, "ciph")) {
            if (cipher || be16(header, at + 4) != 0)
                invalid("unsupported inner HCA encryption");
            cipher = true;
            at += 6;
        } else if (tag(id, 0, std::string_view("ath\0", 4))) {
            (void)slice(header, at, 6);
            at += 6;
        } else if (tag(id, 0, std::string_view("rva\0", 4))) {
            (void)slice(header, at, 8);
            at += 8;
        } else {
            invalid("unsupported HCA metadata chunk");
        }
        if (at > result.header_size - 2U) invalid("HCA chunk exceeds header");
    }
    if (!cipher) invalid("missing HCA encryption declaration");
    validate_info(result.info);
    return result;
}

PixelMusicXorKey derive_pixel_music_xor_key(ByteView mab) {
    const auto m = material(mab);
    const auto key = derive_key(m);
    (void)extract(m, key); // Every frame must independently confirm the inference.
    return key;
}
PixelMusicHca extract_pixel_music_hca(ByteView mab, ByteView wrapper_key) {
    return extract(material(mab), wrapper_key);
}
std::string pixel_music_filename(std::uint8_t song, bool alternate, PixelMusicFormat format) {
    return std::to_string(song) + (alternate ? "-1" : "-0") +
           (format == PixelMusicFormat::hca ? ".hca" : ".caf");
}
Bytes encode_pixel_music_index(std::span<const PixelMusicEntry> entries) {
    if (entries.empty() || entries.size() > 512) invalid("invalid index entry count");
    std::vector<PixelMusicEntry> ordered(entries.begin(), entries.end());
    auto key = [](const auto& e) { return unsigned{e.song} * 2U + unsigned{e.alternate}; };
    std::sort(ordered.begin(), ordered.end(), [&](const auto& a, const auto& b) { return key(a) < key(b); });
    Bytes out{'F','F','6','P','M','U','S','1'};
    const bool blocked = !ordered.front().file.blocks.empty();
    const auto format = ordered.front().file.format;
    if (format == PixelMusicFormat::hca && !blocked) invalid("HCA requires block hashes");
    if (blocked) out[7] = format == PixelMusicFormat::hca ? '3' : '2';
    append32(out, static_cast<std::uint32_t>(ordered.size()));
    append32(out, 72);
    std::set<unsigned> seen;
    for (const auto& e : ordered) {
        validate_entry(e);
        if (e.file.format != format) invalid("mixed recording formats");
        if (e.file.blocks.size() != (blocked ? block_count(e.file) : 0))
            invalid("invalid indexed block count");
        if (!seen.insert(key(e)).second) invalid("duplicate indexed song");
        out.push_back(e.song);
        out.push_back(static_cast<std::uint8_t>((e.alternate ? 1U : 0U) | (e.file.info.loop ? 2U : 0U)));
        append16(out, 0);
        append32(out, e.file.info.sample_rate);
        append64(out, e.file.info.frame_count);
        append64(out, e.file.info.loop ? (*e.file.info.loop)[0] : 0);
        append64(out, e.file.info.loop ? (*e.file.info.loop)[1] : 0);
        append64(out, e.file.byte_size);
        append(out, e.file.digest);
    }
    // V2 (CAF) and V3 (HCA) keep the 72-byte records, followed by their compressed-block
    // hashes in record order. Cover both the mapping and hashes together.
    if (blocked) {
        for (const auto& e : ordered)
            for (const auto& digest : e.file.blocks) append(out, digest);
        append(out, sha256(out));
    }
    return out;
}
std::vector<PixelMusicEntry> decode_pixel_music_index(ByteView bytes) {
    if (bytes.size() < 16 || bytes.size() > pixel_music_index_limit ||
        !tag(bytes, 0, "FF6PMUS") || (bytes[7] != '1' && bytes[7] != '2' && bytes[7] != '3') || read32(bytes, 12) != 72)
        invalid("unsupported music index");
    const auto count = read32(bytes, 8);
    const bool blocked = bytes[7] != '1';
    std::size_t cursor = 16 + std::size_t{count} * 72;
    if (!count || count > 512 || bytes.size() < cursor)
        invalid("invalid music index length");
    if (blocked) {
        if (bytes.size() < cursor + sizeof(Digest)) invalid("truncated music index");
        const auto body = bytes.first(bytes.size() - sizeof(Digest));
        if (!std::ranges::equal(sha256(body), bytes.last(sizeof(Digest))))
            invalid("music index SHA-256 does not match");
        bytes = body;
    }
    std::vector<PixelMusicEntry> entries;
    std::set<unsigned> seen;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto b = slice(bytes, 16 + i * 72U, 72);
        if ((b[1] & ~3U) || read16(b, 2)) invalid("unsupported music index flags");
        PixelMusicEntry e;
        if (bytes[7] == '3') e.file.format = PixelMusicFormat::hca;
        e.song = b[0];
        e.alternate = (b[1] & 1U) != 0;
        e.file.info = {read32(b, 4), read64(b, 8), std::nullopt};
        if (b[1] & 2U) e.file.info.loop = std::array<std::uint64_t, 2>{read64(b, 16), read64(b, 24)};
        else if (read64(b, 16) || read64(b, 24)) invalid("unexpected music loop values");
        e.file.byte_size = read64(b, 32);
        std::copy(b.begin() + 40, b.end(), e.file.digest.begin());
        validate_entry(e);
        if (!seen.insert(unsigned{e.song} * 2U + unsigned{e.alternate}).second)
            invalid("duplicate indexed song");
        if (blocked) {
            const auto n = block_count(e.file);
            if (n > (bytes.size() - cursor) / sizeof(Digest)) invalid("missing audio block hashes");
            e.file.blocks.resize(n);
            for (auto& digest : e.file.blocks) {
                std::copy_n(bytes.data() + cursor, digest.size(), digest.begin());
                cursor += digest.size();
            }
        }
        entries.push_back(std::move(e));
    }
    if (cursor != bytes.size()) invalid("unexpected music index data");
    return entries;
}
void write_pixel_music_index(const std::filesystem::path& directory,
                            std::span<const PixelMusicEntry> entries) {
    if (entries.empty() || entries.size() > 512) invalid("invalid index entry count");
    std::vector<PixelMusicEntry> indexed(entries.begin(), entries.end());
    for (auto& e : indexed) {
        validate_entry(e);
        const auto path = directory / pixel_music_filename(e.song, e.alternate, e.file.format);
        if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)))
            invalid("indexed audio is not a regular file");
        const auto audio = read_file(path, pixel_music_file_limit);
        if (audio.size() != e.file.byte_size || sha256(audio) != e.file.digest)
            invalid("indexed audio does not match conversion");
        e.file.blocks.clear();
        for (ByteView rest(audio); !rest.empty();) {
            const auto block = rest.first(std::min(rest.size(), pixel_music_block_size));
            e.file.blocks.push_back(sha256(block));
            rest = rest.subspan(block.size());
        }
    }
    write_new_file(directory / pixel_music_index_filename, encode_pixel_music_index(indexed));
}
} // namespace ff6
