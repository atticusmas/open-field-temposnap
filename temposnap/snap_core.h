// snap_core.h: the tempo of a stretch of tape, found from its sound. No address of the firmware in it.
//
// Our own code. The ideas are the published ones: an onset strength from the rise of the log energy in a few bands
// (the "spectral flux" family), its autocorrelation, a comb over the multiples of a beat, and a broad preference for
// tempos near 120 (Ellis, "Beat Tracking by Dynamic Programming", 2007; Scheirer 1998; Davies and Plumbley 2007).
// No line of aubio, BTrack (GPL-3), librosa (ISC) or madmom is in it.
//
// Compiled into the pack and into the computer's checks (tests/snap_host.cpp), the same text.
//
// Rules of code on the unit: no library, no division by a variable in a loop over samples (sn_div divides by shifts,
// a few hundred times a tempo), no 64-bit multiply (sn_mul multiplies by 16-bit halves), no floating point (a float is
// taken apart into its bits).
//
// The steps, each one bounded, so that a frame function can do a part and come back:
//   sn_feed     the tape's frames (two 32-bit words each): three bands by two one-pole filters, the sum of each
//               band's size over a hop of 256 frames, its log. 5.8 ms a hop, 16,384 hops at most (95 s).
//   sn_onsets   (in eight steps: sn_onsets_step) the rise of each band's log over two hops, summed, smoothed, less its local mean, capped and scaled
//               to 0..255: the onset strength. Answers 0 for silence.
//   sn_acf_step its autocorrelation, some lags a call: round the loop for a loop (the sound repeats, so that is exact),
//               else plain and made unbiased. Each lag ends as a share of lag 0, 16384 = 1.
//   sn_free     the beat's length with the best score among 40..220 BPM, then made finer on the far lags.
//   sn_loop     the same score for each whole number of bars that fills a loop.
//   sn_anchor   where the beats fall, and the first strong one: bar 1 when there is no loop.
#pragma once

typedef unsigned int su32;
typedef int si32;
typedef unsigned short su16;
typedef short si16;
typedef unsigned char su8;

enum {
    SN_HOP = 256,                 // frames a hop
    SN_NMAX = 16384,              // hops at most: 95.1 s
    SN_LMAX = 1040,               // lags at most: four beats at 40 BPM
    SN_BANDS = 3,
    SN_PH = 264,                  // phases of a beat at most (a beat at 40 BPM is 258.4 hops)
    SN_LAG = 2,                   // the rise is taken over two hops, 11.6 ms
    SN_RANGE = 1700,              // what lies more than 40 dB under the loudest hop counts as that floor (log2 x 256)
    SN_QUIET = 3 * 256 * 24,      // a loudest hop under this (about -62 dB of full scale): silence
    SN_FULL = 384,                // a summed rise of 9 dB or more is the strongest onset
    SN_EVENT = 40,                // an onset counts as an event from this strength (of 255)
    SN_STILL = 64,                // a band's rise under 1.5 dB over two hops is no onset
    SN_LOCAL = 43,                // the local mean: 43 hops each side, a quarter of a second
    SN_ONE = 16384                // an autocorrelation of 1
};
#define SN_TQ_MIN 12028u          // a beat at 220 BPM, in 1/256 hops (2646000 / bpm)
#define SN_TQ_MAX 66150u          // at 40 BPM
#define SN_TQ_K 2646000u          // 60 x 44100: beats a minute x frames a beat; also bpm x (a beat in 1/256 hops)

struct SnMem {                    // the working memory: 172,140 bytes
    su16 lb[SN_BANDS][SN_NMAX];   // each band's log energy a hop; after sn_onsets lb[0] is the onset strength 0..255
    si16 d[SN_NMAX];              // the onset strength less its mean
    su16 loud[SN_NMAX];           // how loud each onset is (the size of the bands that rose, the floor = 64): the accents
    si32 acf[SN_LMAX + 2];        // the autocorrelation, 16384 = lag 0
    su32 ph[SN_PH + 2];           // the comb's sums by phase
};

struct SnState {
    si32 lp1, lp2;                // the two filters, 8 bits under the sample
    su32 acc[SN_BANDS], k, n;     // the hop's sums, frames into it, hops done
    su32 peak;                    // the loudest hop's sum
    su32 circ, lag, lmax; si32 r0;   // the autocorrelation: round the loop, the next lag, the last lag, lag 0 raw
    su32 mean;                    // the onset strength's mean x 256
    su32 events;                  // onsets heard
    su32 floor, total;            // sn_onsets_step's, from one step to the next
};

// ---------------------------------------------------------------- arithmetic
static inline su32 sn_div(su32 n, su32 d) {                    // n / d by shifts; d not 0
    su32 q = 0, r = 0;
    for (int b = 31; b >= 0; --b) {
        const su32 top = r >> 31;
        r = (r << 1) | ((n >> b) & 1u);
        if (top || r >= d) { r -= d; q |= 1u << b; }
    }
    return q;
}
static inline void sn_mul(su32 a, su32 b, su32* hi, su32* lo) {   // a x b, 64 bits
    const su32 al = a & 0xffffu, ah = a >> 16, bl = b & 0xffffu, bh = b >> 16;
    const su32 ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
    const su32 mid = (ll >> 16) + (lh & 0xffffu) + (hl & 0xffffu);
    *lo = (ll & 0xffffu) | (mid << 16);
    *hi = hh + (lh >> 16) + (hl >> 16) + (mid >> 16);
}
// (nhi, nlo) / d: the quotient's low word (the caller knows it fits); the remainder in *rem.
static inline su32 sn_div64(su32 nhi, su32 nlo, su32 d, su32* rem) {
    su32 r = 0, q = 0;
    for (int b = 63; b >= 0; --b) {
        const su32 bit = b >= 32 ? (nhi >> (b - 32)) & 1u : (nlo >> b) & 1u;
        const su32 top = r >> 31;
        r = (r << 1) | bit;
        if (top || r >= d) { r -= d; if (b < 32) q |= 1u << b; }
    }
    if (rem) *rem = r;
    return q;
}
static inline su32 sn_muldiv(su32 a, su32 b, su32 c) {         // a x b / c, rounded to nearest; the answer must fit
    su32 hi, lo, rem; sn_mul(a, b, &hi, &lo);
    const su32 q = sn_div64(hi, lo, c, &rem);
    return q + (rem >= c - rem ? 1u : 0u);
}
// The float nearest a x b / c (a, b, c not 0; the value within 2^-20 .. 2^30), ties to even.
static inline su32 sn_ratio_float(su32 a, su32 b, su32 c) {
    su32 hi, lo; sn_mul(a, b, &hi, &lo);
    if (!(hi | lo) || !c) return 0;
    int e = 0;                                                  // value = (hi, lo) x 2^e / c
    while (!(hi >> 31)) { hi = (hi << 1) | (lo >> 31); lo <<= 1; --e; }
    // (hi, lo) is now in [2^63, 2^64). The quotient by c (< 2^32) is in (2^31, 2^64): take its top 26 bits by dividing
    // the top word pair only as far as needed.
    su32 rem; su32 q = sn_div64(0, hi, c, &rem);                // hi / c: the quotient's high word
    su32 q2, rem2;
    {   // (rem, lo) / c: the low word
        su32 r = rem, ql = 0;
        for (int b = 31; b >= 0; --b) {
            const su32 top = r >> 31;
            r = (r << 1) | ((lo >> b) & 1u);
            if (top || r >= c) { r -= c; ql |= 1u << b; }
        }
        q2 = ql; rem2 = r;
    }
    // the 64-bit quotient (q, q2); bits under it: rem2 != 0. Its top 24 bits are the mantissa.
    #define SN_QBIT(n) ((n) < 0 ? 0u : (n) >= 32 ? (q >> ((n) - 32)) & 1u : (q2 >> (n)) & 1u)
    int top = 63; while (top >= 0 && !SN_QBIT(top)) --top;
    if (top < 0) return 0;
    su32 m = 0; for (int b = top; b > top - 24; --b) m = (m << 1) | SN_QBIT(b);
    const su32 half = SN_QBIT(top - 24);
    int sticky = rem2 != 0; for (int b = top - 25; b >= 0 && !sticky; --b) sticky = (int)SN_QBIT(b);
    #undef SN_QBIT
    if (half && (sticky || (m & 1u))) ++m;
    int ex = e + top;                                           // m x 2^(e + top - 23), m in [2^23, 2^24)
    if (m >= 0x1000000u) { m >>= 1; ++ex; }
    return ((su32)(ex + 127) << 23) | (m & 0x7fffffu);
}
// A positive normal float as tenths, rounded (a tempo as the screen shows it). 0 when it is not one or too large.
static inline su32 sn_tenths_of(su32 bits) {
    const su32 ex = (bits >> 23) & 0xffu;
    if ((bits >> 31) || ex < 127u || ex > 140u) return 0;
    const su32 m = (bits & 0x7fffffu) | 0x800000u;             // value = m x 2^(ex - 150)
    su32 hi, lo; sn_mul(m, 10u, &hi, &lo);
    const int sh = 150 - (int)ex;                               // 10 .. 23
    return (lo + (1u << (sh - 1))) >> sh;
}
// A positive normal float times 65536, as a whole number (a tempo in 1/65536 BPM). 0 when not one or over 32767.
static inline su32 sn_q16_of(su32 bits) {
    const su32 ex = (bits >> 23) & 0xffu;
    if ((bits >> 31) || ex < 120u || ex > 141u) return 0;
    const su32 m = (bits & 0x7fffffu) | 0x800000u;
    const int sh = 150 - 16 - (int)ex;                          // m x 2^(ex - 150 + 16)
    return sh >= 0 ? m >> sh : m << (-sh);
}
// log2(v) x 256 for v >= 1 (the fraction a straight line between powers of two: within 0.09 of the true log).
static inline su32 sn_log2q8(su32 v) {
    if (v < 2u) return 0;
    su32 e = 0, t = v;
    if (t >> 16) { e += 16; t >>= 16; }
    if (t >> 8) { e += 8; t >>= 8; }
    if (t >> 4) { e += 4; t >>= 4; }
    if (t >> 2) { e += 2; t >>= 2; }
    if (t >> 1) { e += 1; }
    const su32 frac = e >= 8u ? (v >> (e - 8u)) & 0xffu : (v << (8u - e)) & 0xffu;
    return (e << 8) | frac;
}

// ---------------------------------------------------------------- the envelope
static inline void sn_reset(SnState& s) {
    s.lp1 = s.lp2 = 0; s.acc[0] = s.acc[1] = s.acc[2] = 0; s.k = s.n = 0; s.peak = 0;
    s.circ = 0; s.lag = 0; s.lmax = 0; s.r0 = 0; s.mean = 0; s.events = 0; s.floor = 0; s.total = 0;
}
// `count` frames of the tape (left and right 32-bit words in turn). On the unit this is the hot loop: about 20
// instructions a frame, nothing divided.
static inline void sn_feed(SnMem& M, SnState& s, const si32* f, su32 count) {
    si32 lp1 = s.lp1, lp2 = s.lp2;
    su32 a0 = s.acc[0], a1 = s.acc[1], a2 = s.acc[2], k = s.k, n = s.n;
    for (su32 i = 0; i < count; ++i) {
        const si32 m = (f[2 * i] >> 17) + (f[2 * i + 1] >> 17);     // 16 bits
        lp2 += ((m << 8) - lp2) >> 2;                                 // under about 2 kHz
        lp1 += (lp2 - lp1) >> 5;                                      // under about 220 Hz
        const si32 lo = lp1 >> 8, mid = (lp2 - lp1) >> 8, hi = m - (lp2 >> 8);
        a0 += (su32)(lo < 0 ? -lo : lo); a1 += (su32)(mid < 0 ? -mid : mid); a2 += (su32)(hi < 0 ? -hi : hi);
        if (++k == (su32)SN_HOP) {
            if (n < (su32)SN_NMAX) {
                M.lb[0][n] = (su16)sn_log2q8(a0 + 1u); M.lb[1][n] = (su16)sn_log2q8(a1 + 1u); M.lb[2][n] = (su16)sn_log2q8(a2 + 1u);
                const su32 all = a0 + a1 + a2; if (all > s.peak) s.peak = all;
                ++n;
            }
            a0 = a1 = a2 = 0; k = 0;
        }
    }
    s.lp1 = lp1; s.lp2 = lp2; s.acc[0] = a0; s.acc[1] = a1; s.acc[2] = a2; s.k = k; s.n = n;
}

// The onset strength from the bands' logs, in eight steps so that a frame function can do one and come back (the
// longest is about 2 M cycles at 16,384 hops). `circular`: the stretch is a loop, so the hop before the first is the
// last. Step 0 first, then 1 .. 7 in turn. Answers 2 when there is a next step, 1 when the strength is made, 0 when
// there is nothing to hear (silence, or under a third of a second).
enum { SN_ONSET_STEPS = 8 };
static inline int sn_onsets_step(SnMem& M, SnState& s, int circular, int step) {
    const su32 N = s.n;
    const su32 W = (su32)SN_LOCAL;
    if (step == 0) {
        if (N < 64u || s.peak < (su32)SN_QUIET) return 0;
        su32 top = 0;
        for (int b = 0; b < SN_BANDS; ++b) for (su32 i = 0; i < N; ++i) if (M.lb[b][i] > top) top = M.lb[b][i];
        s.floor = top > (su32)SN_RANGE ? top - (su32)SN_RANGE : 0u;
        return 2;
    }
    if (step >= 1 && step <= 3) {
        // a band's log over a window of four hops (23 ms: a hop alone is shorter than a low note's period, and its
        // sum goes up and down with the note itself), from the hops' own logs: the largest of the four. In place,
        // backwards.
        su16* const L = M.lb[step - 1];
        const su16 w1 = L[N - 1], w2 = L[N - 2], w3 = L[N - 3];   // the loop's last hops, before they change
        for (su32 i = N; i-- > 0;) {
            su32 v = L[i];
            for (su32 j = 1; j <= 3u; ++j) {
                su32 o;
                if (i >= j) o = L[i - j]; else if (circular) o = j - i == 1u ? w1 : j - i == 2u ? w2 : w3; else continue;
                if (o > v) v = o;
            }
            L[i] = (su16)v;
        }
        return 2;
    }
    if (step == 4) {
        // the rise, into d (0 .. 3 x SN_RANGE): each band's rise over SN_LAG hops, less SN_STILL (a held note's own
        // wavering is no onset); and how loud what rose is
        const su32 floor = s.floor;
        for (su32 i = 0; i < N; ++i) {
            su32 o = 0, loud = 0;
            for (int b = 0; b < SN_BANDS; ++b) {
                su32 cur = M.lb[b][i]; if (cur < floor) cur = floor;
                su32 prev = floor;
                if (i >= (su32)SN_LAG) prev = M.lb[b][i - SN_LAG]; else if (circular) prev = M.lb[b][i + N - SN_LAG];
                if (prev < floor) prev = floor;
                if (cur > prev + (su32)SN_STILL) {
                    o += cur - prev - (su32)SN_STILL;
                    const su32 up = cur - floor;                    // the band's size over the floor, out of its log: 64 .. 6400
                    loud += ((256u + (up & 255u)) << (up >> 8) >> 3) << (b < 2 ? 1 : 0);   // the low and the middle band twice: a beat has weight, a hat little
                }
            }
            M.d[i] = (si16)o;
            M.loud[i] = (su16)(loud > 65535u ? 65535u : loud);
        }
        return 2;
    }
    if (step == 5) {
        // smoothed 1 2 1 into lb[1] (the logs are done with)
        su16* const sm = M.lb[1];
        for (su32 i = 0; i < N; ++i) {
            const su32 a = i ? (su32)M.d[i - 1] : (circular ? (su32)M.d[N - 1] : 0u);
            const su32 c = i + 1u < N ? (su32)M.d[i + 1] : (circular ? (su32)M.d[0] : 0u);
            sm[i] = (su16)((a + 2u * (su32)M.d[i] + c + 2u) >> 2);
        }
        return 2;
    }
    if (step == 6) {
        // less the local mean (a running sum over SN_LOCAL hops each side), kept when above it; into lb[2]
        const su16* const sm = M.lb[1];
        su16* const hw = M.lb[2];
        su32 sum = 0, cnt = 0, total = 0;
        // the first window: i = 0, hops 0 .. W (plain) or -W .. W (round the loop)
        for (su32 j = 0; j <= W && j < N; ++j) { sum += sm[j]; ++cnt; }
        if (circular) for (su32 j = 1; j <= W && j < N; ++j) { sum += sm[N - j]; ++cnt; }
        const su32 rec_full = sn_div(65536u, 2u * W + 1u);
        for (su32 i = 0; i < N; ++i) {
            const su32 mean = cnt == 2u * W + 1u ? (sum * rec_full) >> 16 : sn_div(sum, cnt);
            const su32 v = sm[i] > mean ? sm[i] - mean : 0u;
            hw[i] = (su16)v; total += v;
            // slide: add hop i + W + 1, drop hop i - W
            const su32 in = i + W + 1u;
            if (in < N) { sum += sm[in]; ++cnt; } else if (circular) { sum += sm[in - N]; ++cnt; }
            if (i >= W) { sum -= sm[i - W]; --cnt; } else if (circular) { sum -= sm[i + N - W]; --cnt; }
        }
        s.total = total;
        return total ? 2 : 0;
    }
    // step 7: capped at SN_FULL (a rise of 9 dB) and scaled to 0..255: an absolute scale, so that one strum and the
    // wavering after it stay one strum; the mean taken off for the autocorrelation; the onsets counted
    {
        const su16* const hw = M.lb[2];
        const su32 cap = (su32)SN_FULL;
        const su32 scale = sn_div(255u << 16, cap);
        su32 all = 0;
        for (su32 i = 0; i < N; ++i) {
            su32 v = hw[i]; if (v > cap) v = cap;
            v = (v * scale) >> 16; if (v > 255u) v = 255u;
            M.lb[0][i] = (su16)v; all += v;
        }
        s.mean = sn_div(all << 8, N);
        su32 ev = 0, up = 0;
        for (su32 i = 0; i < N; ++i) { const su32 on = M.lb[0][i] >= (su32)SN_EVENT; if (on && !up) ++ev; up = on; }
        s.events = ev;
        const si32 mu = (si32)((s.mean + 128u) >> 8);
        for (su32 i = 0; i < N; ++i) M.d[i] = (si16)((si32)M.lb[0][i] - mu);
    }
    return 1;
}
// All eight steps at once (for the computer's checks).
static inline int sn_onsets(SnMem& M, SnState& s, int circular) {
    for (int step = 0; step < SN_ONSET_STEPS; ++step) { const int r = sn_onsets_step(M, s, circular, step); if (r != 2) return r; }
    return 1;
}

// ---------------------------------------------------------------- the autocorrelation
static inline void sn_acf_begin(SnState& s, int circular) {
    s.circ = circular ? 1u : 0u; s.lag = 0;
    const su32 half = s.n >> 1;
    s.lmax = half < (su32)SN_LMAX ? half : (su32)SN_LMAX;
    s.r0 = 0;
}
// Some lags: about `budget` products. Answers 1 when every lag is done.
static inline int sn_acf_step(SnMem& M, SnState& s, su32 budget) {
    const su32 N = s.n;
    while (s.lag <= s.lmax) {
        const su32 l = s.lag;
        const si16* const a = M.d; const si16* const b = M.d + l;
        si32 acc = 0;
        const su32 n1 = N - l;
        for (su32 i = 0; i < n1; ++i) acc += (si32)a[i] * (si32)b[i];
        if (s.circ) { const si16* const c = M.d + n1; for (su32 i = 0; i < l; ++i) acc += (si32)c[i] * (si32)a[i]; }
        if (!l) { s.r0 = acc > 0 ? acc : 1; M.acf[0] = SN_ONE; }
        else {
            // a share of lag 0, 16384 = 1; plain: times N / (N - l), the unbiased estimate
            const su32 mag = (su32)(acc < 0 ? -acc : acc);
            su32 hi, lo; sn_mul(mag, (su32)SN_ONE, &hi, &lo);
            su32 q = sn_div64(hi, lo, (su32)s.r0, 0);
            if (q > 4u * (su32)SN_ONE) q = 4u * (su32)SN_ONE;
            if (!s.circ) q = sn_div(q * N, n1);
            M.acf[l] = acc < 0 ? -(si32)q : (si32)q;
        }
        ++s.lag;
        if (budget <= N) return s.lag > s.lmax;
        budget -= N;
    }
    return 1;
}
// The autocorrelation at a lag given in 1/256 hops, between two whole lags by a straight line. 0 when the lag was
// not worked out (too far), with *have = 0.
static inline si32 sn_r(const SnMem& M, const SnState& s, su32 xq, int* have) {
    su32 x = xq;
    if (s.circ) {                                               // round the loop: lag l is lag N - l
        const su32 period = s.n << 8;
        if (x >= period) x -= sn_div(x, period) * period;
        if (x > (period >> 1)) x = period - x;
    }
    const su32 i = x >> 8, f = x & 255u;
    if (i + 1u > s.lmax) { if (i == s.lmax && !f) { *have = 1; return M.acf[i]; } *have = 0; return 0; }
    *have = 1;
    return M.acf[i] + (((M.acf[i + 1] - M.acf[i]) * (si32)f) >> 8);
}

// ---------------------------------------------------------------- the score of a beat length
// How much we like a tempo before hearing anything, x 256: a bell over the tempo's log, its middle at 125 BPM, 0.85
// octaves wide (Ellis's and Moelants's "preferred tempo"). One value every 10 BPM from 40 to 220. With the comb below
// it reads a beat between about 80 and 165 BPM: slower playing comes out doubled, faster halved, and the popup's knob
// goes to the other reading in one detent.
#ifdef SN_TUNE
static su16 sn_prior_tab[19]; static si32 sn_w[5] = {4, 4, 2, 4, 3};
#else
static const su16 sn_prior_tab[19] = { 39, 76, 118, 158, 192, 219, 238, 250, 255, 255, 251, 244, 234, 223, 211, 199, 186, 174, 162 };
static const si32 sn_w[5] = {4, 4, 2, 4, 3};   // the beat, two, three, four beats, half a beat
#endif
static inline su32 sn_prior(su32 tq) {
    const su32 bpm16 = sn_div(SN_TQ_K << 4, tq);               // BPM x 16
    if (bpm16 <= 40u * 16u) return sn_prior_tab[0];
    if (bpm16 >= 220u * 16u) return sn_prior_tab[18];
    const su32 x = bpm16 - 40u * 16u, i = sn_div(x, 160u), f = x - i * 160u;
    const si32 lo = sn_prior_tab[i], dl = (si32)sn_prior_tab[i + 1] - lo;
    return (su32)(lo + (dl >= 0 ? (si32)sn_div((su32)dl * f, 160u) : -(si32)sn_div((su32)(-dl) * f, 160u)));
}
// The comb: the autocorrelation at the beat, at two, three and four beats and at half a beat (weights 4, 4, 2, 4, 3),
// over the weights of the lags that were worked out. The half beat keeps a dotted note from passing for the beat.
// 16384 = 1. *ok = 0 when the beat itself lies too far.
static inline si32 sn_comb(const SnMem& M, const SnState& s, su32 tq, int* ok) {
    int h;
    const si32 r1 = sn_r(M, s, tq, &h);
    if (!h) { *ok = 0; return 0; }
    *ok = 1;
    si32 acc = sn_w[0] * r1; su32 w = (su32)sn_w[0];
    for (su32 k = 2; k <= 4u; ++k) {
        if (!sn_w[k - 1]) continue;
        const si32 r = sn_r(M, s, k * tq, &h);
        if (h) { acc += sn_w[k - 1] * r; w += (su32)sn_w[k - 1]; }
    }
    if (sn_w[4]) { const si32 r = sn_r(M, s, tq >> 1, &h); if (h) { acc += sn_w[4] * r; w += (su32)sn_w[4]; } }
    return acc >= 0 ? (si32)sn_div((su32)acc, w) : -(si32)sn_div((su32)(-acc), w);
}
static inline si32 sn_score(const SnMem& M, const SnState& s, su32 tq, int* ok) {
    const si32 c = sn_comb(M, s, tq, ok);
    return *ok ? (c * (si32)sn_prior(tq)) >> 8 : 0;
}

struct SnTempo {
    su32 tq;                      // the beat in 1/256 hops; BPM = 2646000 / tq. 0: none
    su32 conf;                    // how periodic, 0..1000: the comb's value at the beat, as a share of lag 0
    su32 bars;                    // sn_loop: the whole bars that fill the loop
};

// The far lags, for a finer beat length: the mean of the autocorrelation at every multiple of the beat that was
// worked out (up to 16).
static inline si32 sn_far(const SnMem& M, const SnState& s, su32 tq) {
    si32 acc = 0; su32 cnt = 0;
    for (su32 k = 1; k <= 16u; ++k) {
        int h; const si32 r = sn_r(M, s, k * tq, &h);
        if (!h) break;
        acc += r; ++cnt;
    }
    return cnt ? (si32)sn_div((su32)(acc < 0 ? 0 : acc), cnt) : 0;
}

// Without a loop: the best beat among 40..220 BPM. `near_tq`: the tempo the tape has now (0: none); a candidate within
// 4 % of it gets half as much again: a player who taps or dials the tempo roughly first is given the reading nearest it.
static inline SnTempo sn_free(const SnMem& M, const SnState& s, su32 near_tq) {
    SnTempo t = { 0, 0, 0 };
    si32 best = 0; su32 best_tq = 0;
    for (su32 tq = SN_TQ_MIN; tq <= SN_TQ_MAX; tq += tq >> 8) {
        int ok; si32 sc = sn_score(M, s, tq, &ok);
        if (!ok) break;
        if (near_tq) { const su32 dq = tq > near_tq ? tq - near_tq : near_tq - tq; if (dq < (near_tq >> 5) + (near_tq >> 7)) sc += sc >> 1; }
        if (sc > best) { best = sc; best_tq = tq; }
    }
    if (!best_tq) return t;
    // finer: the far lags' mean, 1.2 % each side in steps of 1/2048
    su32 fine = best_tq; si32 fbest = -1;
    const su32 step = (best_tq >> 11) ? best_tq >> 11 : 1u;
    for (si32 k = -24; k <= 24; ++k) {
        const su32 tq = (su32)((si32)best_tq + k * (si32)step);
        if (tq < SN_TQ_MIN || tq > SN_TQ_MAX) continue;
        const si32 f = sn_far(M, s, tq);
        if (f > fbest) { fbest = f; fine = tq; }
    }
    int ok; const si32 c = sn_comb(M, s, fine, &ok);
    t.tq = fine;
    t.conf = c > 0 ? (su32)((c * 1000) >> 14) : 0u;
    return t;
}

// A loop of `frames` frames in a meter of `eighths` eighth notes a bar: for each whole number of bars whose tempo is
// 40..220, the beat is frames x 2 / (eighths x bars) frames long. The best by the same score. Answers the bars in
// t.bars (0: no number of bars fits), *first and *last the range that fits.
static inline su32 sn_loop_tq(su32 frames, su32 eighths, su32 bars) { return sn_div(2u * frames + ((eighths * bars) >> 1), eighths * bars); }
static inline void sn_loop_range(su32 frames, su32 eighths, su32* first, su32* last) {
    // bpm = 1323000 x eighths x bars / frames in 40..220
    su32 hi, lo, rem;
    sn_mul(40u, frames, &hi, &lo); su32 lo_n = sn_div64(hi, lo, 1323000u * eighths, &rem); if (rem) ++lo_n;
    sn_mul(220u, frames, &hi, &lo); const su32 hi_n = sn_div64(hi, lo, 1323000u * eighths, 0);
    *first = lo_n ? lo_n : 1u; *last = hi_n;
}
static inline SnTempo sn_loop(const SnMem& M, const SnState& s, su32 frames, su32 eighths, su32 near_tq) {
    SnTempo t = { 0, 0, 0 };
    su32 first, last; sn_loop_range(frames, eighths, &first, &last);
    si32 best = 0;
    for (su32 n = first; n <= last; ++n) {
        const su32 tq = sn_loop_tq(frames, eighths, n);
        if (tq < SN_TQ_MIN - 64u || tq > SN_TQ_MAX + 64u) continue;
        int ok; si32 sc = sn_score(M, s, tq, &ok);
        if (!ok) continue;
        if (near_tq) { const su32 dq = tq > near_tq ? tq - near_tq : near_tq - tq; if (dq < (near_tq >> 5) + (near_tq >> 7)) sc += sc >> 1; }
        if (sc > best) { best = sc; t.tq = tq; t.bars = n; }
    }
    if (t.tq) { int ok; const si32 c = sn_comb(M, s, t.tq, &ok); t.conf = c > 0 ? (su32)((c * 1000) >> 14) : 0u; }
    return t;
}
// With nothing heard: the bars whose tempo is nearest the tape's own (in ratio). 0: none fits.
static inline su32 sn_loop_guess(su32 frames, su32 eighths, su32 near_tq) {
    su32 first, last; sn_loop_range(frames, eighths, &first, &last);
    su32 best = 0, bd = 0xffffffffu;
    for (su32 n = first; n <= last; ++n) {
        const su32 tq = sn_loop_tq(frames, eighths, n);
        const su32 a = sn_log2q8(tq), b = sn_log2q8(near_tq ? near_tq : 22050u), dq = a > b ? a - b : b - a;
        if (dq < bd) { bd = dq; best = n; }
    }
    return best;
}

// ---------------------------------------------------------------- where the beats fall
// The accents (each onset's strength times how loud it is) summed by their place in the beat; the place with the most
// is where the beats fall: a kick outweighs a hat. Then the first beat a third as strong as the usual one or more: bar 1 for a
// take with no loop. Answers its frame from the stretch's start, less the time the measure itself takes to see an
// onset (SN_SEES frames).
enum { SN_SEES = 150 };
static inline su32 sn_accent(const SnMem& M, su32 i) { return ((su32)M.lb[0][i] * (su32)M.loud[i]) >> 8; }
static inline su32 sn_accent3(const SnMem& M, su32 N, su32 i) {
    su32 v = sn_accent(M, i);
    if (i) { const su32 o = sn_accent(M, i - 1u); if (o > v) v = o; }
    if (i + 1u < N) { const su32 o = sn_accent(M, i + 1u); if (o > v) v = o; }
    return v;
}
static inline su32 sn_anchor(SnMem& M, const SnState& s, su32 tq) {
    const su32 N = s.n, bins = (tq + 255u) >> 8;
    if (!tq || bins > (su32)SN_PH) return 0;
    for (su32 i = 0; i <= bins; ++i) M.ph[i] = 0;
    su32 pos = 0;
    for (su32 i = 0; i < N; ++i) { M.ph[pos >> 8] += sn_accent(M, i) >> 4; pos += 256u; if (pos >= tq) pos -= tq; }
    // the fullest place, with its two neighbours (round the beat)
    su32 bi = 0, bv = 0;
    const su32 nb = tq >> 8 ? tq >> 8 : 1u;                    // whole bins; the last, part-filled one is left out of the search
    for (su32 i = 0; i < nb; ++i) {
        const su32 a = M.ph[i ? i - 1u : nb - 1u] >> 2, c = M.ph[i + 1u < nb ? i + 1u : 0u] >> 2;
        const su32 v = a + (M.ph[i] >> 1) + c;
        if (v > bv) { bv = v; bi = i; }
    }
    // between hops: the centre of the three
    const su32 a = M.ph[bi ? bi - 1u : nb - 1u] >> 8, b = M.ph[bi] >> 8, c = M.ph[bi + 1u < nb ? bi + 1u : 0u] >> 8;
    si32 pq = (si32)(bi << 8);
    if (a + b + c) pq += (si32)sn_div((c << 8) + ((a + b + c) >> 1), a + b + c) - (si32)sn_div((a << 8) + ((a + b + c) >> 1), a + b + c);
    if (pq < 0) pq += (si32)tq;
    // each beat's accent; the first at 30 % of their mean or more
    su32 sum = 0, cnt = 0;
    for (su32 x = (su32)pq; (x >> 8) < N; x += tq) {
        const su32 i = (x + 128u) >> 8; if (i >= N) break;
        sum += sn_accent3(M, N, i) >> 4; ++cnt;
    }
    if (!cnt) return 0;
    const su32 need = (sn_div(sum, cnt) * 77u) >> 4;       // 30 % of the mean (the sums are a sixteenth)
    su32 x = (su32)pq;
    for (; (x >> 8) < N; x += tq) {
        const su32 i = (x + 128u) >> 8; if (i >= N) break;
        if (sn_accent3(M, N, i) >= need) break;
    }
    // x is in 1/256 hops, a hop is 256 frames: x is the frame
    return x > (su32)SN_SEES ? x - (su32)SN_SEES : 0u;
}

// The tempo of a beat length as a float (2646000 / tq) and of a loop's bars (1323000 x eighths x bars / frames).
static inline su32 sn_bpm_bits_tq(su32 tq) { return tq ? sn_ratio_float(SN_TQ_K, 1u, tq) : 0u; }
static inline su32 sn_bpm_bits_loop(su32 frames, su32 eighths, su32 bars) { return frames ? sn_ratio_float(1323000u, eighths * bars, frames) : 0u; }
