// A computer's check of move_core.h (tempo snap 2's move onto TE's grid), the same text the pack compiles.
//   clang++ -std=c++17 -O2 -Wall -Wextra -o move_test move_test.cpp && ./move_test
// 1. mv_bar: TE's bar exact; 2. mv_offsets: after either move bar 1 stands within a frame after a bar line of TE's grid
// (k x bar from frame 0, exact in 1/16384 frames as TE keeps the beat); 3. mv_choose: the shorter move that keeps every
// clip and an engaged loop inside the tape, never a cut; 4. mv_render over whole tracks: every output chunk equals the
// track moved by the shift sample for sample (silence where nothing was), for random maps and shifts both ways.
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <vector>
#include "../move_core.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { if (++fails < 20) { std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } } while (0)

static uint32_t rng = 12345u;
static uint32_t rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

int main() {
    int64_t worst = 0;
    // the offsets: bars of 40..220 BPM in 4/4, 3/4, 6/8, 7/8, anchors anywhere on the tape
    for (int i = 0; i < 200000; ++i) {
        const uint32_t tenths = 400u + rnd() % 1801u;
        const uint32_t beat_q14 = (uint32_t)((26460000ull << 14) / tenths);   // as TE's beat word: 2,646,000 / bpm frames x 16384
        static const uint32_t E[4] = {8u, 6u, 6u, 7u};
        const uint32_t eighths = E[rnd() & 3u];
        const MvBar bar = mv_bar(beat_q14, eighths);
        const uint64_t bar_exact = ((uint64_t)beat_q14 * eighths) >> 1;      // frames x 16384 (TE's grid is exact in these)
        CHECK((((uint64_t)bar.hi << 32) | bar.lo) == bar_exact, "bar %u:%u vs exact %llu", bar.hi, bar.lo, (unsigned long long)bar_exact);
        const int32_t anchor = (int32_t)(rnd() % (uint32_t)MV_TAPE_END);
        uint32_t later, earlier; mv_offsets(anchor, bar, &later, &earlier);
        const uint64_t q0 = (uint64_t)anchor << 14, r0 = q0 % bar_exact;
        if (!later && !earlier) { CHECK(r0 < 16384u, "said on a line, rem %llu", (unsigned long long)r0); continue; }
        CHECK(later == (uint32_t)((bar_exact - r0 + 16383u) >> 14), "later %u", later);
        CHECK(earlier == (uint32_t)(r0 >> 14), "earlier %u", earlier);
        const int64_t moved[2] = {(int64_t)anchor + later, (int64_t)anchor - earlier};
        for (int k = 0; k < 2; ++k) {
            const uint64_t re = ((uint64_t)moved[k] << 14) % bar_exact;       // against TE's exact grid: within a frame after a line
            CHECK(re < 16384u, "after the move (%d) %llu/16384 frames after the line, anchor %d", k, (unsigned long long)re, anchor);
            if ((int64_t)re > worst) worst = (int64_t)re;
        }
    }
    std::printf("move_test: the worst distance after TE's exact bar line: %.2f frames\n", (double)worst / 16384.0);
    // the choice
    {
        MvSpan s{1000, 200000, 0, 0, 0};
        CHECK(mv_choose(300, 500, s) == 300, "shorter later");
        CHECK(mv_choose(800, 500, s) == -500, "shorter earlier");
        CHECK(mv_choose(500, 500, s) == 500, "a tie goes later");
        s.first = 400; CHECK(mv_choose(800, 500, s) == 800, "earlier would cut the first clip");
        s.last = MV_TAPE_END - 700; CHECK(mv_choose(800, 500, s) == MV_NO_ROOM, "both cut");
        s.first = 600; CHECK(mv_choose(800, 500, s) == -500, "the end is full: earlier");
        s = MvSpan{5000, 100000, 100, 90000, 1}; CHECK(mv_choose(800, 500, s) == 800, "an engaged loop's in before the earlier move");
        s.loop_on = 0; CHECK(mv_choose(800, 500, s) == -500, "a loop that is off bounds nothing");
        s = MvSpan{5000, 100000, 1000, MV_TAPE_END - 10, 1}; CHECK(mv_choose(800, 500, s) == -500, "an engaged loop's out at the end");
        s = MvSpan{1, 0, 0, 0, 0}; CHECK(mv_choose(800, 500, s) == MV_NEEDED_NOT, "nothing recorded");
        s = MvSpan{0, 10, 0, 0, 0}; CHECK(mv_choose(0, 0, s) == MV_NEEDED_NOT, "on a line");
        CHECK(mv_point(-1, 50) == -1 && mv_point(10, -50) == 0 && mv_point(MV_TAPE_END - 5, 50) == MV_TAPE_END && mv_point(100, 7) == 107, "points");
    }
    // the render over whole tracks
    const int N = MV_CHUNKS * MV_CHUNK;
    std::vector<int32_t> src((size_t)N * 2), win(4 * MV_CHUNK), out(2 * MV_CHUNK);
    std::vector<uint16_t> map(MV_CHUNKS);
    for (int round = 0; round < 24; ++round) {
        for (int c = 0; c < MV_CHUNKS; ++c) map[c] = (rnd() % 3u) ? (uint16_t)MV_NONE : (uint16_t)c;   // a third of the chunks hold audio
        if (round == 0) for (int c = 0; c < MV_CHUNKS; ++c) map[c] = (uint16_t)c;                      // a full track
        if (round == 1) { for (int c = 0; c < MV_CHUNKS; ++c) map[c] = MV_NONE; map[0] = 0; map[MV_CHUNKS - 1] = MV_CHUNKS - 1; }
        for (int f = 0; f < N; ++f) {
            const int c = f >> 14;
            src[2 * f] = map[c] == MV_NONE ? 0 : (int32_t)rnd();
            src[2 * f + 1] = map[c] == MV_NONE ? 0 : (int32_t)rnd();
        }
        int32_t shift = (int32_t)(rnd() % 264601u);
        if (round & 1) shift = -shift;
        if (round == 2) shift = MV_CHUNK; if (round == 3) shift = -MV_CHUNK; if (round == 4) shift = 1; if (round == 5) shift = -1;
        int needed = 0;
        for (int c = 0; c < MV_CHUNKS; ++c) {
            int a, off; mv_source(c, shift, &a, &off);
            for (int k = 0; k < 2; ++k) {                                  // the window as the pack reads it: zeros outside or with no block
                const int sc = a + k;
                for (int i = 0; i < MV_CHUNK; ++i) {
                    const int ok = sc >= 0 && sc < MV_CHUNKS && map[sc] != MV_NONE;
                    win[(size_t)(k * MV_CHUNK + i) * 2] = ok ? src[(size_t)(sc * MV_CHUNK + i) * 2] : 0;
                    win[(size_t)(k * MV_CHUNK + i) * 2 + 1] = ok ? src[(size_t)(sc * MV_CHUNK + i) * 2 + 1] : 0;
                }
            }
            mv_render(out.data(), win.data(), win.data() + 2 * MV_CHUNK, c, shift);
            int any = 0;
            for (int i = 0; i < MV_CHUNK; ++i) {
                const int64_t sf = (int64_t)c * MV_CHUNK + i - shift;
                const int32_t l = sf >= 0 && sf < N ? src[(size_t)sf * 2] : 0, r = sf >= 0 && sf < N ? src[(size_t)sf * 2 + 1] : 0;
                if (l | r) any = 1;
                if (out[(size_t)i * 2] != l || out[(size_t)i * 2 + 1] != r) { CHECK(0, "round %d chunk %d frame %d shift %d", round, c, i, shift); break; }
            }
            const int nd = mv_needed(map.data(), c, shift);
            if (any) CHECK(nd, "round %d chunk %d holds sound but is not a job (shift %d)", round, c, shift);
            needed += nd;
        }
        CHECK(needed > 0, "round %d: no job", round);
    }
    std::printf("move_test: %s (%d failure(s))\n", fails ? "FAILED" : "all passed", fails);
    return fails ? 1 : 0;
}
