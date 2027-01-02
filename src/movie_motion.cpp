// Adapted from Video Enhancement Suite, engine/native/movie_motion_native.c.
/*
 * movie_motion.c: where each small cell of a picture lies in another picture of the same movie, and that picture laid
 * over this one accordingly.
 *
 * The camera often goes ten dots and more in a frame, so the search begins on pictures of a quarter of the size, which
 * reach 32 dots each way, and is made finer on those of half and of the whole size, down to a quarter of a dot. A cell
 * is judged with what lies round it. The packing's rounding differs in every frame, so of two places that are about
 * as good the one is taken that the cells beside it have, and before all others the one that did not move.
 *
 * What was hidden, what is drawn anew and what comes after a cut lies nowhere in the other picture. Such a cell is said
 * to be nowhere, and has this picture's own dots in place of the other's: nothing of a drawing that is gone gets into
 * the next. So nobody has to be told where the cuts are.
 *
 * The movie nets were taught with this very code (tools/movies/lessons.c): a change here asks for new ones.
 */
#include "movie_filter.hpp"
#include <cmath>
#include <cstring>
#include <simd/simd.h>

namespace ff6::fmv {
namespace {
using Four = simd_float4;
enum { LEVELS = 3, WINDOW = 8, HALF = WINDOW / 2, ROUND = 2, FAR = 8 };    /* a cell of 4 has 2 dots more on each side; 8 dots of a quarter */
enum { ACROSS = width / cell, DOWN = (height + cell - 1) / cell };
static const float still_part = 1.12f, still_more = 0.35f;     /* how much better than standing still a place has to be */
static const float apart = 0.10f;                       /* what a dot of difference from the cells beside it costs */
static const float never = 1e9f;
static const float differs_most = 13.0f;                /* of 255 on the average, or the cell is nowhere */

typedef struct Level { int width, height; float dots[fmv::pixels]; } Level;
typedef struct Place { int x, y; float cost; } Place;

static int within(int at, int most)
{
    return at < 0 ? 0 : at > most ? most : at;
}

static void halve(const Level *from, Level *to)
{
    to->width = from->width / 2;
    to->height = from->height / 2;
    for (int y = 0; y < to->height; y++) {
        const float *a = from->dots + 2 * y * from->width, *b = a + from->width;

        for (int x = 0; x < to->width; x++) {
            to->dots[y * to->width + x] = 0.25f * (a[2 * x] + a[2 * x + 1] + b[2 * x] + b[2 * x + 1]);
        }
    }
}

static void make_levels(const float *dots, int width, int height, Level levels[LEVELS])
{
    levels[0].width = width;
    levels[0].height = height;
    memcpy(levels[0].dots, dots, (size_t)(width * height) * sizeof *dots);
    for (unsigned n = 1; n < LEVELS; n++) {
        halve(&levels[n - 1], &levels[n]);
    }
}

static inline Four four_at(const float *at)
{
    Four result;
    std::memcpy(&result, at, sizeof result);
    return result;
}

static inline Four size_of(Four value)
{
    return simd_abs(value);
}

static inline float all_four(Four value)
{
    return value[0] + value[1] + value[2] + value[3];
}

/* How much the window at x, y differs from the other picture's at that place; most, if it is not all there. A sum only grows:
   where half of it is `enough` already, that is what comes back. */
static inline float differs(const Level *now, const Level *other, int x, int y, int to_x, int to_y, float enough)
{
    Four sum = { 0.0f };

    if (x + to_x < 0 || y + to_y < 0 || x + to_x + WINDOW > now->width || y + to_y + WINDOW > now->height) {
        return 1e6f;
    }
    for (int row = 0; row < WINDOW; row++) {
        const float *a = now->dots + (y + row) * now->width + x;
        const float *b = other->dots + (y + to_y + row) * now->width + x + to_x;

        sum += size_of(four_at(a) - four_at(b)) + size_of(four_at(a + 4) - four_at(b + 4));
        if (row == HALF - 1 && enough < never && all_four(sum) / (WINDOW * WINDOW) >= enough) {
            return enough;
        }
    }
    return all_four(sum) / (WINDOW * WINDOW);
}

/* The same between the dots: the place is in quarters. */
static float differs_between(const Level *now, const Level *other, int x, int y, int to_x, int to_y)
{
    int left = x * 4 + to_x, top = y * 4 + to_y;
    int at_x = left >> 2, at_y = top >> 2;
    float part_x = (float)(left & 3) * 0.25f, part_y = (float)(top & 3) * 0.25f;
    Four sum = { 0.0f };

    if (left < 0 || top < 0 || at_x + WINDOW >= now->width || at_y + WINDOW >= now->height) {
        return 1e6f;
    }
    const float *b = other->dots + at_y * now->width + at_x;
    Four left_upper = four_at(b) + part_x * (four_at(b + 1) - four_at(b));
    Four right_upper = four_at(b + HALF) + part_x * (four_at(b + HALF + 1) - four_at(b + HALF));

    for (int row = 0; row < WINDOW; ++row) {
        const float *a = now->dots + (y + row) * now->width + x;
        b += now->width;

        Four left_lower = four_at(b) + part_x * (four_at(b + 1) - four_at(b));
        Four right_lower = four_at(b + HALF) + part_x * (four_at(b + HALF + 1) - four_at(b + HALF));

        sum += size_of(four_at(a) - left_upper - part_y * (left_lower - left_upper));
        sum += size_of(four_at(a + HALF) - right_upper - part_y * (right_lower - right_upper));
        left_upper = left_lower;
        right_upper = right_lower;
    }
    return all_four(sum) / (WINDOW * WINDOW);
}

/* A place as good as the best is passed over, and one that is too far off for it whatever it has. `all`: of every place there
   is, so most are far worse. */
static inline void take(Place *best, const Level *now, const Level *other, int x, int y, int to_x, int to_y, Place near, bool fine,
                        bool all)
{
    float cost, off = (fine ? 0.25f : 1.0f) * apart * (float)(abs(to_x - near.x) + abs(to_y - near.y));

    if ((to_x == best->x && to_y == best->y) || off >= best->cost) {
        return;
    }
    cost = fine ? differs_between(now, other, x, y, to_x, to_y) : differs(now, other, x, y, to_x, to_y, all ? best->cost : never);
    cost += off;
    if (cost < best->cost) {
        *best = Place{ to_x, to_y, cost };
    }
}

/* The cells of a level. `before` are the ones of the level of half its size, nullptr for the smallest. */
static void search(const Level *now, const Level *other, const Place *before, int before_across, int before_down,
                   Place *found, int across, int down)
{
    static const Place none = { 0, 0, 0.0f };

    for (int row = 0; row < down; row++) {
        for (int column = 0; column < across; column++) {
            int x = within(column * fmv::cell - ROUND, now->width - WINDOW);
            int y = within(row * fmv::cell - ROUND, now->height - WINDOW);
            float still = differs(now, other, x, y, 0, 0, never);
            Place best = { 0, 0, still }, near = none;

            if (before == nullptr) {
                for (int to_y = -FAR; to_y <= FAR; to_y++) {
                    for (int to_x = -FAR; to_x <= FAR; to_x++) {
                        take(&best, now, other, x, y, to_x, to_y, none, false, true);
                    }
                }
            } else {
                Place start;

                near = before[within(row / 2, before_down - 1) * before_across + within(column / 2, before_across - 1)];
                near.x *= 2;
                near.y *= 2;
                for (int j = -1; j <= 1; j++) {
                    for (int i = -1; i <= 1; i++) {
                        Place there = before[within(row / 2 + j, before_down - 1) * before_across
                                             + within(column / 2 + i, before_across - 1)];

                        take(&best, now, other, x, y, 2 * there.x, 2 * there.y, near, false, false);
                    }
                }
                if (column > 0) {
                    take(&best, now, other, x, y, found[-1].x, found[-1].y, near, false, false);
                }
                if (row > 0) {
                    take(&best, now, other, x, y, found[-across].x, found[-across].y, near, false, false);
                }
                start = best;
                for (int j = -1; j <= 1; j++) {
                    for (int i = -1; i <= 1; i++) {
                        take(&best, now, other, x, y, start.x + i, start.y + j, near, false, false);
                    }
                }
            }
            if (still <= best.cost * still_part + still_more) {
                best = Place{ 0, 0, still };
            }
            *found++ = best;
        }
    }
}

/* Down to a quarter of a dot, where a cell moved. */
static void refine(const Level *now, const Level *other, Place *cells, int across, int down)
{
    for (int row = 0; row < down; row++) {
        for (int column = 0; column < across; column++) {
            Place *cell = &cells[row * across + column], best, near;
            int x = within(column * fmv::cell - ROUND, now->width - WINDOW);
            int y = within(row * fmv::cell - ROUND, now->height - WINDOW);
            float still = differs(now, other, x, y, 0, 0, never);

            /* A hold is a hold: a slow drift shows as a difference that the search below can lessen by enough. */
            if (cell->x == 0 && cell->y == 0 && still < 1.0f) {
                continue;
            }
            best = near = Place{ 4 * cell->x, 4 * cell->y, cell->cost };
            for (int step = 2; step > 0; step /= 2) {
                Place start = best;

                for (int j = -step; j <= step; j += step) {
                    for (int i = -step; i <= step; i += step) {
                        take(&best, now, other, x, y, start.x + i, start.y + j, near, true, false);
                    }
                }
            }
            if (still <= best.cost * still_part + still_more) {
                best = Place{ 0, 0, still };
            }
            *cell = Place{ best.x, best.y, best.cost };
        }
    }
}

void estimate(const float *now, const float *other, Motion *ways)
{
    struct Search { Level here[LEVELS], there[LEVELS]; Place cells[LEVELS][DOWN * ACROSS]; };
    auto work = std::make_unique_for_overwrite<Search>();
    auto& [here, there, cells] = *work;
    int across[LEVELS], down[LEVELS];

    make_levels(now, width, height, here);
    make_levels(other, width, height, there);
    for (int n = LEVELS - 1; n >= 0; n--) {
        across[n] = (here[n].width + cell - 1) / cell;
        down[n] = (here[n].height + cell - 1) / cell;
        if (n == LEVELS - 1) {
            search(&here[n], &there[n], nullptr, 0, 0, cells[n], across[n], down[n]);
        } else {
            search(&here[n], &there[n], cells[n + 1], across[n + 1], down[n + 1], cells[n], across[n], down[n]);
        }
    }
    refine(&here[0], &there[0], cells[0], across[0], down[0]);
    for (int n = 0; n < across[0] * down[0]; n++) {
        const Place *cell = &cells[0][n];

        ways[n] = cell->cost > differs_most ? Motion{missing, missing}
                                            : Motion{cell->x, cell->y};
    }
}

/* Four weights for the dots round a place between the second and the third, so that lines stay as sharp as they were. */
static void weigh(int quarter, float weights[4])
{
    float t = (float)quarter * 0.25f;

    weights[0] = t * (t * (1.0f - 0.5f * t) - 0.5f);
    weights[1] = t * t * (1.5f * t - 2.5f) + 1.0f;
    weights[2] = t * (t * (2.0f - 1.5f * t) + 0.5f);
    weights[3] = t * t * (0.5f * t - 0.5f);
}

} // namespace

void align(const Picture& center, const Picture& other, Motion* motion, float* warped) {
    estimate(center.light.data(), other.light.data(), motion);
    float weights[4][4];
    for (int i = 0; i < 4; ++i) weigh(i, weights[i]);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x, warped += 4) {
            const Motion v = motion[y / cell * columns + x / cell];
            const int left = 4 * x + v.x, top = 4 * y + v.y;
            const int sx = left >> 2, sy = top >> 2;
            Four sum{};
            if (v.x == missing) {
                sum = four_at(center.dots.data() + 4 * (y * width + x));
            } else if (((left | top) & 3) == 0) {
                const int i = within(sy, height - 1) * width + within(sx, width - 1);
                sum = four_at(other.dots.data() + 4 * i);
            } else {
                for (int j = 0; j < 4; ++j) {
                    const auto* row = other.dots.data() + 4 * width * within(sy + j - 1, height - 1);
                    for (int i = 0; i < 4; ++i)
                        sum += weights[top & 3][j] * weights[left & 3][i] *
                               four_at(row + 4 * within(sx + i - 1, width - 1));
                }
            }
            std::memcpy(warped, &sum, sizeof sum);
        }
    }
}
} // namespace ff6::fmv
