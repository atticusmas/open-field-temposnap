// move_core.h: tempo snap 2's move of the whole recording onto TE's own grid, the arithmetic only (no address of the
// firmware). Compiled into the pack and into the computer's checks (tests/move_test.cpp), the same text.
//
// The idea. Stock has no grid origin: TE's bar lines stand at k x bar from
// the tape's frame 0, for the metronome, TE's tape grid, its bar keys and snaps, MIDI song position, and every pack.
// After a snap sets the tempo, the recording is moved by a few frames (less than a bar) so that its bar 1 lands on one
// of those lines; then everything agrees with the recording and nothing of the firmware needs changing.
//
// Positions are frames. A bar is kept as TE keeps its beat, in frames x 16384, as a pair of words.
//
// Rules of code on the unit: no library, no division by a variable (long division by shifts and subtractions), no
// 64-bit type (its shifts and multiplies would ask the compiler's helpers, which no pack offers), no floating point.
#pragma once

typedef unsigned int mu32;
typedef int mi32;
typedef unsigned short mu16;

enum {
    MV_CHUNK = 16384,            // frames a chunk of a track (TE's tape store)
    MV_CHUNKS = 969,             // chunks a track: 6 minutes
    MV_TAPE_END = 15876000,      // TE's last frame of the tape (kMaxTapePos)
    MV_NONE = 0xffff             // a chunk with no block
};

// TE's bar from its beat word (a quarter note, frames x 16384) and the bar's length in eighth notes (8 in 4/4, 6 in
// 3/4 and 6/8, 7 in 7/8): frames x 16384, exact, as a pair of words (hi, lo). 0 when the beat is out of TE's range
// (40..220 BPM is 12,027..66,150 frames a beat) or the meter is out of 1..32 eighths.
struct MvBar { mu32 hi, lo; };
static inline MvBar mv_bar(mu32 beat_q14, mu32 eighths) {
    MvBar b = {0u, 0u};
    if (beat_q14 < (4096u << 14) || beat_q14 > (70000u << 14) || eighths < 1u || eighths > 32u) return b;
    // beat x eighths / 2, by halves of 16 bits (no 64-bit multiply on the unit)
    const mu32 lo16 = (beat_q14 & 0xffffu) * eighths, hi16 = (beat_q14 >> 16) * eighths;   // each under 2^22
    mu32 lo = lo16 + (hi16 << 16); mu32 hi = (hi16 >> 16) + (lo < lo16 ? 1u : 0u);
    b.lo = (lo >> 1) | (hi << 31); b.hi = hi >> 1;
    return b;
}
static inline int mv_bar_ok(MvBar b) { return b.hi || b.lo; }

// The two moves that put frame `anchor` (bar 1 of the recording) on a line of TE's grid (k x bar from frame 0, exact in
// frames x 16384): later by `later` frames, or earlier by `earlier` frames. Either way bar 1 then stands less than a
// frame after the line (TE's metronome clicks the block that reaches its line). Both 0: on a line already.
static inline void mv_offsets(mi32 anchor, MvBar bar, mu32* later, mu32* earlier) {
    *later = 0; *earlier = 0;
    if (anchor < 0 || !mv_bar_ok(bar) || anchor > MV_TAPE_END) return;
    // rem = (anchor x 16384) mod bar, by long division a bit at a time (anchor x 16384 has 38 bits)
    mu32 rh = 0, rl = 0;
    for (int k = 37; k >= 0; --k) {
        const mu32 bit = k >= 14 ? ((mu32)anchor >> (k - 14)) & 1u : 0u;
        rh = (rh << 1) | (rl >> 31); rl = (rl << 1) | bit;
        if (rh > bar.hi || (rh == bar.hi && rl >= bar.lo)) { const mu32 b = rl < bar.lo ? 1u : 0u; rl -= bar.lo; rh -= bar.hi + b; }
    }
    if (!rh && rl < 16384u) return;                        // on a line already (within a frame after it)
    // later = ceil((bar - rem) / 16384), earlier = floor(rem / 16384): each under 2^32 frames x ... (a bar < 2^19 frames)
    mu32 dh = bar.hi - rh - (bar.lo < rl ? 1u : 0u), dl = bar.lo - rl;
    const mu32 up = dl + 16383u; dh += up < dl ? 1u : 0u; dl = up;
    *later = (dl >> 14) | (dh << 18);
    *earlier = (rl >> 14) | (rh << 18);
}

// What stands on the tape, for the choice: the first clip's start and the last clip's stop (frames; none: first > last),
// and the loop's in and out when TE's loop is on (on = 0: the loop moves with the audio but bounds nothing; it is held
// inside the tape).
struct MvSpan { mi32 first, last; mi32 loop_in, loop_out; int loop_on; };
enum { MV_NEEDED_NOT = 0, MV_NO_ROOM = 0x7fffffff };
// The move to make, in frames (later > 0, earlier < 0); MV_NEEDED_NOT (0) when bar 1 is on a line already or nothing is
// recorded; MV_NO_ROOM when neither move keeps every clip (and a loop that is on) inside the tape: audio before the
// earlier move's frames and after the later move's last ones.
// Of the two that fit, the shorter (a tie goes later): nothing is ever cut.
static inline mi32 mv_choose(mu32 later, mu32 earlier, const MvSpan& s) {
    if (!later && !earlier) return MV_NEEDED_NOT;
    if (s.first > s.last) return MV_NEEDED_NOT;
    const int ok_later = later && (mi32)later <= MV_TAPE_END - s.last && (!s.loop_on || (mi32)later <= MV_TAPE_END - s.loop_out);
    const int ok_earlier = earlier && (mi32)earlier <= s.first && (!s.loop_on || (mi32)earlier <= s.loop_in);
    if (ok_later && ok_earlier) return earlier < later ? -(mi32)earlier : (mi32)later;
    if (ok_later) return (mi32)later;
    if (ok_earlier) return -(mi32)earlier;
    return MV_NO_ROOM;
}

// A loop point moved with the audio, held inside the tape.
static inline mi32 mv_point(mi32 p, mi32 shift) {
    if (p < 0) return p;
    mi32 q = p + shift;
    if (q < 0) q = 0;
    if (q > MV_TAPE_END) q = MV_TAPE_END;
    return q;
}

// Where output chunk c's frames come from: source frames [c x 16384 - shift, ... + 16384) are source chunk *a from
// frame *off on, then (when *off is not 0) chunk *a + 1 from its frame 0. *a may be -1 or past the last chunk: silence.
static inline void mv_source(int c, mi32 shift, int* a, int* off) {
    const mi32 f = c * MV_CHUNK - shift;
    *a = f >> 14;                                          // floor, also below 0 (arithmetic shift)
    *off = f & (MV_CHUNK - 1);
}
// Output chunk c of a track whose map is `map` (MV_CHUNKS words) holds anything: one of its sources has a block.
static inline int mv_needed(const mu16* map, int c, mi32 shift) {
    int a, off; mv_source(c, shift, &a, &off);
    if (a >= 0 && a < MV_CHUNKS && map[a] != MV_NONE) return 1;
    if (off && a + 1 >= 0 && a + 1 < MV_CHUNKS && map[a + 1] != MV_NONE) return 1;
    return 0;
}

// Output chunk c (2 words a frame: MV_CHUNK x 2 words) made from its two source chunks a and a + 1 (mv_source), each
// 2 x MV_CHUNK words at w0 and w1 (a chunk with no block, or outside the tape, may hold anything: it is not read). A
// plain copy: every sample as recorded, bit for bit.
static inline void mv_copy_words(mi32* d, const mi32* s, int n) { for (int i = 0; i < n; ++i) d[i] = s[i]; }
static inline void mv_zero_words(mi32* d, int n) { for (int i = 0; i < n; ++i) d[i] = 0; }
static inline void mv_render(mi32* out, const mi32* w0, const mi32* w1, int c, mi32 shift) {
    int a, off; mv_source(c, shift, &a, &off);
    const int head = MV_CHUNK - off;                       // frames from the first source chunk
    if (a >= 0 && a < MV_CHUNKS) mv_copy_words(out, w0 + 2 * off, 2 * head); else mv_zero_words(out, 2 * head);
    if (off) {
        if (a + 1 >= 0 && a + 1 < MV_CHUNKS) mv_copy_words(out + 2 * head, w1, 2 * off);
        else mv_zero_words(out + 2 * head, 2 * off);
    }
}
