#pragma once
#include "ff6/bytes.hpp"
#include <algorithm>
#include <array>

namespace ff6::movie_audio {
inline constexpr char extension[] = ".ff6xa";
// One independently readable block per stereo XA sector. Keep the eight
// distinct control bytes and 112 data bytes in each of its 18 sound groups.
// Four signed history samples replace all sector framing and padding.
inline constexpr std::size_t groups = 18, group_bytes = 120;
inline constexpr std::size_t block_bytes = 8 + groups * group_bytes;
inline constexpr std::size_t pcm_bytes = groups * 4 * 28 * 4;
inline constexpr std::uint32_t rate = 37800;
inline constexpr std::size_t header_bytes = 44;
inline constexpr std::size_t max_blocks = 4096;

struct Predictor {
    std::int32_t last = 0, prior = 0;
    std::int32_t next(unsigned nibble, unsigned control) {
        constexpr int recent[]{0, 60, 115, 98}, older[]{0, 0, -52, -55};
        const auto filter = control >> 4;
        const auto shift = control & 15;
        if (filter >= 4 || shift > 12) throw std::runtime_error("Invalid XA control");
        const auto residual = static_cast<std::int32_t>(nibble ^ 8U) - 8;
        const auto prediction = (recent[filter] * last + older[filter] * prior + 32) >> 6;
        prior = last;
        last = std::clamp(prediction + residual * (4096 >> shift), -32768, 32767);
        return last;
    }
};

using History = std::array<Predictor, 2>;
template <typename Emit>
void decode_group(ByteView group, History& history, Emit emit) {
    if (group.size() != group_bytes) throw std::runtime_error("Incomplete XA sound group");
    for (unsigned pair = 0; pair < 4; ++pair) {
        for (unsigned row = 0; row < 28; ++row) {
            const auto code = group[8 + 4 * row + pair];
            emit(history[0].next(code & 15U, group[2 * pair]));
            emit(history[1].next(code >> 4, group[2 * pair + 1]));
        }
    }
}

inline Bytes pack(ByteView sectors) {
    Bytes packed;
    History history{};
    while (!sectors.empty()) {
        const auto sector = slice(sectors, 0, 2352);
        sectors = sectors.subspan(2352);
        if (!(sector[18] & 4)) continue;
        if (sector[19] != 1 || packed.size() >= max_blocks * block_bytes)
            throw std::runtime_error("Unexpected XA movie audio format");
        for (const auto& channel : history) {
            append16(packed, static_cast<std::uint16_t>(channel.last));
            append16(packed, static_cast<std::uint16_t>(channel.prior));
        }
        for (std::size_t i = 0; i < groups; ++i) {
            auto source = sector.subspan(24 + i * 128, 128);
            append(packed, source.subspan(4, 8));
            append(packed, source.subspan(16));
            decode_group(ByteView(packed).last(group_bytes), history, [](int) {});
        }
    }
    if (packed.empty()) throw std::runtime_error("Missing movie audio");
    return packed;
}

inline std::size_t wave_size(ByteView packed) {
    if (packed.empty() || packed.size() % block_bytes || packed.size() > max_blocks * block_bytes)
        throw std::runtime_error("Invalid movie audio size");
    return header_bytes + (packed.size() / block_bytes) * pcm_bytes;
}

// Expose PCM as an ordinary little-endian stereo WAVE file. A media read
// may start halfway through a sample or request just part of the header.
inline Bytes read_wave(ByteView packed, std::size_t offset, std::size_t count) {
    const auto size = wave_size(packed);
    if (offset > size || count > size - offset) throw std::runtime_error("Invalid movie audio range");
    Bytes result, chunk;
    result.reserve(count);
    auto take = [&](std::size_t start) {
        auto part = ByteView(chunk).subspan(start);
        append(result, part.first(std::min(count - result.size(), part.size())));
    };
    if (offset < header_bytes) {
        chunk = {'R','I','F','F'};
        append32(chunk, static_cast<std::uint32_t>(size - 8));
        chunk.insert(chunk.end(), {'W','A','V','E','f','m','t',' '});
        append32(chunk, 16);
        append16(chunk, 1);
        append16(chunk, 2);
        append32(chunk, rate);
        append32(chunk, rate * 4);
        append16(chunk, 4);
        append16(chunk, 16);
        chunk.insert(chunk.end(), {'d','a','t','a'});
        append32(chunk, static_cast<std::uint32_t>(size - header_bytes));
        take(offset);
        offset += result.size();
    }
    chunk.reserve(pcm_bytes);
    while (result.size() < count) {
        const auto position = offset - header_bytes;
        const auto block = packed.subspan(position / pcm_bytes * block_bytes, block_bytes);
        History history{};
        for (std::size_t i = 0; i < history.size(); ++i)
            history[i] = {signed16(read16(block, 4 * i)), signed16(read16(block, 4 * i + 2))};
        chunk.clear();
        for (std::size_t i = 0; i < groups; ++i)
            decode_group(block.subspan(8 + i * group_bytes, group_bytes), history,
                         [&](int sample) { append16(chunk, static_cast<std::uint16_t>(sample)); });
        take(position % pcm_bytes);
        offset += pcm_bytes - position % pcm_bytes;
    }
    return result;
}
} // namespace ff6::movie_audio
