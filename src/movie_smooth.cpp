// Adapted from Video Enhancement Suite, engine/native/movie_smooth_native.c.
/*
 * movie_smooth.c: what the packing did to a frame, softened, so that it does not grow with the picture.
 *
 * The packing keeps a block of 8 by 8 dots as the strengths of 64 waves, each rounded to so many steps, and the colour
 * for two by two dots at a time. The rounding leaves false waves beside every edge, and steps between the blocks. A
 * frame says how coarse its steps are, so it is known how strong such a wave can be. The picture is therefore cut into
 * blocks again, at sixteen places other than the packing's, and there the waves are left out that are too weak to be
 * told from the rounding. What the sixteen say of a dot is put together, those with fewer waves left counting for more.
 * What is the picture's own is strong at most places and stays.
 */
#include "movie_filter.hpp"
#include <cmath>
#include <cstring>
#include <simd/simd.h>

namespace ff6::fmv {
namespace {
using Four = simd_float4;
enum { BLOCK = 8, VALUES = BLOCK * BLOCK, HALF = BLOCK / 2, LANES = 4, FOURS = BLOCK / LANES };
enum { STEP = 2, ROUND = BLOCK };       /* from one place to the next; the dots mirrored round the picture */
static const float weak_part = 0.6f;    /* of a step: a weaker wave is left out */

thread_local float half_waves[2][HALF][HALF]; /* the even waves and the odd ones, along half a block: the rest mirrors it */

static void make_waves(void)
{
    for (unsigned n = 0; n < BLOCK; n++) {
        for (unsigned at = 0; at < HALF; at++) {
            half_waves[n % 2][n / 2][at] = (n == 0 ? sqrtf(0.125f) : 0.5f)
                                           * cosf((float)((2 * at + 1) * n) * 3.14159265f / 16.0f);
        }
    }
}

/* Of each column the strengths of its waves. */
static inline void to_waves(Four rows[BLOCK][FOURS])
{
    Four made[BLOCK][FOURS];

    for (unsigned four = 0; four < FOURS; four++) {
        for (unsigned n = 0; n < HALF; n++) {
            Four even = { 0.0f }, odd = { 0.0f };

            for (unsigned y = 0; y < HALF; y++) {
                even += (rows[y][four] + rows[BLOCK - 1 - y][four]) * half_waves[0][n][y];
                odd += (rows[y][four] - rows[BLOCK - 1 - y][four]) * half_waves[1][n][y];
            }
            made[2 * n][four] = even;
            made[2 * n + 1][four] = odd;
        }
    }
    memcpy(rows, made, sizeof made);
}

/* And back. */
static inline void from_waves(Four rows[BLOCK][FOURS])
{
    Four made[BLOCK][FOURS];

    for (unsigned four = 0; four < FOURS; four++) {
        for (unsigned y = 0; y < HALF; y++) {
            Four even = { 0.0f }, odd = { 0.0f };

            for (unsigned n = 0; n < HALF; n++) {
                even += rows[2 * n][four] * half_waves[0][n][y];
                odd += rows[2 * n + 1][four] * half_waves[1][n][y];
            }
            made[y][four] = even + odd;
            made[BLOCK - 1 - y][four] = even - odd;
        }
    }
    memcpy(rows, made, sizeof made);
}

static inline void turn(Four rows[BLOCK][FOURS])
{
    float from[BLOCK][BLOCK], to[BLOCK][BLOCK];

    memcpy(from, rows, sizeof from);
    for (unsigned y = 0; y < BLOCK; y++) {
        for (unsigned x = 0; x < BLOCK; x++) {
            to[x][y] = from[y][x];
        }
    }
    memcpy(rows, to, sizeof to);
}

/* A block without its weak waves. The result is how much it counts. `weakest` is turned, as the waves are here. */
static float leave_out_weak(Four rows[BLOCK][FOURS], const float weakest[VALUES])
{
    float strengths[VALUES];
    unsigned left = 0;

    to_waves(rows);
    turn(rows);
    to_waves(rows);
    memcpy(strengths, rows, sizeof strengths);
    for (unsigned n = 0; n < VALUES; n++) {
        bool stays = fabsf(strengths[n]) >= weakest[n];

        strengths[n] = stays ? strengths[n] : 0.0f;
        left += stays;
    }
    memcpy(rows, strengths, sizeof strengths);
    from_waves(rows);
    turn(rows);
    from_waves(rows);
    return 1.0f / (float)left;
}

static unsigned mirrored(int at, unsigned size)
{
    return at < 0 ? (unsigned)(-at - 1) : at >= (int)size ? 2 * size - 1 - (unsigned)at : (unsigned)at;
}

constexpr std::uint8_t movie_coarseness[64] = {2,  16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37,
                                 19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40,
                                 22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58,
                                 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83};

void accumulate(float* p, Four add) {
    Four old;
    std::memcpy(&old, p, sizeof old);
    old += add;
    std::memcpy(p, &old, sizeof old);
}
} // namespace

void smooth(float* values, unsigned width, unsigned height)
{
    enum { LINE = fmv::width + 2 * ROUND, LINES = fmv::height + 2 * ROUND };
    if (half_waves[0][0][0] == 0) make_waves();
    struct Scratch { float from[LINES][LINE], sums[LINES][LINE], weights[LINES][LINE]; };
    auto scratch = std::make_unique_for_overwrite<Scratch>();
    auto& [from, sums, weights] = *scratch;
    float weakest[VALUES];

    for (unsigned n = 0; n < VALUES; n++) {
        weakest[n] = n == 0 ? 0.0f
                     : weak_part * (float)(movie_coarseness[n % BLOCK * BLOCK + n / BLOCK]) / 8.0f;
    }
    for (unsigned y = 0; y < height + 2 * ROUND; y++) {
        for (unsigned x = 0; x < width + 2 * ROUND; x++) {
            from[y][x] = values[mirrored((int)y - ROUND, height) * width + mirrored((int)x - ROUND, width)];
            sums[y][x] = 0.0f;
            weights[y][x] = 0.0f;
        }
    }
    for (unsigned y = STEP; y < height + ROUND; y += STEP) {
        for (unsigned x = STEP; x < width + ROUND; x += STEP) {
            Four rows[BLOCK][FOURS];
            float weight;

            for (unsigned row = 0; row < BLOCK; row++) {
                memcpy(rows[row], &from[y + row][x], sizeof rows[row]);
            }
            weight = leave_out_weak(rows, weakest);
            for (unsigned row = 0; row < BLOCK; row++) {
                for (unsigned four = 0; four < FOURS; four++) {
                    accumulate(&sums[y + row][x + four * LANES], rows[row][four] * weight);
                    accumulate(&weights[y + row][x + four * LANES], simd_make_float4(weight, weight, weight, weight));
                }
            }
        }
    }
    for (unsigned y = 0; y < height; y++) {
        for (unsigned x = 0; x < width; x++) {
            values[y * width + x] = sums[y + ROUND][x + ROUND] / weights[y + ROUND][x + ROUND];
        }
    }
}
} // namespace ff6::fmv
