// snap_host.cpp: a computer's check of snap_core.h, the same text the pack compiles.
//   snap_host FILE [--loop] [--eighths E] [--near BPM] [--from FRAME] [--frames N] [--selftest]
// FILE holds the tape's frames as the unit has them: left and right 32-bit words in turn, little endian.
// Prints one line of results. Fed 4,096 frames a call and the autocorrelation in budgets, as the pack does it.
#define OP1F_HOST 1
#define SN_TUNE 1
#include "../snap_core.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include "snap_synth.h"

static int selftest() {
    int bad = 0;
    // sn_ratio_float against the compiler's float
    unsigned seed = 12345u;
    for (int i = 0; i < 200000; ++i) {
        seed = seed * 1664525u + 1013904223u; su32 a = (seed >> 8) % 3000000u + 1u;
        seed = seed * 1664525u + 1013904223u; su32 b = (seed >> 8) % 4000u + 1u;
        seed = seed * 1664525u + 1013904223u; su32 c = (seed >> 6) % 16000000u + 1u;
        const double v = (double)a * (double)b / (double)c;
        if (v < 1e-5 || v > 5e8) continue;
        const float f = (float)v; su32 want; memcpy(&want, &f, 4);
        const su32 got = sn_ratio_float(a, b, c);
        if (got != want) { if (bad < 5) printf("ratio_float %u*%u/%u: got %08x want %08x\n", a, b, c, got, want); ++bad; }
    }
    for (su32 t = 400; t <= 2200; ++t) {
        const float f = (float)t / 10.0f; su32 bits; memcpy(&bits, &f, 4);
        if (sn_tenths_of(bits) != t) { if (bad < 10) printf("tenths_of %u: %u\n", t, sn_tenths_of(bits)); ++bad; }
        const su32 q = sn_q16_of(bits); if (fabs((double)q / 65536.0 - (double)f) > 1.0 / 65536.0) { ++bad; }
    }
    for (su32 n = 1; n < 100000; n += 7) for (su32 d = 1; d < 5000; d += 13) if (sn_div(n, d) != n / d) { ++bad; }
    for (su32 v = 1; v < (1u << 24); v += 97) { const double w = log2((double)v) * 256.0; if (fabs((double)sn_log2q8(v) - w) > 24.0) { if (bad < 20) printf("log2 %u\n", v); ++bad; } }
    for (su32 bpm = 40; bpm <= 220; ++bpm) { const su32 p = sn_prior(SN_TQ_K / bpm); if (p > 256u) { printf("prior %u: %u\n", bpm, p); ++bad; } }
    printf("selftest: %d failed\n", bad);
    return bad ? 1 : 0;
}

int main(int argc, char** argv) {
    {   // the prior: a bell over log2(bpm), its middle and width from the environment (the pack carries the table)
        const double mid = getenv("SN_MID") ? atof(getenv("SN_MID")) : 125.0, sig = getenv("SN_SIG") ? atof(getenv("SN_SIG")) : 0.85;
        for (int i = 0; i < 19; ++i) { const double x = log2((40.0 + 10.0 * i) / mid) / sig; sn_prior_tab[i] = (su16)(256.0 * exp(-0.5 * x * x) + 0.5); }
        if (getenv("SN_W")) sscanf(getenv("SN_W"), "%d,%d,%d,%d,%d", &sn_w[0], &sn_w[1], &sn_w[2], &sn_w[3], &sn_w[4]);
        if (getenv("SN_TAB")) { for (int i = 0; i < 19; ++i) printf("%d, ", sn_prior_tab[i]); printf("\n"); return 0; }
    }
    if (argc >= 2 && !strcmp(argv[1], "--selftest")) return selftest();
    if (argc >= 2 && !strcmp(argv[1], "--synth")) {       // eight made drums: the cases the Blackfin simulator ran, on a computer
        static const unsigned beats[4] = { 6791424u, 5120000u, 8467200u, 4410000u };
        static SnMem M; static int buf[2 * 4096];
        for (int c = 0; c < 8; ++c) {
            const unsigned beat = beats[c >> 1], loop = c & 1;
            const unsigned frames = loop ? (beat * 16u) >> 8 : 600000u;
            SnState s; sn_reset(s);
            for (unsigned at = 0; at < frames;) { const unsigned n = frames - at < 4096u ? frames - at : 4096u; snap_synth(buf, at, n, beat); sn_feed(M, s, buf, n); at += n; }
            const int heard = sn_onsets(M, s, (int)loop);
            sn_acf_begin(s, (int)loop); while (!sn_acf_step(M, s, 110000u)) {}
            const SnTempo t = loop ? sn_loop(M, s, frames, 8u, 0u) : sn_free(M, s, 0u);
            const unsigned anchor = loop ? 0u : sn_anchor(M, s, t.tq);
            const unsigned bits = loop ? sn_bpm_bits_loop(frames, 8u, t.bars) : sn_bpm_bits_tq(t.tq);
            printf("case %d: heard %d hops %u onsets %u tq %u conf %u bars %u anchor %u bits 0x%08x tenths %u\n", c, heard, s.n, s.events, t.tq, t.conf, t.bars, anchor, bits, sn_tenths_of(bits));
        }
        return 0;
    }
    if (argc < 2) { fprintf(stderr, "snap_host FILE [--loop] [--eighths E] [--near BPM] [--from FRAME] [--frames N]\n"); return 2; }
    int loop = 0; su32 eighths = 8; double near_bpm = 0; long from = 0, frames = -1;
    for (int i = 2; i < argc; ++i) {
        if (!strcmp(argv[i], "--loop")) loop = 1;
        else if (!strcmp(argv[i], "--eighths") && i + 1 < argc) eighths = (su32)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--near") && i + 1 < argc) near_bpm = atof(argv[++i]);
        else if (!strcmp(argv[i], "--from") && i + 1 < argc) from = atol(argv[++i]);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atol(argv[++i]);
    }
    FILE* f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END); long total = ftell(f) / 8; fseek(f, from * 8, SEEK_SET);
    if (frames < 0 || from + frames > total) frames = total - from;
    static SnMem M; SnState s; sn_reset(s);
    std::vector<si32> buf(2 * 4096);
    long left = frames;
    const long most = (long)SN_NMAX * SN_HOP;
    if (left > most) left = most;
    const long fed = left;
    while (left > 0) {
        const long n = left < 4096 ? left : 4096;
        if (fread(buf.data(), 8, (size_t)n, f) != (size_t)n) break;
        sn_feed(M, s, buf.data(), (su32)n);
        left -= n;
    }
    fclose(f);
    const int circ = loop && frames <= most;
    const su32 near_tq = near_bpm > 0 ? (su32)(2646000.0 / near_bpm + 0.5) : 0u;
    if (!sn_onsets(M, s, circ)) {
        if (loop) { const su32 g = sn_loop_guess((su32)frames, eighths, near_tq);
                    printf("result none silent=1 hops=%u peak=%u guess_bars=%u\n", s.n, s.peak, g); }
        else printf("result none silent=1 hops=%u peak=%u\n", s.n, s.peak);
        return 0;
    }
    sn_acf_begin(s, circ);
    int steps = 0; while (!sn_acf_step(M, s, 110000u)) ++steps;
    SnTempo t = loop ? sn_loop(M, s, (su32)frames, eighths, near_tq) : sn_free(M, s, near_tq);
    if (!t.tq) { printf("result none silent=0 hops=%u\n", s.n); return 0; }
    if (s.events < 8u) t.conf = 0;
    const su32 bits = loop ? sn_bpm_bits_loop((su32)frames, eighths, t.bars) : sn_bpm_bits_tq(t.tq);
    float bpm; memcpy(&bpm, &bits, 4);
    const su32 anchor = loop ? 0u : sn_anchor(M, s, t.tq);
    int h; 
    printf("result bpm=%.4f conf=%u bars=%u anchor=%u tq=%u hops=%u fed=%ld acf_steps=%d r1=%d r2=%d r4=%d rhalf=%d mean=%u events=%u\n", (double)bpm, t.conf, t.bars, anchor, t.tq, s.n, fed, steps,
           sn_r(M, s, t.tq, &h), sn_r(M, s, 2 * t.tq, &h), sn_r(M, s, 4 * t.tq, &h), sn_r(M, s, t.tq / 2, &h), s.mean, s.events);
    if (getenv("SN_DUMP")) {
        FILE* o = fopen(getenv("SN_DUMP"), "w");
        for (su32 i = 0; i < s.n; ++i) fprintf(o, "%u\n", M.lb[0][i]);
        fprintf(o, "#acf\n"); for (su32 l = 0; l <= s.lmax; ++l) fprintf(o, "%d\n", M.acf[l]);
        fclose(o);
    }
    return 0;
}
