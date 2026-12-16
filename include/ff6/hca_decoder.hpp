// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <cstdint>

// Stable boundary of the replaceable macOS library. No FFmpeg objects or
// allocation ownership cross it. One independent context per playing voice.
struct FF6HcaDecoder {
    void* (*create)(const std::uint8_t* header, unsigned size, unsigned rate, unsigned stride);
    void (*destroy)(void*);
    void (*reset)(void*);
    // Decode one packet and return just the requested range in planar S16.
    bool (*decode)(void*, const std::uint8_t*, unsigned skip, unsigned count,
                   std::int16_t* left, std::int16_t* right);
};
