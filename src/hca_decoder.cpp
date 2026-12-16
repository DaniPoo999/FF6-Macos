// SPDX-License-Identifier: LGPL-2.1-or-later
// Built separately against the pinned FFmpeg sources by build_ffmpeg.py.
#include "hca_decoder.hpp"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
}
#include <cstring>
#include <memory>
#include <new>

namespace {
struct Voice {
    AVCodecContext* codec = nullptr;
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    SwrContext* converter = nullptr;
    ~Voice() {
        swr_free(&converter);
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&codec);
    }
};
void* create(const std::uint8_t* header, unsigned size, unsigned rate, unsigned stride) {
    if (!header || size < 42 || size > 65535 || rate != 44100 || stride < 8 || stride > 65535)
        return nullptr;
    auto v = std::unique_ptr<Voice>(new (std::nothrow) Voice);
    const auto* decoder = avcodec_find_decoder(AV_CODEC_ID_HCA);
    if (!decoder || !v || !v->packet || !v->frame) return nullptr;
    auto* c = v->codec = avcodec_alloc_context3(decoder);
    if (!c) return nullptr;
    c->sample_rate = static_cast<int>(rate);
    av_channel_layout_default(&c->ch_layout, 2);
    c->block_align = static_cast<int>(stride);
    // FFmpeg's HCA demuxer appends ten bytes for the optional cipher
    // parameters. Only unencrypted streams are accepted by the host.
    c->extradata_size = static_cast<int>(size) + 10;
    c->extradata = static_cast<std::uint8_t*>(av_mallocz(size + 10 + AV_INPUT_BUFFER_PADDING_SIZE));
    if (!c->extradata) return nullptr;
    std::memcpy(c->extradata, header, size);
    if (avcodec_open2(c, decoder, nullptr) < 0 || c->sample_fmt != AV_SAMPLE_FMT_FLTP ||
        c->ch_layout.nb_channels != 2 || c->sample_rate != static_cast<int>(rate) ||
        c->block_align != static_cast<int>(stride) ||
        swr_alloc_set_opts2(&v->converter, &c->ch_layout, AV_SAMPLE_FMT_S16P, c->sample_rate,
                            &c->ch_layout, c->sample_fmt, c->sample_rate, 0, nullptr) < 0 ||
        swr_init(v->converter) < 0) return nullptr;
    return v.release();
}
void destroy(void* voice) { delete static_cast<Voice*>(voice); }
void reset(void* voice) { avcodec_flush_buffers(static_cast<Voice*>(voice)->codec); }

bool decode(void* voice, const std::uint8_t* bytes, unsigned skip, unsigned count,
            std::int16_t* left, std::int16_t* right) {
    auto& v = *static_cast<Voice*>(voice);
    if (!bytes || skip > 1024 || count > 1024 - skip || !left || !right) return false;
    if (av_new_packet(v.packet, v.codec->block_align) < 0) return false;
    std::memcpy(v.packet->data, bytes, static_cast<unsigned>(v.packet->size));
    const auto status = avcodec_send_packet(v.codec, v.packet);
    av_packet_unref(v.packet);
    if (status < 0 || avcodec_receive_frame(v.codec, v.frame) < 0 ||
        v.frame->nb_samples != 1024 || v.frame->format != AV_SAMPLE_FMT_FLTP ||
        v.frame->ch_layout.nb_channels != 2) return false;
    if (!count) return true; // Advance overlap history only.
    // Match the former Builder's atrim -> aligned planar S16 conversion.
    // Unaligned input can change rounding near a half-integer on arm64.
    alignas(64) std::uint8_t trimmed[2][1024 * sizeof(float)];
    const std::uint8_t* in[]{v.frame->data[0], v.frame->data[1]};
    if (skip) {
        for (unsigned i = 0; i < 2; ++i) {
            std::memcpy(trimmed[i], in[i] + skip * sizeof(float), count * sizeof(float));
            in[i] = trimmed[i];
        }
    }
    alignas(64) std::uint8_t pcm[2][1024 * sizeof(std::int16_t)];
    std::uint8_t* out[]{pcm[0], pcm[1]};
    const auto n = static_cast<int>(count);
    if (swr_convert(v.converter, out, 1024, in, n) != n) return false;
    std::memcpy(left, pcm[0], count * sizeof(*left));
    std::memcpy(right, pcm[1], count * sizeof(*right));
    return true;
}
} // namespace

extern "C" const FF6HcaDecoder ff6_hca_v1 = {create, destroy, reset, decode};
