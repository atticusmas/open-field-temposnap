// tempo snap: the tape's tempo set from what is recorded on it (OS 1.7.3, a pack of level 7 with two places).
//
// What the player meets. Something is on the tape at a tempo nobody knows: a breakbeat, a guitar played freely. On
// TE's tempo screen (the metronome key), the tape stopped, click the blue knob (the tempo's own knob). A popup in
// TE's look says "listening" with TE's red progress line, then "snap to 97.4?" over "steady" (or "8 bars"). The blue
// knob steps to the other readings (half, two thirds, three halves, double; with a loop, one bar more or fewer). A
// second click sets it;
// any other key leaves everything as it was. Shift and a click of the blue knob there asks "back to 120.0?":
// the tempo, the sync mode and bar 1 from before the snap.
//
// What is listened to. With the loop on: the loop, on the selected track (or the first track that has a take in it).
// Without: the take under the tape head on the selected track (or the nearest one on it). At most 95 s.
//
// How the tempo is found: snap_core.h. With a loop the tempo is the one at which a whole number of bars (of meter's
// meter, when meter is on the unit) fills the loop exactly, and what was heard picks the number of bars. Without a
// loop it is the tempo heard.
//
// What a snap changes: the tempo, through TE's own setter (rounded as TE rounds it), and the sync mode from FREE to
// BEAT MATCH, through TE's own mode setter: the calls TE's tempo screen makes for its two knobs, made on the key
// thread as it makes them. The tape's speed and its sound are never touched. Bar 1 of the metronome moves to the
// loop's start, or to the first strong beat heard: two places of the firmware (snap_places.s, profile.json) add a
// shift to the tape's position as the metronome reads it. The shift is offered to other packs as op1f_temposnap_origin.
//
// What is kept with the tape (level 7, the member `tempo_snap`): the exact tempo (the tape's own file keeps a tenth of
// a BPM), where bar 1 is, and the tempo, mode and bar 1 from before. When the tape comes back and its tempo is the
// kept one rounded to a tenth, the exact one is set again; that call counts its tries in the pack's folder and is
// left alone after two starts that did not get through it.
//
// The tape is read from the frame function, as deck reads it for its waveforms: TE's partition read, 16 KiB a call,
// each only while the disk's lock is free, TE's edit queue idle, the tape stopped and no cache slot waiting to be
// written. Nothing is written to the tape.
#include "build_r6e_card.h"
#include "snap_core.h"

typedef unsigned int u32;
typedef int i32;
typedef unsigned short u16;
typedef unsigned char u8;

extern "C" const Op1fCard op1f_card_temposnap OP1F_NAMED("op1f_card_temposnap");

// ---------------------------------------------------------------- the firmware (OS 1.7.3+0)
#define FW(type, addr) ((type)(addr##u))
typedef int (*IntFn)();
typedef void (*VoidFn)();
typedef void (*Void1Fn)(u32);
typedef void (*Void2Fn)(u32, u32);
typedef int (*PartFn)(int handle, u32 offset, u32 bytes, void* buffer, u32 track, u32 segment);

#define TE_TAPE_INDEX FW(IntFn, 0x8fc219a8)          // the open tape 0..7, -1 none
#define TE_TAPE_HANDLE FW(IntFn, 0x8fc21994)         // its partition's handle, -1 none
#define TE_PART_READ FW(PartFn, 0x8d500688)          // whole sectors; takes the disk's lock itself
#define TE_SYNC_CLEAR FW(VoidFn, 0x8fc9eb40)         // the tap and outside-clock state cleared, as the sync knob does first
#define TE_MODE_SET FW(Void1Fn, 0x8fc9f114)          // (mode): 0 FREE, 1 BEAT MATCH, ...
#define TE_TEMPO_SET FW(Void2Fn, 0x8fc9f07c)         // (bpm float bits, round): asserts 40..220
#define TE_TEMPO_KNOBS FW(Void1Fn, 0x8c0c5028)       // (the tempo controller): its two tempo knobs set from the tempo
#define TE_VALUE_SET FW(Void2Fn, 0x8c0b6900)         // (a knob's value object, value)

enum : u32 {
    A_MODE = 0x11905a04u,          // the transport: 0 stopped, 1 record, 2 play (a byte)
    A_TRACK = 0x11905a08u,         // the selected track, 0..3 (8 tracks: 0..7)
    A_POS = 0x11905a18u,           // the tape's position, frames x 64
    A_LOOP_SET = 0x11905a4du,      // a byte: the loop is on
    A_REC_STATE = 0x848ce528u,     // 2 / 5 waiting, 3 4 6 recording
    A_RECORDING = 0x848ce538u,     // a byte: recording
    A_TAPE_VERSION = 0x848ce52cu,  // the tape's version: TE's callers ask the setter to round when it is above 0
    A_TEMPO = 0x8490c8fcu,         // the tempo, a float
    A_SYNC = 0x8490c8f4u,          // 0 FREE, 1 BEAT MATCH, 2 MIDI SYNC, 3 and 4 PO SYNC
    A_BEAT = 0x84be1978u,          // a beat's length, frames x 16384
    A_LOOP_IN = 0x84c62220u, A_LOOP_OUT = 0x84c62224u,
    A_SNAP = 0x848cff90u,          // the live undo record, 0..7
    A_RECORDS = 0x84c68d88u,       // 8 records of 22,160 bytes: 4 x 969 map words first
    A_CLIP_STATE = 0x8401ebe0u,    // TE's clip store's edit state: 0 idle
    A_CLIP_PTR = 0x8401ebe4u,      // the live clip table: 512 records of 28 bytes, +0 track, +0x14 start, +0x18 stop
    A_SLOTS = 0x84c68ae8u,         // 24 cache slot records of 28 bytes: +2 a write pending, +4 the dirty tracks
    A_DISK_LOCK = 0x080152b4u,     // points to the lock every disk call takes: +0x38 is 1 while it is free, +0x24 the waiting
    A_EDITQ = 0x84bdd8a8u,         // TE's edit queue: +0x88 the next to run, +0x8c the next free place
    A_EDIT_RUN = 0x84bdda08u,      // a byte: the queue's worker is at work
    A_CTRL = 0x849a8bd8u,          // the tempo screen's controller
    A_CTRL_MODE = 0x849a8c00u      // its sync knob's value object (controller + 0x28)
};
enum { REC_BYTES = 22160, TRACK_WORDS = 969, CLIP_MAX = 512, CLIP_SIZE = 28, CLIP_HAS = 0x3800, NO_BLOCK = 0xffff,
       READ_BYTES = 16384, READ_FRAMES = READ_BYTES / 8, READS_A_FRAME = 4, TAPE_END = 15876000 };
enum : u32 { ACF_A_FRAME = 110000u };     // products of the autocorrelation a frame: about 1.4 M cycles
enum : u32 { KEY_SHIFT = 38u, KEY_BLUE_CLICK = 54u, KEY_BLUE_PRESS = 61u, KNOB_BLUE = 0u, SCREEN_TEMPO = 42u,
             PICK_MS = 30000u, MESSAGE_MS = 1800u, BUSY_MS = 4000u, CONF_MIN = 80u, CONF_STEADY = 250u, EVENTS_MIN = 8u };

#define R8(a) (*(volatile u8*)(a))
#define R32(a) (*(volatile u32*)(a))
#define RI(a) (*(volatile i32*)(a))

// meter's meter, when meter is on the unit: numerator x 256 + denominator. Weak: 0 when no pack offers it.
extern "C" const volatile u32 op1f_meter_signature asm("op1f_meter_signature") __attribute__((weak));

// What the two routines read (snap_places.s): the shift in frames x 64, and where the firmware keeps the position.
// And the shift in frames, offered to any pack (bar 1 falls where the position plus it is a whole number of bars).
extern "C" {
volatile u32 op1f_temposnap_words[2] OP1F_NAMED("op1f_temposnap_words") = { 0u, 0x11905a18u };
volatile u32 op1f_temposnap_origin OP1F_NAMED("op1f_temposnap_origin") = 0u;
}

// ---------------------------------------------------------------- shared between the frame and the input
enum { UI_NONE, UI_LISTEN, UI_PICK, UI_MESSAGE };
enum { RQ_NONE, RQ_SNAP, RQ_BACK };
enum { K_HEARD, K_HALF, K_TWO_THIRDS, K_THREE_HALVES, K_DOUBLE, K_BARS, K_BACK };

static volatile u32 g_ui;                 // what the popup shows; written by the frame, and by the input at its own steps
static volatile u32 g_req;                // the input's: a snap or a way back asked
static volatile u32 g_cancel;             // the input's: another key while the popup is up (a count)
static volatile i32 g_turn;               // the input's: the blue knob's turns while a tempo shows, 1024 a detent
static volatile u32 g_applied;            // the input's: a tempo was set (1) or given back (2); the frame keeps it and closes
static volatile u32 g_confirm;            // the input's: a confirm that came on another thread than the key thread

struct Cand { u32 bits, bars, kind; };
enum { CANDS = 64 };
static struct {
    Cand c[CANDS]; u32 count; volatile u32 at;
    u32 loop, guess, conf; i32 anchor;    // anchor: the frame of bar 1 for every candidate, -1 none
} pick;

// What is kept with the tape, and what stands now.
static struct {
    u32 bits;                             // the exact tempo of the last snap; 0 none
    i32 anchor;                           // bar 1's frame; -1: the tape's start, as stock
    u32 prev_bits, prev_mode; i32 prev_anchor;   // from before the last snap; prev_bits 0: nothing to go back to
} kept = { 0u, -1, 0u, 0u, -1 };
static volatile u32 g_kept_dirty;         // to be written with the tape

// ---------------------------------------------------------------- small helpers
static int put_num(char* o, i32 v) {      // a whole number, by subtraction: no division
    static const u32 tens[10] = {1000000000u, 100000000u, 10000000u, 1000000u, 100000u, 10000u, 1000u, 100u, 10u, 1u};
    int k = 0; u32 u = v < 0 ? (u32)-v : (u32)v, started = 0;
    if (v < 0) o[k++] = '-';
    for (int i = 0; i < 10; ++i) {
        char d = '0'; while (u >= tens[i]) { u -= tens[i]; ++d; }
        if (d != '0' || started || i == 9) { o[k++] = d; started = 1; }
    }
    o[k] = 0; return k;
}
static int put_str(char* o, const char* s) { int k = 0; while (s[k]) { o[k] = s[k]; ++k; } o[k] = 0; return k; }
static int put_tenths(char* o, u32 t) { const u32 w = sn_div(t, 10u); int k = put_num(o, (i32)w); o[k++] = '.'; o[k++] = (char)('0' + (t - w * 10u)); o[k] = 0; return k; }

static u32 eighths_a_bar() {              // meter's meter in eighth notes a bar; 8 (4/4) without meter
    if (!&op1f_meter_signature) return 8u;
    const u32 s = op1f_meter_signature, num = s >> 8, den = s & 255u;
    if (!num || num > 16u) return 8u;
    return den == 8u ? num : den == 4u ? 2u * num : 8u;
}
static int meter_in_eighths() { return &op1f_meter_signature && (op1f_meter_signature & 255u) == 8u; }
static u32 tq_of_bits(u32 bits) {         // a tempo as a beat's length in 1/256 hops (2646000 / bpm); 0 when unusable
    const u32 q16 = sn_q16_of(bits);
    if (!q16) return 0;
    u32 hi, lo; sn_mul(SN_TQ_K, 65536u, &hi, &lo);
    return sn_div64(hi, lo, q16, 0);
}
static int tempo_ok(u32 bits) { const u32 t = sn_tenths_of(bits); return t >= 400u && t <= 2200u; }

// ---------------------------------------------------------------- the tape
static u8* mem() { return (u8*)op1f_memory(&op1f_card_temposnap, 0); }
static SnMem& M() { return *(SnMem*)mem(); }
static i32* read_buf() { return (i32*)(mem() + ((sizeof(SnMem) + 511u) & ~511u)); }
static_assert(((sizeof(SnMem) + 511u) & ~511u) + READ_BYTES <= 186368u, "the recipe's memory ask holds the detector's memory and the read buffer");

static int in_ddr(u32 a) { return a >= 0x80000000u && a < 0x90000000u; }
static int disk_quiet() {                 // the disk's lock free with no one waiting, and TE's edit queue idle
    const u32 h = R32(A_DISK_LOCK);
    if (!in_ddr(h) || (h & 3u)) return 0;
    if (R32(h + 0x38u) != 1u || R32(h + 0x24u) != 0u) return 0;
    return R32(A_EDITQ + 0x88u) == R32(A_EDITQ + 0x8cu) && !R8(A_EDIT_RUN) && !R32(A_CLIP_STATE);
}
static int slots_quiet() {                // no cache slot waits to be written: what was just recorded is on the disk
    for (int i = 0; i < 24; ++i) { const u8* s = (const u8*)(A_SLOTS + 28u * (u32)i); if (s[2] || *(const u16*)(s + 4)) return 0; }
    return 1;
}
static int stopped() { return R8(A_MODE) == 0 && RI(A_REC_STATE) == 0 && R8(A_RECORDING) == 0; }
static inline int has_clip(const u8* t, int r) { return (((const u16*)(t + CLIP_HAS))[r >> 4] >> (r & 15)) & 1; }
static inline i32 clip_word(const u8* t, int r, int off) { return *(const i32*)(t + r * CLIP_SIZE + off); }

// The stretch to listen to: 0 found, else why not.
enum { R_OK, R_STOP, R_DISK, R_NO_TAPE, R_BUSY, R_NO_SOUND, R_NO_TEMPO, R_TRACK, R_NO_MEMORY, R_CHANGED, R_SHORT, R_NO_BACK, R_READ, R_COUNT };
static const char* why(int code) {
    static const char* const w[R_COUNT] = {"", "stop the tape", "disk mode on", "no tape", "tape is busy", "no sound here", "no beat found",
        "tracks 1 to 4", "no memory", "tape changed", "short loop", "no snap yet", "tape not read"};
    return code > 0 && code < R_COUNT ? w[code] : "not now";
}
static struct {
    i32 tape, cur, track; u32 loop; i32 from, frames, whole;   // whole: the loop's own length (frames may be less: 95 s)
    i32 at;                               // frames fed
    u32 busy_since, frames_spent, reads, began;
    u32 stage, onset_step;                // 0 reading, 1 onsets (its step), 2 autocorrelation, 3 the tempo
    SnState s; u32 heard;
} job;

static int find_stretch() {
    const i32 tape = TE_TAPE_INDEX();
    if (tape < 0 || tape > 7 || TE_TAPE_HANDLE() < 0) return R_NO_TAPE;
    const i32 cur = RI(A_SNAP);
    if ((u32)cur > 7u) return R_NO_TAPE;
    const u8* t = (const u8*)R32(A_CLIP_PTR);
    if (!t || R32(A_CLIP_STATE)) return R_BUSY;
    i32 track = RI(A_TRACK);
    const i32 pos = (i32)(R32(A_POS) >> 6);
    job.tape = tape; job.cur = cur;
    if (R8(A_LOOP_SET) && RI(A_LOOP_OUT) > RI(A_LOOP_IN)) {
        const i32 a = RI(A_LOOP_IN), b = RI(A_LOOP_OUT);
        u32 with = 0;                                                   // the tracks 1-4 with a take in the loop
        for (int r = 0; r < CLIP_MAX; ++r) {
            if (!has_clip(t, r)) continue;
            const i32 tr = clip_word(t, r, 0), s = clip_word(t, r, 0x14), e = clip_word(t, r, 0x18);
            if ((u32)tr < 4u && e > a && s < b) with |= 1u << tr;
        }
        if (!with) return (u32)track > 3u ? R_TRACK : R_NO_SOUND;
        if ((u32)track > 3u || !((with >> track) & 1u)) { track = 0; while (!((with >> track) & 1u)) ++track; }
        job.loop = 1; job.from = a; job.whole = b - a;
    } else {
        if ((u32)track > 3u) return R_TRACK;
        int best = -1; i32 bd = 0x7fffffff;
        for (int r = 0; r < CLIP_MAX; ++r) {
            if (!has_clip(t, r) || clip_word(t, r, 0) != track) continue;
            const i32 s = clip_word(t, r, 0x14), e = clip_word(t, r, 0x18);
            if (s < 0 || e <= s) continue;
            const i32 d = pos < s ? s - pos : pos >= e ? pos - e + 1 : 0;
            if (d < bd) { bd = d; best = r; }
        }
        if (best < 0) return R_NO_SOUND;
        job.loop = 0; job.from = clip_word(t, best, 0x14); job.whole = clip_word(t, best, 0x18) - job.from;
    }
    job.track = track;
    if (job.from < 0 || job.from + job.whole > TAPE_END) return R_NO_SOUND;
    const i32 most = (i32)SN_NMAX * (i32)SN_HOP;
    job.frames = job.whole < most ? job.whole : most;
    if (job.frames < 22050) return job.loop ? R_SHORT : R_NO_SOUND;
    if (job.loop) {                                                     // no whole number of bars at 40..220 BPM fills it: said at once
        u32 first, last; sn_loop_range((u32)job.whole, eighths_a_bar(), &first, &last);
        if (first > last) return R_SHORT;
    }
    return R_OK;
}

// One read of the stretch and its frames into the detector. 0 went on, 1 the stretch is done, -1 not now, -2 failed.
static int read_step() {
    if (job.at >= job.frames) return 1;
    if (!disk_quiet()) return -1;
    const i32 p = job.from + job.at;
    const u32 chunk = (u32)p >> 14, fo = (u32)p & 16383u, fb = fo & ~(u32)(READ_FRAMES - 1);
    if (chunk >= (u32)TRACK_WORDS) return -2;
    const u32 block = ((const volatile u16*)(A_RECORDS + (u32)job.cur * (u32)REC_BYTES))[(u32)job.track * (u32)TRACK_WORDS + chunk];
    i32* const buf = read_buf();
    u32 n = (u32)READ_FRAMES - (fo - fb);
    if (n > (u32)(job.frames - job.at)) n = (u32)(job.frames - job.at);
    if (block == (u32)NO_BLOCK) { for (u32 i = 0; i < 2u * (u32)READ_FRAMES; ++i) buf[i] = 0; }   // nothing recorded: silence, no read
    else {
        if (block >= 8192u) return -2;
        if (TE_PART_READ(TE_TAPE_HANDLE(), (block << 17) + fb * 8u, (u32)READ_BYTES, buf, (u32)job.track, chunk) < 0) return -2;
        ++job.reads;
    }
    sn_feed(M(), job.s, buf + 2u * (fo - fb), n);
    job.at += (i32)n;
    return job.at >= job.frames ? 1 : 0;
}

// ---------------------------------------------------------------- the popup
static void* g_doc; static void* g_bar;
static u32 g_ui_since, g_shown_at = 0xffffffffu, g_cancel_seen, g_page_up;
static void bar(i32 q1024) {              // TE's red progress line, scaled from its left end (x 187.5); -1 hides it
    if (!g_bar) return;
    op1f_show(g_bar, q1024 >= 0);
    if (q1024 < 0) return;
    const i32 a = q1024 > 1024 ? 1024 : q1024;
    const int m[9] = {a, 0, 0, 0, 1024, 0, (375 * (1024 - a)) >> 1, 0, 1024};
    op1f_move(g_bar, m);
}
static void show(const char* r1, const char* r2) {
    if (!g_doc) return;
    op1f_text_set(g_doc, "ts_r1", r1, 0, OP1F_CENTRE);
    op1f_text_set(g_doc, "ts_r2", r2, 0, OP1F_CENTRE);
}
static void page_open(u32 ms) {
    if (!g_doc) { g_doc = op1f_picture(&op1f_card_temposnap, "temposnap-page.svg"); if (g_doc) g_bar = op1f_node(g_doc, "ts_bar"); }
    bar(-1);
    if (g_doc) { op1f_page_show(&op1f_card_temposnap, g_doc, 0); g_page_up = 1; }
    g_ui_since = ms;
}
static void page_close() { if (g_page_up) { op1f_page_close(&op1f_card_temposnap); g_page_up = 0; } g_ui = UI_NONE; }
static void message(const char* r1, const char* r2, u32 ms) {
    if (!g_page_up) page_open(ms);
    bar(-1); show(r1, r2); g_ui = UI_MESSAGE; g_ui_since = ms;
}
static void show_pick() {
    const Cand& c = pick.c[pick.at < pick.count ? pick.at : 0];
    char a[40], b[40]; int k;
    if (c.kind == K_BACK) { k = put_str(a, "back to "); k += put_tenths(a + k, sn_tenths_of(c.bits)); put_str(a + k, "?"); b[0] = 0; }
    else {
        k = put_str(a, "snap to "); k += put_tenths(a + k, sn_tenths_of(c.bits)); put_str(a + k, "?");
        if (c.kind == K_BARS) { k = put_num(b, (i32)c.bars); k += put_str(b + k, c.bars == 1u ? " bar" : " bars"); if (pick.guess) put_str(b + k, " guess"); }
        else put_str(b, c.kind == K_HALF ? "half" : c.kind == K_TWO_THIRDS ? "two thirds" : c.kind == K_THREE_HALVES ? "three halves" :
                        c.kind == K_DOUBLE ? "double" : pick.conf >= CONF_STEADY ? "steady" : "loose");
    }
    bar(-1); show(a, b);
    g_shown_at = pick.at;
}

// ---------------------------------------------------------------- the candidates
static void cand_add(u32 bits, u32 bars, u32 kind) {
    if (pick.count >= (u32)CANDS || !tempo_ok(bits)) return;
    pick.c[pick.count].bits = bits; pick.c[pick.count].bars = bars; pick.c[pick.count].kind = kind; ++pick.count;
}
// From what was heard. 0, or why there is nothing to show.
static int make_cands() {
    SnMem& m = M(); SnState& s = job.s;
    const u32 near_tq = tq_of_bits(R32(A_TEMPO));
    pick.count = 0; pick.at = 0; pick.loop = job.loop; pick.guess = 0; pick.conf = 0; pick.anchor = -1;
    if (job.loop) {
        const u32 E = eighths_a_bar(), L = (u32)job.whole;
        u32 first, last; sn_loop_range(L, E, &first, &last);
        if (first > last) return R_SHORT;
        u32 bars = 0;
        if (job.heard) {
            const SnTempo t = sn_loop(m, s, L, E, near_tq);
            if (t.tq && t.conf >= CONF_MIN && s.events >= EVENTS_MIN) { bars = t.bars; pick.conf = t.conf; }
        }
        if (!bars) { bars = sn_loop_guess(L, E, near_tq); pick.guess = 1; }
        if (last - first >= (u32)CANDS) {                                // a very long loop: the bars about the pick
            first = bars > first + (u32)CANDS / 2u ? bars - (u32)CANDS / 2u : first;
            if (last - first >= (u32)CANDS) last = first + (u32)CANDS - 1u;
        }
        for (u32 n = first; n <= last; ++n) { if (n == bars) pick.at = pick.count; cand_add(sn_bpm_bits_loop(L, E, n), n, K_BARS); }
        if (!pick.count) return R_SHORT;
        pick.anchor = job.from;
        return R_OK;
    }
    if (!job.heard) return R_NO_SOUND;
    const SnTempo t = sn_free(m, s, near_tq);
    if (!t.tq || t.conf < CONF_MIN || s.events < EVENTS_MIN) return R_NO_TEMPO;
    pick.conf = t.conf;
    cand_add(sn_bpm_bits_tq(2u * t.tq), 0, K_HALF);
    cand_add(sn_bpm_bits_tq(t.tq + (t.tq >> 1)), 0, K_TWO_THIRDS);
    pick.at = pick.count;
    cand_add(sn_bpm_bits_tq(t.tq), 0, K_HEARD);
    cand_add(sn_ratio_float(SN_TQ_K, 3u, 2u * t.tq), 0, K_THREE_HALVES);
    cand_add(sn_bpm_bits_tq(t.tq >> 1), 0, K_DOUBLE);
    if (pick.at >= pick.count) return R_NO_TEMPO;
    pick.anchor = job.from + (i32)sn_anchor(m, s, t.tq);
    return R_OK;
}

// ---------------------------------------------------------------- the snap itself (the key thread; the frame when it must)
static volatile u32 g_set_bits, g_set_mode;     // for the log: what was set
static void set_tempo(u32 bits, u32 mode, u32 round) {
    const u32 was = R32(A_SYNC);
    if (mode != was) { TE_SYNC_CLEAR(); TE_MODE_SET(mode); }
    TE_TEMPO_SET(bits, round);
    TE_TEMPO_KNOBS(A_CTRL);
    if (mode != was) TE_VALUE_SET(A_CTRL_MODE, mode);
}
static void apply() {
    if (g_ui != UI_PICK || g_applied) return;
    const Cand c = pick.c[pick.at < pick.count ? pick.at : 0];
    if (!tempo_ok(c.bits)) return;
    const u32 mode = R32(A_SYNC);
    if (c.kind == K_BACK) {
        const u32 back_mode = kept.prev_mode <= 4u ? kept.prev_mode : mode;
        set_tempo(c.bits, back_mode, 0u);                              // the old float as it was
        kept.bits = 0; kept.anchor = kept.prev_anchor; kept.prev_bits = 0; kept.prev_mode = 0; kept.prev_anchor = -1;
        g_set_bits = R32(A_TEMPO); g_set_mode = R32(A_SYNC);
        g_applied = 2;
        return;
    }
    const u32 old_bits = R32(A_TEMPO); const i32 old_anchor = kept.anchor;
    set_tempo(c.bits, mode ? mode : 1u, RI(A_TAPE_VERSION) > 0 ? 1u : 0u);
    kept.prev_bits = old_bits; kept.prev_mode = mode; kept.prev_anchor = old_anchor;
    kept.bits = R32(A_TEMPO);                                         // as TE rounded it
    kept.anchor = pick.anchor;
    g_set_bits = kept.bits; g_set_mode = R32(A_SYNC);
    g_applied = 1;
}

// ---------------------------------------------------------------- bar 1: the shift the two places add
static u32 o_beat, o_sig; static i32 o_anchor = -2;
static void origin_upkeep() {
    const u32 beat = R32(A_BEAT), sig = &op1f_meter_signature ? op1f_meter_signature : 0x404u;
    if (beat == o_beat && sig == o_sig && kept.anchor == o_anchor) return;
    o_beat = beat; o_sig = sig; o_anchor = kept.anchor;
    u32 shift = 0;
    // An x/8 meter of meter's clicks its eighth notes from the tape's own position: no shift there (README).
    if (kept.anchor >= 0 && !meter_in_eighths() && beat >= (4096u << 14) && beat <= (70000u << 14)) {
        const u32 bar = ((beat >> 6) * eighths_a_bar()) >> 1;          // a bar in 1/256 frames (under 2^30)
        const u32 a = (u32)kept.anchor << 8;                           // under 2^32: the tape ends at 15,876,000
        const u32 rem = a - sn_div(a, bar) * bar;
        shift = rem ? ((bar - rem) >> 8) + 1u : 1u;                    // one frame more: the block that reaches bar 1 clicks it
    }
    op1f_temposnap_words[0] = shift << 6;
    op1f_temposnap_origin = shift;
    // said when bar 1 itself changes (a snap, a way back, a tape, meter's kind of meter), not at every step of the tempo
    const u32 state = kept.anchor < 0 ? 0u : meter_in_eighths() ? 1u : 2u;
    static u32 said_state = 0xffffffffu; static i32 said_anchor = -2;
    if (state == said_state && kept.anchor == said_anchor) return;
    said_state = state; said_anchor = kept.anchor;
    op1f_log(3, "op1f/temposnap.cpp", 6, "temposnap: bar 1 %s: the metronome's shift is %u frame(s) now (bar 1 at frame %d, a beat %u/16384 frames, meter %u/%u)",
             state == 0u ? "at the tape's start" : state == 1u ? "left at the tape's start (meter is in eighth notes)" : "moved", shift, kept.anchor, beat, sig >> 8, sig & 255u);
}

// ---------------------------------------------------------------- what the tape keeps
enum { KEPT_ROOM = 160 };
static const char KEPT[] = "tempo_snap";
static volatile u32 g_told;               // temposnap_changed's: which things were told (bits by OP1F_KEPT_*)
static u32 g_load_wait, g_keep_tape;      // frames until a loaded tape's value is looked at; the base keeps for a tape
static char g_text[KEPT_ROOM];

extern "C" void temposnap_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("temposnap_changed");
extern "C" void temposnap_changed(unsigned where, unsigned which, unsigned how) {
    if (where != (unsigned)OP1F_KEEP_TAPE || which != 0 || how > 31u) return;
    g_told |= 1u << how;
}
static const char* skip(const char* p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p; return p; }
// {"anchor":N,"bits":N,"prev":N,"prevanchor":N,"prevmode":N,"v":1}, in any order; anchors are the frame + 1 (0: none).
static int read_kept(const char* t) {
    u32 got[6] = {0, 0, 0, 0, 0, 0};
    static const char* const names[6] = {"anchor", "bits", "prev", "prevanchor", "prevmode", "v"};
    const char* p = skip(t);
    if (*p != '{') return 0;
    p = skip(p + 1);
    for (;;) {
        if (*p != '"') return 0;
        const char* name = ++p;
        while (*p && *p != '"') ++p;
        if (*p != '"') return 0;
        const u32 n = (u32)(p - name);
        p = skip(p + 1);
        if (*p != ':') return 0;
        p = skip(p + 1);
        if (*p < '0' || *p > '9') return 0;
        u32 v = 0; int digits = 0;
        while (*p >= '0' && *p <= '9') { if (++digits > 10) return 0; v = v * 10u + (u32)(*p - '0'); ++p; }
        for (int k = 0; k < 6; ++k) { u32 i = 0; while (i < n && names[k][i] == name[i]) ++i; if (i == n && !names[k][n]) got[k] = v; }
        p = skip(p);
        if (*p == ',') { p = skip(p + 1); continue; }
        if (*p != '}') return 0;
        break;
    }
    if (got[5] != 1u) return 0;
    kept.bits = tempo_ok(got[1]) ? got[1] : 0u;
    kept.anchor = got[0] && got[0] <= (u32)TAPE_END ? (i32)got[0] - 1 : -1;
    kept.prev_bits = tempo_ok(got[2]) ? got[2] : 0u;
    kept.prev_anchor = got[3] && got[3] <= (u32)TAPE_END ? (i32)got[3] - 1 : -1;
    kept.prev_mode = got[4] <= 4u ? got[4] : 0u;
    return 1;
}
static void text_kept() {
    char* t = g_text; int k = put_str(t, "{\"anchor\":"); k += put_num(t + k, kept.anchor + 1);
    k += put_str(t + k, ",\"bits\":");
    // the float's bits as a whole number (put_num takes 31 bits; a tempo's bits are under 2^31)
    k += put_num(t + k, (i32)kept.bits);
    k += put_str(t + k, ",\"prev\":"); k += put_num(t + k, (i32)kept.prev_bits);
    k += put_str(t + k, ",\"prevanchor\":"); k += put_num(t + k, kept.prev_anchor + 1);
    k += put_str(t + k, ",\"prevmode\":"); k += put_num(t + k, (i32)kept.prev_mode);
    put_str(t + k, ",\"v\":1}");
}

// The exact tempo put back when a tape comes: a call into the firmware in a path a start runs, so it counts its tries
// in the pack's folder (start.bin) and is left alone after two that did not get through.
enum { ST_IDLE, ST_READ, ST_WRITE, ST_CALL, ST_CLEAR };
static u32 st_state, st_tries, st_given_up;
static void start_step(const Op1fFrame* now) {
    if (st_state == ST_IDLE) return;
    if (now->bytes >= 36u && now->disk) return;                           // the computer has the folders: later
    if (st_state == ST_READ) {
        u32 w = 0; const int got = op1f_read(&op1f_card_temposnap, 0, "start.bin", &w, 4u);
        if (got == OP1F_NOT_NOW) return;
        st_tries = got == 4 ? w : 0u;
        if (st_tries >= 2u) {
            st_state = ST_IDLE; st_given_up = 1;
            op1f_log(2, "op1f/temposnap.cpp", 10, "temposnap: two starts did not get through putting the exact tempo back: left alone (the tape's own tenth of a BPM stands; a new snap tries again)");
            return;
        }
        st_state = ST_WRITE; return;
    }
    if (st_state == ST_WRITE) {
        const u32 w = st_tries + 1u; const int r = op1f_write(&op1f_card_temposnap, 0, "start.bin", &w, 4u);
        if (r == OP1F_NOT_NOW) return;
        if (r < 0) { st_state = ST_IDLE; op1f_log(2, "op1f/temposnap.cpp", 11, "temposnap: the try could not be counted (%d): the exact tempo is not put back", r); return; }
        st_state = ST_CALL; return;
    }
    if (st_state == ST_CALL) {
        // still the same tape's rounded tempo, the tape stopped, no popup of ours
        if (kept.bits && R32(A_TEMPO) != kept.bits && sn_tenths_of(R32(A_TEMPO)) == sn_tenths_of(kept.bits) && stopped() && g_ui == UI_NONE) {
            const u32 was = R32(A_TEMPO);
            TE_TEMPO_SET(kept.bits, 0u);
            TE_TEMPO_KNOBS(A_CTRL);
            op1f_log(3, "op1f/temposnap.cpp", 12, "temposnap: the tape's exact tempo put back: float %08x -> %08x (try %u)", was, R32(A_TEMPO), st_tries + 1u);
        }
        st_state = ST_CLEAR; return;
    }
    if (st_state == ST_CLEAR) {
        const int r = op1f_remove(&op1f_card_temposnap, 0, "start.bin");
        if (r == OP1F_NOT_NOW) return;
        st_state = ST_IDLE;
    }
}

static void tape_loaded() {
    const int got = op1f_value_get(&op1f_card_temposnap, OP1F_KEEP_TAPE, 0, KEPT, g_text, sizeof g_text);
    if (got == OP1F_NOT_NOW) { g_load_wait = 1; return; }                  // asked again at the next frame
    kept.bits = 0; kept.anchor = -1; kept.prev_bits = 0; kept.prev_mode = 0; kept.prev_anchor = -1;
    g_keep_tape = got >= 0 || got == OP1F_NO_FILE;
    if (got < 0) { if (got != OP1F_NO_FILE) op1f_log(2, "op1f/temposnap.cpp", 7, "temposnap: the base does not keep a snap with this tape (answer %d)", got); return; }
    if (!read_kept(g_text)) return;
    const u32 now_bits = R32(A_TEMPO);
    if (kept.bits && sn_tenths_of(now_bits) != sn_tenths_of(kept.bits)) kept.bits = 0;   // the tempo was changed since: bar 1 stays
    op1f_log(3, "op1f/temposnap.cpp", 8, "temposnap: the tape holds a snap: tempo float %08x (%s), bar 1 at frame %d, before it %08x",
             kept.bits, !kept.bits ? "changed since" : kept.bits == now_bits ? "as it stands" : "the tape's file kept a tenth: to be put back", kept.anchor, kept.prev_bits);
    if (kept.bits && kept.bits != now_bits && !st_given_up && st_state == ST_IDLE) st_state = ST_READ;
}
static void tape_keep() {
    if (!g_kept_dirty || !g_keep_tape) return;
    text_kept();
    const int r = op1f_value_set(&op1f_card_temposnap, OP1F_KEEP_TAPE, 0, KEPT, g_text);
    if (r == OP1F_NOT_NOW) return;
    g_kept_dirty = 0;
    if (r != 0) op1f_log(2, "op1f/temposnap.cpp", 9, "temposnap: the snap could not be kept with the tape (answer %d)", r);
}

// ---------------------------------------------------------------- the frame
static u32 g_frames, g_said, g_turn_seen;
static void fail(int code, u32 ms) {
    op1f_log(3, "op1f/temposnap.cpp", 3, "temposnap: nothing set: %s (tape %d, track %d, %s, %d frames from %d; %u hops, %u onsets, loudest hop %u)", why(code),
             job.tape + 1, job.track + 1, job.loop ? "the loop" : "a take", job.frames, job.from, job.s.n, job.s.events, job.s.peak);
    message(why(code), "", ms);
}

extern "C" void temposnap_frame(const Op1fFrame* now) OP1F_NAMED("temposnap_frame");
extern "C" void temposnap_frame(const Op1fFrame* now) {
    const u32 ms = now->ms;
    const u32 disk = now->bytes >= 36u ? now->disk : 0u;
    ++g_frames;
    if (!g_said && g_frames >= 2u) {
        g_said = 1;
        op1f_log(3, "op1f/temposnap.cpp", 1, "temposnap: version %u runs: 2 places of the firmware, %u bytes of working memory %s", op1f_card_temposnap.version,
                 186368u, mem() ? "given" : "not given yet");
    }
    // the tape's kept value
    { const u32 told = g_told; g_told = 0;
      if (told & ((1u << OP1F_KEPT_LOADED) | (1u << OP1F_KEPT_MADE) | (1u << OP1F_KEPT_START))) g_load_wait = 30u; }
    if (g_load_wait && !--g_load_wait) tape_loaded();
    start_step(now);
    tape_keep();
    origin_upkeep();

    // a snap just made on the key thread
    if (g_applied) {
        const u32 a = g_applied; g_applied = 0;
        g_kept_dirty = 1;
        op1f_log(3, "op1f/temposnap.cpp", 5, "temposnap: %s: tempo float %08x (%u tenths), sync mode %u, bar 1 at frame %d; before: %08x, mode %u",
                 a == 2u ? "given back" : "set", g_set_bits, sn_tenths_of(g_set_bits), g_set_mode, kept.anchor, kept.prev_bits, kept.prev_mode);
        if (st_given_up) { st_given_up = 0; op1f_remove(&op1f_card_temposnap, 0, "start.bin"); }
        page_close();
    }
    if (g_confirm && g_ui == UI_PICK) { g_confirm = 0; apply(); return; }   // a confirm that did not come on the key thread
    g_confirm = 0;

    // the popup's own end: TE's power popup, the disk mode, another screen under it, time
    const u32 cancels = g_cancel;
    if (g_ui != UI_NONE) {
        const int gone = now->popup || disk || cancels != g_cancel_seen ||
                         (g_ui == UI_PICK && ms - g_ui_since > PICK_MS) || (g_ui == UI_MESSAGE && ms - g_ui_since > MESSAGE_MS);
        if (gone) {
            if (g_ui == UI_LISTEN) op1f_log(3, "op1f/temposnap.cpp", 4, "temposnap: the listening was left (%s)", now->popup ? "TE's popup" : disk ? "the disk mode" : "a key");
            page_close(); g_req = RQ_NONE;
        }
    }
    g_cancel_seen = cancels;

    // a request
    if (g_req != RQ_NONE && g_ui == UI_NONE) {
        const u32 rq = g_req; g_req = RQ_NONE;
        g_turn = 0; g_turn_seen = 0;
        if (rq == RQ_BACK) {
            if (!kept.prev_bits) { message(why(R_NO_BACK), "", ms); return; }
            pick.count = 0; pick.at = 0; pick.loop = 0; pick.guess = 0; pick.conf = 0; pick.anchor = kept.prev_anchor;
            cand_add(kept.prev_bits, 0, K_BACK);
            if (!pick.count) { message(why(R_NO_BACK), "", ms); return; }
            page_open(ms); show_pick(); g_ui = UI_PICK;
            return;
        }
        int code = disk ? R_DISK : !stopped() ? R_STOP : !mem() ? R_NO_MEMORY : find_stretch();
        if (code != R_OK) { job.s.n = 0; job.s.events = 0; job.s.peak = 0; fail(code, ms); return; }
        sn_reset(job.s); job.at = 0; job.stage = 0; job.onset_step = 0; job.heard = 0; job.busy_since = 0; job.frames_spent = 0; job.reads = 0; job.began = ms;
        page_open(ms); show("listening", ""); bar(0);
        g_ui = UI_LISTEN;
        return;
    }

    if (g_ui == UI_LISTEN) {
        ++job.frames_spent;
        if (!stopped()) { fail(R_STOP, ms); return; }
        if (TE_TAPE_INDEX() != job.tape || RI(A_SNAP) != job.cur) { fail(R_CHANGED, ms); return; }
        if (job.stage == 0) {
            int r = 0;
            if (!slots_quiet()) r = -1;
            for (int k = 0; k < READS_A_FRAME && r == 0; ++k) r = read_step();
            if (r == -2) { fail(R_READ, ms); return; }
            if (r == -1) { if (!job.busy_since) job.busy_since = ms | 1u; else if (ms - job.busy_since > BUSY_MS) { fail(R_BUSY, ms); return; } }
            else job.busy_since = 0;
            if (r == 1) job.stage = 1;
            bar((i32)sn_div((u32)job.at >> 4, ((u32)job.frames >> 14) + 1u) * 3 >> 2);   // reading: three quarters of the line
            return;
        }
        if (job.stage == 1) {                                             // the onset strength, a step a frame
            const int circular = job.loop && job.frames == job.whole;
            const int r = sn_onsets_step(M(), job.s, circular, (int)job.onset_step);
            if (r == 2) { ++job.onset_step; return; }
            job.heard = (u32)r;
            if (job.heard) sn_acf_begin(job.s, circular);
            job.stage = job.heard ? 2u : 3u;
            return;
        }
        if (job.stage == 2) {
            if (sn_acf_step(M(), job.s, ACF_A_FRAME)) job.stage = 3;
            bar(768 + (i32)sn_div(job.s.lag * 256u, job.s.lmax + 1u));
            return;
        }
        const int code = make_cands();
        if (code != R_OK) { fail(code, ms); return; }
        const Cand& c = pick.c[pick.at];
        op1f_log(3, "op1f/temposnap.cpp", 2, "temposnap: heard tape %d track %d, %s of %d frames from %d (%u listened): %u hops, %u onsets, sure %u/1000%s; %u reading(s), the pick %u tenths (%u bars), bar 1 at frame %d; %u read(s), %u frame(s), %u ms",
                 job.tape + 1, job.track + 1, job.loop ? "the loop" : "a take", job.whole, job.from, (u32)job.frames, job.s.n, job.s.events, pick.conf, pick.guess ? " (a guess from the tempo now)" : "",
                 pick.count, sn_tenths_of(c.bits), c.bars, pick.anchor, job.reads, job.frames_spent, ms - job.began);
        g_turn = 0; g_turn_seen = 0;
        show_pick(); g_ui_since = ms; g_ui = UI_PICK;
        return;
    }
    if (g_ui == UI_PICK) {
        // the blue knob: a reading a detent
        const i32 turned = g_turn; const i32 steps = (turned - (i32)g_turn_seen) >> 10;
        if (steps) {
            g_turn_seen += (u32)(steps << 10);
            i32 at = (i32)pick.at + steps;
            if (at < 0) at = 0;
            if (at >= (i32)pick.count) at = (i32)pick.count - 1;
            pick.at = (u32)at; g_ui_since = ms;
        }
        if (g_shown_at != pick.at) show_pick();
    }
}

// ---------------------------------------------------------------- the keys
extern "C" int temposnap_input(const Op1fInput* e) OP1F_NAMED("temposnap_input");
extern "C" int temposnap_input(const Op1fInput* e) {
    const int down = e->what == (u32)OP1F_DOWN || e->what == (u32)OP1F_DOWN_SHIFT;
    if (g_ui == UI_MESSAGE) {                                              // a message: a key closes it and goes on to TE
        if (down || e->what == (u32)OP1F_TURN) g_cancel = g_cancel + 1;
        return 0;
    }
    if (g_ui != UI_NONE) {                                                 // our popup is up: every key and knob is ours
        if (e->what == (u32)OP1F_TURN) { if (e->key == KNOB_BLUE && g_ui == UI_PICK) g_turn = g_turn + e->turn; return 1; }
        if (e->key == KEY_BLUE_PRESS) return 1;                            // the press under a click: nothing by itself
        if (e->key == KEY_BLUE_CLICK) {
            if (down && g_ui == UI_PICK) {
                if (e->bytes >= 40u && e->thread == (u32)OP1F_KEY_THREAD) apply(); else g_confirm = 1;
            }
            return 1;
        }
        if (e->key == KEY_SHIFT) return 0;                                 // shift may be let go, or held: TE's
        if (down) { g_cancel = g_cancel + 1; return 1; }
        return 0;                                                          // a release: TE's
    }
    if (e->key == KEY_BLUE_CLICK && e->screen == SCREEN_TEMPO) {
        if (down && g_req == RQ_NONE) g_req = e->shift || e->what == (u32)OP1F_DOWN_SHIFT ? (u32)RQ_BACK : (u32)RQ_SNAP;
        return 1;
    }
    return 0;
}
