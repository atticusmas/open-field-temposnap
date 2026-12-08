// tempo snap: the tape's tempo set from what is recorded on it, and the recording moved onto TE's own grid (OS 1.7.3,
// a pack of level 7 with three places).
//
// What the player meets. Something is on the tape at a tempo nobody knows: a breakbeat, a guitar played freely. On
// TE's tempo screen (the metronome key), the tape stopped, click the blue knob (the tempo's own knob). A popup in
// TE's look says "listening" with TE's red progress line, then "snap to 97.4?" over "steady" (or "8 bars"). The blue
// knob steps to the other readings (half, two thirds, three halves, double; with a loop, one bar more or fewer). A
// second click sets it;
// any other key leaves everything as it was. Shift and a click of the blue knob there asks "back to 120.0?":
// the tempo, the sync mode and bar 1 from before the snap.
//
// Version 2: the move onto TE's grid. Stock has no grid origin: TE's bar lines stand at k x bar from the tape's frame 0
// for the metronome, TE's tape grid, its bar keys and snaps, MIDI song position, and every pack. Version 1 moved only
// the metronome's bar 1 (two places), so the rest disagreed with it. Now, once the
// tempo is set, the popup asks "move 210 ms later? / rewrites the tape": a blue click moves the whole recording (all
// tracks, 5-8 with 8 tracks, the clips, the loop) later or earlier by less than a bar, so that its bar 1 lands on a
// line of TE's own grid; then everything agrees with the recording and the metronome needs no shift. The shorter of
// the two moves that keep every clip inside the tape is made; nothing is ever cut. TE's own undo (hold tape, press <<)
// takes the move back, and redo gives it again. Any other key at the question: no move, and bar 1 is the metronome's
// as in version 1. A tape snapped by version 1 keeps its shift.
//
// How the move is safe: speedlock's write path (the speedlock pack's) with a speed of 1 and an offset. The plan, on
// TE's main loop under TE's tape lock, reserves FREE chunks (no undo record holds them); the copy writes only those,
// sample for sample, a few chunks a pass of the main loop; a journal (user/pf/temposnap/journal.bin); the switch in
// one pass under TE's tape lock: TE's snapshot (its undo point), the new chunks through TE's map setters (8 tracks'
// for tracks 5-8), every clip moved and TE's relink, the map file saved by TE's own flush; then the loop. A power cut
// before the switch leaves the tape as it was; after it, the next start finishes the switch from the journal. The
// third place (profile.json) is a load in TE's main loop that our routine makes itself after one step of the move.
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
// The tape is read for listening from the frame function, as deck reads it for its waveforms: TE's partition read,
// 16 KiB a call, each only while the disk's lock is free, TE's edit queue idle, the tape stopped and no cache slot
// waiting to be written. The move writes the tape only from TE's main loop (above).
#include "build_r6e_card.h"
#include "snap_core.h"
#include "speedlock_core.h"
#include "move_core.h"

typedef unsigned int u32;
typedef int i32;
typedef unsigned short u16;
typedef unsigned char u8;

extern "C" const Op1fCard op1f_card_temposnap OP1F_NAMED("op1f_card_temposnap");

// ---------------------------------------------------------------- the firmware (OS 1.7.3+0); os/tape.md, os/tempo-sync.md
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
// the move's (speedlock's and fit's calls, os/tape.md): all on TE's main loop, from our third place
typedef int (*Part4Fn)(int handle, u32 offset, u32 bytes, void* buffer);
typedef void (*VoidI2Fn)(i32, i32);
typedef void (*VoidI3Fn)(i32, i32, i32);
typedef int (*IntIntFn)(int);
typedef int (*SemTakeFn)(u32 handle, u32 ticks);
typedef void* (*PtrFn)();
typedef void (*PtrArgFn)(void*);
typedef int (*FileSizeFn)(const char* path);
typedef int (*FileOpenFn)(const char* path, const char* mode);
typedef int (*FileReadFn)(void* buffer, int size, int count, int fd);
typedef int (*FileCloseFn)(int fd);
typedef void (*ClipSetFn)(void* store, i32 id, const i32* record, i32 to_document);
#define TE_PART_READ4 FW(Part4Fn, 0x8d500688)         // the partition read, as speedlock calls it
#define TE_PART_WRITE FW(Part4Fn, 0x8d500b88)
#define TE_PART_SYNC FW(VoidFn, 0x8d500f94)
#define TE_MAP_SET FW(VoidI3Fn, 0x8fc22650)           // (track, chunk, block): the live record's map, its bits kept
#define TE_COUNT_FREE FW(IntFn, 0x8fc22804)          // chunks no record holds
#define TE_SNAPSHOT FW(VoidI2Fn, 0x8fc23128)          // take_snapshot_ex(min free, tag): TE's undo point
#define TE_MAP_DIRTY FW(VoidFn, 0x8fc22064)
#define TE_MAP_FLUSH FW(VoidFn, 0x8fc230f4)          // the map file saved now if dirty (a temporary renamed)
#define TE_INVALIDATE FW(VoidI2Fn, 0x8fc218f8)        // (start, end frames): cache slots over them loaded again
#define TE_CLIPS FW(PtrFn, 0x8d4ed944)               // the live clip table
#define TE_RELINK FW(PtrArgFn, 0x8d4ee6f8)           // the tape document's "clips" made again from the table
#define TE_CLIP_SET FW(ClipSetFn, 0x8d4ee98c)        // a record into the store at an id
#define TE_EDIT_BUSY FW(IntFn, 0x8f00bfbc)           // TE's edit queue: 0 idle
#define TE_SEM_TAKE FW(SemTakeFn, 0x8c04fdc4)        // (semaphore, ticks): not 0 when taken
#define TE_SEM_GIVE FW(Void1Fn, 0x8fca8272)          // (the semaphore's word's address)
#define TE_LOOP_IN FW(IntIntFn, 0x8f020144)
#define TE_LOOP_OUT FW(IntIntFn, 0x8f0201a8)
#define TE_TAPE_MODEL FW(PtrFn, 0x8c0c1dd0)          // the tape's settings object
#define TE_MODEL_CHANGED FW(PtrArgFn, 0x8fca1ed2)    // its settings written into the tape's document soon
#define TE_FILE_SIZE FW(FileSizeFn, 0x8c051f9c)
#define TE_FILE_OPEN FW(FileOpenFn, 0x8fc8a9d8)
#define TE_FILE_READ FW(FileReadFn, 0x8fc8a9a8)
#define TE_FILE_CLOSE FW(FileCloseFn, 0x8fc8a994)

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
    A_CTRL_MODE = 0x849a8c00u,     // its sync knob's value object (controller + 0x28)
    // the move's
    A_SNAPS = 0x848cff94u, A_MAP_DIRTY = 0x848cff9cu,   // the undo records in use; the map file's dirty byte
    A_REFS = 0x84c94208u,          // 8,192 reference bytes: bit n, record n holds the chunk
    A_TAPE_LOCK = 0x84c62214u,     // the tape service's semaphore
    A_LOOP_ENGAGED = 0x11905a4eu,
    A_PARTS = 0x84020c4cu,         // the raw partitions, 20 bytes each, +0x10 open
    A_MODE_RB = 0x848daec0u        // the text "rb"
};
enum { REC_BYTES = 22160, TRACK_WORDS = 969, CLIP_MAX = 512, CLIP_SIZE = 28, CLIP_HAS = 0x3800, NO_BLOCK = 0xffff,
       READ_BYTES = 16384, READ_FRAMES = READ_BYTES / 8, READS_A_FRAME = 4, TAPE_END = 15876000 };
enum { REC_CLIPS = 0x1e48, REC_TAG = 22156, MAP_WORDS = 4 * TRACK_WORDS, ALL_WORDS = 8 * TRACK_WORDS, CHUNK_BYTES = 0x20000,
       POOL = 8192, MARGIN = 64, CLIPREC_WORDS = 7 };
// Our undo records' tags: negative, so TE's undo reloads the changed range (as speedlock's, fit's: each its own base)
enum : u32 { TAG_BASE = 0x8d10c600u };
enum : u32 { ACF_A_FRAME = 110000u };     // products of the autocorrelation a frame: about 1.4 M cycles
enum : u32 { KEY_SHIFT = 38u, KEY_BLUE_CLICK = 54u, KEY_BLUE_PRESS = 61u, KNOB_BLUE = 0u, SCREEN_TEMPO = 42u,
             PICK_MS = 30000u, MESSAGE_MS = 1800u, BUSY_MS = 4000u, CONF_MIN = 80u, CONF_STEADY = 250u, EVENTS_MIN = 8u };

#define R8(a) (*(volatile u8*)(a))
#define R32(a) (*(volatile u32*)(a))
#define RI(a) (*(volatile i32*)(a))

// meter's meter, when meter is on the unit: numerator x 256 + denominator. Weak: 0 when no pack offers it.
extern "C" const volatile u32 op1f_meter_signature asm("op1f_meter_signature") __attribute__((weak));
// 8 tracks' API for another pack (our 8 tracks offers it): the maps of tracks 5-8 by undo record, a check that nothing
// of tracks 5-8 is in flight, and the live record's entry set as TE's map setter sets TE's. Weak: 0 unbound. Without
// it, a tape with a clip on tracks 5-8 is not moved (speedlock's rule).
extern "C" const u32 op1f_ext_api asm("op1f_ext_api") __attribute__((weak));
extern "C" const u16* op1f_ext_map(i32 record, i32 track) asm("op1f_ext_map") __attribute__((weak));
extern "C" int op1f_ext_quiet() asm("op1f_ext_quiet") __attribute__((weak));
extern "C" int op1f_ext_put(i32 track, i32 logical, u32 physical) asm("op1f_ext_put") __attribute__((weak));
static int ext_api() { return &op1f_ext_api && &op1f_ext_map && &op1f_ext_quiet && &op1f_ext_put && op1f_ext_api == 1u; }

// What the two routines read (snap_places.s): the shift in frames x 64, and where the firmware keeps the position.
// And the shift in frames, offered to any pack (bar 1 falls where the position plus it is a whole number of bars).
extern "C" {
volatile u32 op1f_temposnap_words[2] OP1F_NAMED("op1f_temposnap_words") = { 0u, 0x11905a18u };
volatile u32 op1f_temposnap_origin OP1F_NAMED("op1f_temposnap_origin") = 0u;
}

// ---------------------------------------------------------------- shared between the frame and the input
enum { UI_NONE, UI_LISTEN, UI_PICK, UI_MESSAGE, UI_WAIT, UI_ASK, UI_MOVE };   // WAIT: the tempo set, the move being worked out
enum { RQ_NONE, RQ_SNAP, RQ_BACK };
enum { K_HEARD, K_HALF, K_TWO_THIRDS, K_THREE_HALVES, K_DOUBLE, K_BARS, K_BACK };

static volatile u32 g_ui;                 // what the popup shows; written by the frame, and by the input at its own steps
static volatile u32 g_req;                // the input's: a snap or a way back asked
static volatile u32 g_cancel;             // the input's: another key while the popup is up (a count)
static volatile i32 g_turn;               // the input's: the blue knob's turns while a tempo shows, 1024 a detent
static volatile u32 g_applied;            // the input's: a tempo was set (1) or given back (2); the frame keeps it and closes
static volatile u32 g_confirm;            // the input's: a confirm that came on another thread than the key thread
static volatile u32 g_move_yes;           // the input's: blue clicks while the move's question shows (a count)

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
    u32 moved;                            // 1: the recording was moved so that bar 1 is on TE's grid (version 2): no shift
} kept = { 0u, -1, 0u, 0u, -1, 0u };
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
// The working memory: the listening's (the detector's memory and its read buffer) and the move's window and output
// chunk share its first 384 KiB (a move starts only after a listening is done, and no listening starts while a move
// or its journal is in hand); the move's journal, jobs, maps, clips and the tape's document follow.
enum : u32 { M_WIN = 0, M_OUT = 2u * CHUNK_BYTES, M_JRN = 3u * CHUNK_BYTES, JRN_ROOM = 128u * 1024u,
             JOBS_MAX = (u32)ALL_WORDS, M_JOBS = M_JRN + JRN_ROOM, M_SUMS = M_JOBS + 4u * JOBS_MAX,
             MAPS_BYTES = ((2u * (u32)ALL_WORDS) + 31u) & ~31u,
             M_OLDMAP = M_SUMS + 4u * JOBS_MAX, M_NEWMAP = M_OLDMAP + MAPS_BYTES, M_CLIPS = M_NEWMAP + MAPS_BYTES,
             M_CLIPREC = M_CLIPS + 20u * CLIP_MAX, M_DOC = M_CLIPREC + 4u * CLIPREC_WORDS * CLIP_MAX, DOC_ROOM = 16u * 1024u,
             M_BYTES = M_DOC + DOC_ROOM };
static_assert(M_BYTES == 658304u, "the memory ask in recipe.json");
static u8* mem() { return (u8*)op1f_memory(&op1f_card_temposnap, 0); }
static SnMem& M() { return *(SnMem*)mem(); }
static i32* read_buf() { return (i32*)(mem() + ((sizeof(SnMem) + 511u) & ~511u)); }
static_assert(((sizeof(SnMem) + 511u) & ~511u) + READ_BYTES <= M_JRN, "the listening's memory stays inside the room it shares with the move's window");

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
        kept.bits = 0; kept.anchor = kept.prev_anchor; kept.prev_bits = 0; kept.prev_mode = 0; kept.prev_anchor = -1; kept.moved = 0;
        g_set_bits = R32(A_TEMPO); g_set_mode = R32(A_SYNC);
        g_applied = 2;
        return;
    }
    const u32 old_bits = R32(A_TEMPO); const i32 old_anchor = kept.anchor;
    set_tempo(c.bits, mode ? mode : 1u, RI(A_TAPE_VERSION) > 0 ? 1u : 0u);
    kept.prev_bits = old_bits; kept.prev_mode = mode; kept.prev_anchor = old_anchor;
    kept.bits = R32(A_TEMPO);                                         // as TE rounded it
    kept.anchor = pick.anchor; kept.moved = 0;                         // the move (if any) comes after the question
    g_set_bits = kept.bits; g_set_mode = R32(A_SYNC);
    g_applied = 1;
}

// ---------------------------------------------------------------- bar 1: the shift the two places add
static u32 o_beat, o_sig, o_moved; static i32 o_anchor = -2;
static void origin_upkeep() {
    const u32 beat = R32(A_BEAT), sig = &op1f_meter_signature ? op1f_meter_signature : 0x404u;
    if (beat == o_beat && sig == o_sig && kept.anchor == o_anchor && kept.moved == o_moved) return;
    o_beat = beat; o_sig = sig; o_anchor = kept.anchor; o_moved = kept.moved;
    u32 shift = 0;
    // An x/8 meter of meter's clicks its eighth notes from the tape's own position: no shift there (README). A moved
    // recording (version 2) has its bar 1 on TE's own grid: no shift either, as stock.
    if (kept.anchor >= 0 && !kept.moved && !meter_in_eighths() && beat >= (4096u << 14) && beat <= (70000u << 14)) {
        const u32 bar = ((beat >> 6) * eighths_a_bar()) >> 1;          // a bar in 1/256 frames (under 2^30)
        const u32 a = (u32)kept.anchor << 8;                           // under 2^32: the tape ends at 15,876,000
        const u32 rem = a - sn_div(a, bar) * bar;
        shift = rem ? ((bar - rem) >> 8) + 1u : 1u;                    // one frame more: the block that reaches bar 1 clicks it
    }
    op1f_temposnap_words[0] = shift << 6;
    op1f_temposnap_origin = shift;
    // said when bar 1 itself changes (a snap, a way back, a tape, meter's kind of meter), not at every step of the tempo
    const u32 state = kept.anchor < 0 ? 0u : kept.moved ? 3u : meter_in_eighths() ? 1u : 2u;
    static u32 said_state = 0xffffffffu; static i32 said_anchor = -2;
    if (state == said_state && kept.anchor == said_anchor) return;
    said_state = state; said_anchor = kept.anchor;
    op1f_log(3, "op1f/temposnap.cpp", 6, "temposnap: bar 1 %s: the metronome's shift is %u frame(s) now (bar 1 at frame %d, a beat %u/16384 frames, meter %u/%u)",
             state == 0u ? "at the tape's start" : state == 1u ? "left at the tape's start (meter is in eighth notes)" : state == 3u ? "on TE's own grid (the recording was moved)" : "moved",
             shift, kept.anchor, beat, sig >> 8, sig & 255u);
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
// {"anchor":N,"bits":N,"moved":N,"prev":N,"prevanchor":N,"prevmode":N,"v":1}, in any order; anchors are the frame + 1
// (0: none). "moved" is version 2's (version 1 reads past a name it does not know, and keeps its shift of bar 1: a frame
// off a line, the same clicks).
static int read_kept(const char* t) {
    u32 got[7] = {0, 0, 0, 0, 0, 0, 0};
    static const char* const names[7] = {"anchor", "bits", "prev", "prevanchor", "prevmode", "v", "moved"};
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
        for (int k = 0; k < 7; ++k) { u32 i = 0; while (i < n && names[k][i] == name[i]) ++i; if (i == n && !names[k][n]) got[k] = v; }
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
    kept.moved = got[6] == 1u && kept.anchor >= 0 ? 1u : 0u;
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
    k += put_str(t + k, ",\"moved\":"); k += put_num(t + k, (i32)kept.moved);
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
    kept.bits = 0; kept.anchor = -1; kept.prev_bits = 0; kept.prev_mode = 0; kept.prev_anchor = -1; kept.moved = 0;
    g_keep_tape = got >= 0 || got == OP1F_NO_FILE;
    if (got < 0) { if (got != OP1F_NO_FILE) op1f_log(2, "op1f/temposnap.cpp", 7, "temposnap: the base does not keep a snap with this tape (answer %d)", got); return; }
    if (!read_kept(g_text)) return;
    const u32 now_bits = R32(A_TEMPO);
    if (kept.bits && sn_tenths_of(now_bits) != sn_tenths_of(kept.bits)) kept.bits = 0;   // the tempo was changed since: bar 1 stays
    op1f_log(3, "op1f/temposnap.cpp", 8, "temposnap: the tape holds a snap: tempo float %08x (%s), bar 1 at frame %d%s, before it %08x",
             kept.bits, !kept.bits ? "changed since" : kept.bits == now_bits ? "as it stands" : "the tape's file kept a tenth: to be put back", kept.anchor,
             kept.moved ? " (moved onto TE's grid)" : "", kept.prev_bits);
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

// ---------------------------------------------------------------- the move onto TE's grid (version 2): TE's main loop
// Speedlock's write path with a speed of 1 and an offset (speedlock.cpp of the speedlock pack says each step's why).
// Everything here runs on TE's main loop (main_task), from the third place, except where a function says otherwise.
enum { MS_IDLE, MS_RENDER, MS_RENDERED, MS_DONE, MS_REFUSED, MS_CANCELLED, MS_FAILED };
enum { MQ_NONE, MQ_PLAN, MQ_SWITCH, MQ_RECOVER };
enum { MR_OK, MR_PLAYING, MR_DISK, MR_NO_TAPE, MR_BUSY, MR_FULL, MR_EXT, MR_NO_ROOM, MR_UNKNOWN, MR_CHANGED, MR_IO, MR_JOURNAL,
       MR_MEMORY, MR_COUNT };
static volatile i32 g_ms, g_mq, g_mcode, g_mcancel, g_disk_now, g_popup_now;   // g_ms: the main loop's; g_mq: the frame's
static volatile u32 g_mdone, g_mtotal, g_passes, g_lock_misses, g_moves_made, g_follows, g_ext_put_fails;
static volatile i32 g_switch_cur = -1, g_tag;
// the frame's request (read by the plan): the shift, the tempo and beat it was worked out for, bar 1 before and after
static volatile i32 g_rq_shift, g_rq_anchor, g_rq_prev;
static volatile u32 g_rq_tempo, g_rq_beat;

struct ClipMove { u16 id, track; i32 start, stop, nstart, nstop; };
static_assert(sizeof(ClipMove) == 20, "a clip's move is five words");
struct Plan {
    i32 tape, handle, cur, count, ext, shift, nclips;
    u32 jobs, free_before, tempo;
    i32 loop_on, loop_in, loop_out, new_in, new_out;
    i32 anchor_old, anchor_new, prev_old, prev_new;
};
static Plan g_plan;
#define g_old_map ((u16*)(mem() + M_OLDMAP))
#define g_new_map ((u16*)(mem() + M_NEWMAP))
#define g_clips ((ClipMove*)(mem() + M_CLIPS))
static u32* jobs() { return (u32*)(mem() + M_JOBS); }               // job: track << 29 | chunk << 16 | block
static u32* sums() { return (u32*)(mem() + M_SUMS); }
static u16* live_map(i32 cur) { return (u16*)(A_RECORDS + (u32)cur * REC_BYTES); }
static u8* live_clips(i32 cur) { return (u8*)(A_RECORDS + (u32)cur * REC_BYTES + REC_CLIPS); }
static u32 chunk_sum(const u32* w) { u32 s = 0; for (u32 i = 0; i < CHUNK_BYTES / 4; ++i) s = ((s << 1) | (s >> 31)) + w[i]; return s; }
static void words_copy(void* d, const void* s, u32 bytes) { u32* a = (u32*)d; const u32* b = (const u32*)s; for (u32 i = 0; i < bytes / 4; ++i) a[i] = b[i]; }
static int lock_take() { return TE_SEM_TAKE(R32(A_TAPE_LOCK), 50u) != 0; }
static void lock_give() { TE_SEM_GIVE(A_TAPE_LOCK); }
static inline u32 cycles_now() { u32 c; __asm__ volatile ("%0 = CYCLES;" : "=d"(c)); return c; }
static int clips_5_8(i32 cur) {
    const u8* t = live_clips(cur); int n = 0;
    for (int r = 0; r < CLIP_MAX; ++r) if (has_clip(t, r) && clip_word(t, r, 0) >= 4) ++n;
    return n;
}
static int quick_conditions() {
    if (g_disk_now) return MR_DISK;
    if (TE_TAPE_INDEX() < 0 || TE_TAPE_HANDLE() < 0) return MR_NO_TAPE;
    if (!stopped()) return MR_PLAYING;
    return MR_OK;
}

// The live record's state: every map (tracks 5-8 when 8 tracks shows them) and every clip (track, start, stop).
static u32 fingerprint(i32 cur) {
    const u32* m = (const u32*)live_map(cur);
    u32 h = 0x811c9dc5u;
    for (int i = 0; i < MAP_WORDS / 2; ++i) h = vl_fp_mix(h, m[i]);
    if (ext_api()) for (int t = 0; t < 4; ++t) {
        const u16* e = op1f_ext_map(cur, t);
        if (e) for (int c = 0; c < TRACK_WORDS; ++c) h = vl_fp_mix(h, e[c]);
    }
    const u8* t = live_clips(cur);
    for (int r = 0; r < CLIP_MAX; ++r) if (has_clip(t, r)) {
        h = vl_fp_mix(h, (u32)r | ((u32)clip_word(t, r, 0) << 16));
        h = vl_fp_mix(h, (u32)clip_word(t, r, 0x14)); h = vl_fp_mix(h, (u32)clip_word(t, r, 0x18));
    }
    return h ? h : 1u;
}

// The moves of this tape that TE's undo history may still hold, so that TE's undo and redo of each is followed: the
// loop put back or moved again, and bar 1 told to the frame (speedlock's follow, vl_look in speedlock_core.h).
enum { MOVES = 8 };
struct MoveRec { i32 tag, tape, in, out, nin, nout, anchor_old, anchor_new, prev_old, prev_new, shift; };
static MoveRec g_moves[MOVES];
static VlLockSide g_sides[MOVES];
static int g_nmoves, g_applied_p, g_follow_tape = -1;
static volatile u32 g_follow_seq, g_follow_info;     // the main loop's: a follow done (slot << 1 | side)
static u32 g_fp_before;

static void loop_set(i32 in, i32 out) {                 // TE's loop setters, as speedlock and fit set them
    if (in < 0 || out < 0) return;
    const u8 eng = R8(A_LOOP_ENGAGED);
    R8(A_LOOP_ENGAGED) = 0;
    if (in < RI(A_LOOP_IN)) { TE_LOOP_IN(in); TE_LOOP_OUT(out); } else { TE_LOOP_OUT(out); TE_LOOP_IN(in); }
    R8(A_LOOP_ENGAGED) = eng;
    TE_MODEL_CHANGED(TE_TAPE_MODEL());
}
// A move's side put: the loop, only where it still stands as the other side left it (the player may have moved it).
static void settings(const MoveRec& m, int moved) {
    const i32 in = RI(A_LOOP_IN), out = RI(A_LOOP_OUT);
    if (m.nin == m.in && m.nout == m.out) return;       // no loop was moved
    if (moved && in == m.in && out == m.out) loop_set(m.nin, m.nout);
    else if (!moved && in == m.nin && out == m.nout) loop_set(m.in, m.out);
}
static void follow_look(int put) {
    const i32 tape = TE_TAPE_INDEX(), cur = RI(A_SNAP), count = RI(A_SNAPS);
    if (tape != g_follow_tape) { g_nmoves = 0; g_applied_p = 0; g_follow_tape = tape; }   // a load empties TE's history
    if (!g_nmoves || tape < 0 || (u32)cur > 7u || count < 1 || count > 8 || cur >= count) return;
    if (put && (g_disk_now || R8(A_MODE) == 1 || RI(A_REC_STATE) != 0 || R8(A_RECORDING) != 0)) return;
    i32 rec[MOVES];
    for (int k = 0; k < g_nmoves; ++k) {
        rec[k] = -1;
        const i32 tag = g_moves[g_sides[k].id].tag;
        for (i32 r = 0; r < count; ++r) if (*(const i32*)(A_RECORDS + (u32)r * REC_BYTES + REC_TAG) == tag) { rec[k] = r; break; }
    }
    int which = 0, n = g_nmoves;
    const vi32 pick = vl_look(g_sides, &n, fingerprint(cur), rec, cur, count, &g_applied_p, &which);
    g_nmoves = n;
    if (!put || pick < 0) return;
    settings(g_moves[pick], which);
    ++g_follows; g_follow_info = ((u32)pick << 1) | (u32)which; g_follow_seq = g_follow_seq + 1;
}
static void move_add(i32 cur) {
    if (g_nmoves == MOVES) {
        for (int k = 1; k < MOVES; ++k) g_sides[k - 1] = g_sides[k];
        g_nmoves = MOVES - 1; if (g_applied_p > 0) --g_applied_p;
    }
    int slot = 0;
    for (; slot < MOVES; ++slot) { int used = 0; for (int k = 0; k < g_nmoves; ++k) if (g_sides[k].id == slot) used = 1; if (!used) break; }
    const Plan& p = g_plan; MoveRec& m = g_moves[slot];
    m.tag = g_tag; m.tape = p.tape; m.in = p.loop_in; m.out = p.loop_out; m.nin = p.new_in; m.nout = p.new_out;
    m.anchor_old = p.anchor_old; m.anchor_new = p.anchor_new; m.prev_old = p.prev_old; m.prev_new = p.prev_new; m.shift = p.shift;
    VlLockSide& s = g_sides[g_nmoves];
    s.fp_before = g_fp_before; s.fp_after = fingerprint(cur); s.side = 1; s.dead = 0; s.rec_last = cur; s.count_last = RI(A_SNAPS); s.id = slot;
    if (s.fp_after == s.fp_before) s.fp_before = s.fp_after = 0;
    g_nmoves = g_nmoves + 1;
    g_follow_tape = p.tape;
    follow_look(0);
    int n = 0; for (int k = 0; k < g_nmoves; ++k) n += g_sides[k].side ? 1 : 0;
    g_applied_p = n;
}

static void give_back() {                               // the reserved chunks, free again
    if (TE_TAPE_INDEX() != g_plan.tape || TE_TAPE_HANDLE() != g_plan.handle) return;
    u32* j = jobs();
    for (u32 i = 0; i < g_plan.jobs; ++i) R8(A_REFS + (j[i] & 0xffffu)) = 0;
    g_plan.jobs = 0;
}

// The plan, under TE's tape lock: every condition, every clip's new place, the loop's, the chunks to write; one FREE
// chunk reserved for each (its reference byte given the live record's bit, so TE's allocator passes it by).
static int plan() {
    Plan& p = g_plan;
    p.jobs = 0;
    if (!mem()) return MR_MEMORY;
    int code = quick_conditions(); if (code) return code;
    if (TE_EDIT_BUSY() || R32(A_CLIP_STATE) != 0 || !slots_quiet()) return MR_BUSY;
    p.tape = TE_TAPE_INDEX(); p.handle = TE_TAPE_HANDLE();
    if ((u32)p.tape > 7u || !R8(A_PARTS + 20u * (u32)p.tape + 0x10u)) return MR_UNKNOWN;
    p.cur = RI(A_SNAP); p.count = RI(A_SNAPS);
    if ((u32)p.cur > 7u || p.count < p.cur + 1 || p.count > 8) return MR_UNKNOWN;
    if ((u32)TE_CLIPS() != (u32)live_clips(p.cur) || R32(A_CLIP_PTR) != (u32)live_clips(p.cur)) return MR_UNKNOWN;
    if (R32(A_TEMPO) != g_rq_tempo || R32(A_BEAT) != g_rq_beat) return MR_CHANGED;   // the tempo the move was worked out for
    p.tempo = g_rq_tempo;
    p.ext = ext_api();
    if (!p.ext && clips_5_8(p.cur)) return MR_EXT;
    if (p.ext && !op1f_ext_quiet()) return MR_BUSY;
    p.shift = g_rq_shift;
    if (!p.shift || p.shift > 300000 || p.shift < -300000) return MR_UNKNOWN;   // less than a bar at 40 BPM (264,600)
    p.anchor_old = g_rq_anchor; p.anchor_new = mv_point(g_rq_anchor, p.shift);
    p.prev_old = g_rq_prev; p.prev_new = mv_point(g_rq_prev, p.shift);
    // the clips: their new places, inside the tape (the frame chose the move so; this says it again under the lock)
    const u8* t = live_clips(p.cur);
    p.nclips = 0;
    for (int r = 0; r < CLIP_MAX; ++r) {
        if (!has_clip(t, r)) continue;
        const i32 tr = clip_word(t, r, 0), st = clip_word(t, r, 0x14), sp = clip_word(t, r, 0x18);
        if (tr >= 4 && !p.ext) return MR_EXT;
        if (tr < 0 || tr > 7 || st < 0 || sp <= st || sp > TAPE_END) return MR_UNKNOWN;
        if (st + p.shift < 0 || sp + p.shift > TAPE_END) return MR_NO_ROOM;
        { const i32* rec = (const i32*)(t + r * CLIP_SIZE); i32* keep = (i32*)(mem() + M_CLIPREC) + p.nclips * CLIPREC_WORDS;
          for (u32 w = 0; w < CLIPREC_WORDS; ++w) keep[w] = rec[w]; }   // the whole record (8 tracks' loader may take one out)
        ClipMove& m = g_clips[p.nclips++];
        m.id = (u16)r; m.track = (u16)tr; m.start = st; m.stop = sp; m.nstart = st + p.shift; m.nstop = sp + p.shift;
    }
    if (!p.nclips) return MR_UNKNOWN;
    p.loop_on = R8(A_LOOP_SET) ? 1 : 0; p.loop_in = RI(A_LOOP_IN); p.loop_out = RI(A_LOOP_OUT);
    if (p.loop_on && (p.loop_in + p.shift < 0 || p.loop_out + p.shift > TAPE_END)) return MR_NO_ROOM;
    // the loop's points move with the recording when there is a loop (on or off); none (in >= out): left as they are
    const int has_loop = p.loop_out > p.loop_in && p.loop_in >= 0;
    p.new_in = has_loop ? mv_point(p.loop_in, p.shift) : p.loop_in; p.new_out = has_loop ? mv_point(p.loop_out, p.shift) : p.loop_out;
    // the maps: TE's four, then tracks 5-8 (8 tracks' through its API, or none)
    const u16* map = live_map(p.cur);
    for (int i = 0; i < MAP_WORDS; ++i) g_old_map[i] = map[i];
    for (int tr = 0; tr < 4; ++tr) {
        const u16* e = p.ext ? op1f_ext_map(p.cur, tr) : 0;
        if (p.ext && !e) return MR_UNKNOWN;
        for (int c = 0; c < TRACK_WORDS; ++c) g_old_map[MAP_WORDS + tr * TRACK_WORDS + c] = e ? e[c] : (u16)NO_BLOCK;
    }
    for (int i = 0; i < ALL_WORDS; ++i) g_new_map[i] = (u16)NO_BLOCK;
    // the jobs: every output chunk one of whose two sources holds a block
    u32* j = jobs(); u32 n = 0;
    for (int tr = 0; tr < (p.ext ? 8 : 4); ++tr) {
        const u16* m = g_old_map + tr * TRACK_WORDS;
        for (int c = 0; c < TRACK_WORDS; ++c) {
            if (!mv_needed(m, c, p.shift)) continue;
            if (n >= JOBS_MAX) return MR_UNKNOWN;
            j[n++] = ((u32)tr << 29) | ((u32)c << 16);
        }
    }
    if (!n) return MR_UNKNOWN;
    p.free_before = (u32)TE_COUNT_FREE();
    if (p.free_before < n + (u32)MARGIN) return MR_FULL;
    u32 b = 0;
    for (u32 i = 0; i < n; ++i) {
        while (b < (u32)POOL && R8(A_REFS + b) != 0) ++b;
        if (b >= (u32)POOL) { for (u32 k = 0; k < i; ++k) R8(A_REFS + (j[k] & 0xffffu)) = 0; return MR_FULL; }
        R8(A_REFS + b) = (u8)(1u << p.cur);
        j[i] |= b; ++b;
    }
    p.jobs = n;
    for (u32 i = 0; i < n; ++i) g_new_map[(j[i] >> 29) * TRACK_WORDS + ((j[i] >> 16) & 0x3ffu)] = (u16)(j[i] & 0xffffu);
    return MR_OK;
}

// The window: the two source chunks of a job, in two slots by the chunk's lowest bit, so a slide costs one read.
static i32 g_slot_c[2] = {-9999, -9999}, g_slot_tr = -1;
static int window_step(int tr, int a) {                 // 1 both there, 0 one more read (or silence) made, -1 a read failed
    if (tr != g_slot_tr) { g_slot_c[0] = g_slot_c[1] = -9999; g_slot_tr = tr; }
    for (int k = 0; k < 2; ++k) {
        const int c = a + k, sl = c & 1;
        if (g_slot_c[sl] == c) continue;
        u8* at = mem() + M_WIN + (u32)sl * CHUNK_BYTES;
        const u16* m = g_old_map + tr * TRACK_WORDS;
        if (c >= 0 && c < TRACK_WORDS && m[c] != (u16)NO_BLOCK) {
            if (TE_PART_READ4(g_plan.handle, (u32)m[c] << 17, CHUNK_BYTES, at) < 0) { g_slot_c[sl] = -9999; return -1; }
        }                                               // no block or outside the tape: mv_render does not read it
        g_slot_c[sl] = c;
        return 0;
    }
    return 1;
}
// One step of job g_job_next: a source chunk read, or the output made and its first half written (64 KiB, as speedlock
// writes), or its second half written. 1 the job is done, 0 more of it, -1 a read or a write failed.
static u32 g_job_next, g_phase;
static int render_step() {
    const u32 jb = jobs()[g_job_next];
    const int tr = (int)(jb >> 29), c = (int)((jb >> 16) & 0x3ffu); const u32 block = jb & 0xffffu;
    i32* out = (i32*)(mem() + M_OUT);
    if (g_phase == 0) {
        int a, off; mv_source(c, g_plan.shift, &a, &off);
        const int w = window_step(tr, a);
        if (w <= 0) return w;
        mv_render(out, (const i32*)(mem() + M_WIN + (u32)(a & 1) * CHUNK_BYTES), (const i32*)(mem() + M_WIN + (u32)((a + 1) & 1) * CHUNK_BYTES), c, g_plan.shift);
        g_phase = 1;
    }
    if (R8(A_REFS + block) != (u8)(1u << (u32)g_plan.cur)) return -1;   // still ours alone, right before the write
    const u32 half = g_phase - 1u;
    if (TE_PART_WRITE(g_plan.handle, (block << 17) + half * (CHUNK_BYTES / 2u), CHUNK_BYTES / 2u, (u8*)out + half * (CHUNK_BYTES / 2u)) < 0) return -1;
    if (!half) { g_phase = 2; return 0; }
    sums()[g_job_next] = chunk_sum((const u32*)out);
    g_phase = 0;
    return 1;
}

static int unchanged() {
    const int q = quick_conditions(); if (q) return q;
    if (TE_TAPE_INDEX() != g_plan.tape || TE_TAPE_HANDLE() != g_plan.handle) return MR_CHANGED;
    if (RI(A_SNAP) != g_plan.cur || RI(A_SNAPS) != g_plan.count) return MR_CHANGED;
    if (R32(A_TEMPO) != g_plan.tempo) return MR_CHANGED;
    if (TE_EDIT_BUSY() || R32(A_CLIP_STATE) != 0) return MR_BUSY;
    return MR_OK;
}
// The switch, in one pass under TE's tape lock: every map and clip still as the plan read them, then TE's snapshot (its
// undo point), the new blocks through TE's setter (8 tracks' for tracks 5-8), every clip moved and TE's relink, the
// map file saved by TE's own flush.
static int switch_now() {
    Plan& p = g_plan;
    int code = unchanged(); if (code) return code;
    if (!slots_quiet()) return MR_BUSY;
    const u16* map = live_map(p.cur);
    for (int i = 0; i < MAP_WORDS; ++i) if (map[i] != g_old_map[i]) return MR_CHANGED;
    if (p.ext) {
        if (!ext_api() || !op1f_ext_quiet()) return MR_BUSY;
        for (int tr = 0; tr < 4; ++tr) {
            const u16* e = op1f_ext_map(p.cur, tr);
            if (!e) return MR_UNKNOWN;
            for (int c = 0; c < TRACK_WORDS; ++c) if (e[c] != g_old_map[MAP_WORDS + tr * TRACK_WORDS + c]) return MR_CHANGED;
        }
    } else if (clips_5_8(p.cur)) return MR_EXT;
    const u8* t = live_clips(p.cur);
    int n = 0;
    for (int r = 0; r < CLIP_MAX; ++r) if (has_clip(t, r)) {
        if (n >= p.nclips || g_clips[n].id != r || clip_word(t, r, 0x14) != g_clips[n].start || clip_word(t, r, 0x18) != g_clips[n].stop) return MR_CHANGED;
        ++n;
    }
    if (n != p.nclips) return MR_CHANGED;
    u32* j = jobs();
    for (u32 i = 0; i < p.jobs; ++i) if (R8(A_REFS + (j[i] & 0xffffu)) != (u8)(1u << p.cur)) return MR_CHANGED;
    TE_PART_SYNC();                                     // the journal and the chunks on the flash before TE's map file
    TE_SNAPSHOT(0, g_tag);
    const i32 cur = RI(A_SNAP);
    if ((u32)cur > 7u || *(const i32*)(A_RECORDS + (u32)cur * REC_BYTES + REC_TAG) != g_tag) return MR_UNKNOWN;
    for (u32 i = 0; i < p.jobs; ++i) R8(A_REFS + (j[i] & 0xffffu)) = (u8)(1u << cur);
    const u16* m = live_map(cur);
    for (int tr = 0; tr < 4; ++tr)
        for (int c = 0; c < TRACK_WORDS; ++c) { const int i = tr * TRACK_WORDS + c; if (m[i] != g_new_map[i]) TE_MAP_SET(tr, c, g_new_map[i]); }
    g_ext_put_fails = 0;
    if (p.ext) for (int tr = 0; tr < 4; ++tr) {
        const u16* e = op1f_ext_map(cur, tr);
        for (int c = 0; c < TRACK_WORDS; ++c) {
            const u16 want = g_new_map[MAP_WORDS + tr * TRACK_WORDS + c];
            if (!e || e[c] != want) if (op1f_ext_put(tr, c, want) != 0) ++g_ext_put_fails;
        }
    }
    u8* tl = live_clips(cur);
    for (int k = 0; k < p.nclips; ++k) {
        *(i32*)(tl + g_clips[k].id * CLIP_SIZE + 0x14) = g_clips[k].nstart;
        *(i32*)(tl + g_clips[k].id * CLIP_SIZE + 0x18) = g_clips[k].nstop;
    }
    TE_RELINK(TE_CLIPS());
    TE_MAP_DIRTY();
    TE_MAP_FLUSH();
    g_switch_cur = cur;
    return MR_OK;
}

// ---------------------------------------------------------------- the journal: what the tape must become
// Words: magic, bytes, target (1 moved, 0 as before), tape, shift, loop in, out, new in, new out, clips, jobs, the sum
// of what follows, tracks 5-8 too, bar 1 before and after, the bar 1 before that (and moved), the loop on, the tempo,
// 0; then the old and the new maps (eight tracks, u16 each), the clips (ClipMove), their whole records, the jobs'
// blocks and their chunks' sums (pairs of words).
enum : u32 { J_MAGIC = 0x324a5354u };       // "TSJ2"
enum { J_HEAD = 20 };
static_assert(J_HEAD * 4 + 4 * ALL_WORDS + CLIP_MAX * (20 + 4 * CLIPREC_WORDS) + 8 * JOBS_MAX <= JRN_ROOM, "the journal's room");
static u32 jr_sum(const u32* w, u32 words) { u32 s = 0x5317u; for (u32 i = 0; i < words; ++i) s = ((s << 5) | (s >> 27)) ^ w[i]; return s; }
static u32 journal_make(int target) {
    u32* w = (u32*)(mem() + M_JRN); const Plan& p = g_plan;
    w[0] = J_MAGIC; w[2] = (u32)target; w[3] = (u32)p.tape; w[4] = (u32)p.shift; w[5] = (u32)p.loop_in; w[6] = (u32)p.loop_out;
    w[7] = (u32)p.new_in; w[8] = (u32)p.new_out; w[9] = (u32)p.nclips; w[10] = p.jobs; w[12] = (u32)p.ext;
    w[13] = (u32)p.anchor_old; w[14] = (u32)p.anchor_new; w[15] = (u32)p.prev_old; w[16] = (u32)p.prev_new; w[17] = (u32)p.loop_on;
    w[18] = p.tempo; w[19] = 0;
    u8* b = (u8*)(w + J_HEAD);
    words_copy(b, g_old_map, 2u * ALL_WORDS); b += 2u * ALL_WORDS;
    words_copy(b, g_new_map, 2u * ALL_WORDS); b += 2u * ALL_WORDS;
    words_copy(b, g_clips, (u32)p.nclips * sizeof(ClipMove)); b += (u32)p.nclips * sizeof(ClipMove);
    words_copy(b, mem() + M_CLIPREC, (u32)p.nclips * 4u * CLIPREC_WORDS); b += (u32)p.nclips * 4u * CLIPREC_WORDS;
    u32* q = (u32*)b;
    for (u32 i = 0; i < p.jobs; ++i) { q[2 * i] = jobs()[i]; q[2 * i + 1] = sums()[i]; }
    b += 8u * p.jobs;
    const u32 bytes = (u32)(b - (u8*)w);
    w[1] = bytes; w[11] = jr_sum(w + J_HEAD, (bytes / 4u) - J_HEAD);
    return bytes;
}
static i32 g_rec_target;
static int journal_take(const u32* w, u32 bytes) {
    if (bytes < J_HEAD * 4u || (bytes & 3u) || w[0] != J_MAGIC || w[1] != bytes || w[11] != jr_sum(w + J_HEAD, bytes / 4u - J_HEAD)) return 0;
    Plan& p = g_plan;
    g_rec_target = (i32)w[2]; p.tape = (i32)w[3]; p.shift = (i32)w[4]; p.loop_in = (i32)w[5]; p.loop_out = (i32)w[6];
    p.new_in = (i32)w[7]; p.new_out = (i32)w[8]; p.nclips = (i32)w[9]; p.jobs = w[10]; p.ext = (i32)w[12];
    p.anchor_old = (i32)w[13]; p.anchor_new = (i32)w[14]; p.prev_old = (i32)w[15]; p.prev_new = (i32)w[16]; p.loop_on = (i32)w[17];
    p.tempo = w[18];
    if (p.nclips < 0 || p.nclips > CLIP_MAX || p.jobs > JOBS_MAX || (u32)p.ext > 1u || (u32)p.tape > 7u ||
        bytes != J_HEAD * 4u + 4u * ALL_WORDS + (u32)p.nclips * (20u + 4u * CLIPREC_WORDS) + 8u * p.jobs) return 0;
    const u8* b = (const u8*)(w + J_HEAD);
    words_copy(g_old_map, b, 2u * ALL_WORDS); b += 2u * ALL_WORDS;
    words_copy(g_new_map, b, 2u * ALL_WORDS); b += 2u * ALL_WORDS;
    words_copy(g_clips, b, (u32)p.nclips * sizeof(ClipMove)); b += (u32)p.nclips * sizeof(ClipMove);
    words_copy(mem() + M_CLIPREC, b, (u32)p.nclips * 4u * CLIPREC_WORDS); b += (u32)p.nclips * 4u * CLIPREC_WORDS;
    const u32* q = (const u32*)b;
    for (u32 i = 0; i < p.jobs; ++i) { jobs()[i] = q[2 * i]; sums()[i] = q[2 * i + 1]; }
    return 1;
}

// A start's journal: the tape made what the journal's target says, if its files hold one side or the other (speedlock's
// recovery: TE's file and 8 tracks' may each hold either side after a cut; a clip of tracks 5-8 8 tracks' loader took
// out is put back whole). 0: again later (the tape lock busy); 1: g_rec_result says what came of it.
static volatile i32 g_rec_result, g_rec_items, g_rec_side;
static int recover_step() {
    Plan& p = g_plan;
    g_rec_items = 0;
    if (TE_TAPE_INDEX() != p.tape || R8(A_MODE) == 1 || RI(A_REC_STATE) != 0 || R8(A_RECORDING) != 0) { g_rec_result = -2; return 1; }
    if (!lock_take()) { ++g_lock_misses; return 0; }
    const i32 cur = RI(A_SNAP);
    const u16* map = live_map(cur);
    int is_old = 1, is_new = 1, x_old = 1, x_new = 1, x_empty = 1, j_ext_any = 0;
    for (int i = 0; i < MAP_WORDS; ++i) { if (map[i] != g_old_map[i]) is_old = 0; if (map[i] != g_new_map[i]) is_new = 0; }
    const u16* xm[4] = {0, 0, 0, 0};
    if (p.ext) {
        if (!ext_api()) { lock_give(); g_rec_result = -3; return 1; }
        if (!op1f_ext_quiet()) { lock_give(); g_rec_result = -2; return 1; }
        for (int tr = 0; tr < 4; ++tr) {
            xm[tr] = op1f_ext_map(cur, tr);
            if (!xm[tr]) { lock_give(); g_rec_result = -3; return 1; }
            for (int c = 0; c < TRACK_WORDS; ++c) {
                const int i = MAP_WORDS + tr * TRACK_WORDS + c;
                if (xm[tr][c] != g_old_map[i]) x_old = 0;
                if (xm[tr][c] != (u16)NO_BLOCK) x_empty = 0;
                if (g_old_map[i] != (u16)NO_BLOCK || g_new_map[i] != (u16)NO_BLOCK) j_ext_any = 1;
                if (xm[tr][c] != g_new_map[i]) x_new = 0;
            }
        }
    }
    const u8* t = live_clips(cur);
    int c_old = 1, c_new = 1, c_bad = 0, missing = 0;
    for (int k = 0; k < p.nclips; ++k) {
        const int r = g_clips[k].id;
        if (!has_clip(t, r)) { if (g_clips[k].track >= 4) ++missing; else c_bad = 1; continue; }
        if (clip_word(t, r, 0) != (i32)g_clips[k].track) { c_bad = 1; continue; }
        const i32 st = clip_word(t, r, 0x14), sp = clip_word(t, r, 0x18);
        const int o = st == g_clips[k].start && sp == g_clips[k].stop, n = st == g_clips[k].nstart && sp == g_clips[k].nstop;
        if (!o) c_old = 0;
        if (!n) c_new = 0;
        if (!o && !n) c_bad = 1;
    }
    if (missing && (u32)TE_CLIPS() != (u32)t) c_bad = 1;
    const int want = g_rec_target;
    const int x_lost = p.ext && !x_old && !x_new && x_empty && j_ext_any;
    if ((!is_old && !is_new) || (!x_old && !x_new && !x_lost) || c_bad) { lock_give(); g_rec_result = -1; return 1; }
    // never began: every map and clip still the old ones (a journal finishes a switch, it never starts one)
    if (vl_never_began(want, is_old, is_new, x_old, x_new, c_old, c_new, missing, 1)) { lock_give(); g_rec_side = 0; g_rec_result = 3; return 1; }
    if (missing) { c_old = 0; c_new = 0; }
    int mended = 0;
    const u16* to = want ? g_new_map : g_old_map;
    const int fix_te = want ? !is_new : !is_old, fix_x = p.ext && (x_lost || (want ? !x_new : !x_old));
    if (fix_te || fix_x) {
        for (int i = 0; i < MAP_WORDS && fix_te; ++i) if (to[i] != (u16)NO_BLOCK && map[i] != to[i] && R8(A_REFS + to[i]) != 0) { lock_give(); g_rec_result = -1; return 1; }
        for (int tr = 0; tr < 4 && fix_x; ++tr) for (int c = 0; c < TRACK_WORDS; ++c) {
            const u16 v = to[MAP_WORDS + tr * TRACK_WORDS + c];
            if (v != (u16)NO_BLOCK && xm[tr][c] != v && R8(A_REFS + v) != 0) { lock_give(); g_rec_result = -1; return 1; }
        }
        if (want) {
            u8* buf = mem() + M_OUT;
            for (u32 i = 0; i < p.jobs; i += (p.jobs > 16u ? p.jobs / 16u : 1u)) {
                if (TE_PART_READ4(TE_TAPE_HANDLE(), (jobs()[i] & 0xffffu) << 17, CHUNK_BYTES, buf) < 0 || chunk_sum((const u32*)buf) != sums()[i]) { lock_give(); g_rec_result = -1; return 1; }
            }
        }
        if (fix_te) for (int tr = 0; tr < 4; ++tr) for (int c = 0; c < TRACK_WORDS; ++c) {
            const int i = tr * TRACK_WORDS + c;
            if (map[i] != to[i]) TE_MAP_SET(tr, c, to[i]);
        }
        if (fix_x) for (int tr = 0; tr < 4; ++tr) for (int c = 0; c < TRACK_WORDS; ++c) {
            const u16 v = to[MAP_WORDS + tr * TRACK_WORDS + c];
            if (xm[tr][c] != v && op1f_ext_put(tr, c, v) != 0) ++g_ext_put_fails;
        }
        TE_MAP_DIRTY(); TE_MAP_FLUSH(); ++mended;
    }
    if (want ? !c_new : !c_old) {
        u8* tl = live_clips(cur);
        const i32* recs = (const i32*)(mem() + M_CLIPREC);
        for (int k = 0; k < p.nclips; ++k) {
            const i32 st = want ? g_clips[k].nstart : g_clips[k].start, sp = want ? g_clips[k].nstop : g_clips[k].stop;
            if (!has_clip(tl, g_clips[k].id)) {
                i32 rec[CLIPREC_WORDS];
                for (u32 w = 0; w < CLIPREC_WORDS; ++w) rec[w] = recs[(u32)k * CLIPREC_WORDS + w];
                rec[5] = st; rec[6] = sp;
                TE_CLIP_SET(TE_CLIPS(), g_clips[k].id, rec, 0);
                continue;
            }
            *(i32*)(tl + g_clips[k].id * CLIP_SIZE + 0x14) = st;
            *(i32*)(tl + g_clips[k].id * CLIP_SIZE + 0x18) = sp;
        }
        TE_RELINK(TE_CLIPS()); ++mended;
    }
    lock_give();
    if (mended) {
        TE_INVALIDATE(0, TAPE_END);
        MoveRec m; m.in = p.loop_in; m.out = p.loop_out; m.nin = p.new_in; m.nout = p.new_out;
        settings(m, want);
    }
    g_rec_side = want;
    g_rec_items = mended;
    g_rec_result = mended ? 2 : 1;
    return 1;
}

// ---------------------------------------------------------------- the service: one step a pass of TE's main loop
enum : u32 { STEP_BUDGET = 10000000u };                // cycles of copying a pass at most (about 25 ms at 400 MHz)
static volatile u32 g_step_most, g_render_passes, g_move_began_ms;
static void fail_to(int st, int code) { g_mcode = code; g_ms = st; }
static void service_step() {
    ++g_passes;
    const i32 rq = g_mq;
    if (rq == MQ_PLAN && g_ms == MS_IDLE) {
        follow_look(1);                                 // the loop as TE's history has it, first
        if (!lock_take()) { ++g_lock_misses; return; }
        const int code = plan();
        g_fp_before = code ? 0 : fingerprint(g_plan.cur);
        lock_give();
        if (code) { g_mq = MQ_NONE; fail_to(MS_REFUSED, code); return; }
        g_mdone = 0; g_mtotal = g_plan.jobs; g_job_next = 0; g_phase = 0; g_slot_tr = -1; g_render_passes = 0;
        g_ms = MS_RENDER; g_mq = MQ_NONE;
        return;
    }
    if (g_ms == MS_RENDER) {
        int code = g_mcancel ? MR_CHANGED : unchanged();
        if (g_popup_now) code = MR_CHANGED;
        if (code) {
            if (!lock_take()) { ++g_lock_misses; return; }
            give_back(); lock_give();
            fail_to(g_mcancel ? MS_CANCELLED : MS_REFUSED, code);
            return;
        }
        ++g_render_passes;
        const u32 c0 = cycles_now();
        while (g_job_next < g_plan.jobs) {
            const int r = render_step();
            if (r < 0) {
                if (!lock_take()) { ++g_lock_misses; return; }
                give_back(); lock_give(); fail_to(MS_FAILED, MR_IO); return;
            }
            if (r > 0) { ++g_job_next; g_mdone = g_job_next; }
            if (cycles_now() - c0 > STEP_BUDGET) break;
        }
        const u32 d = cycles_now() - c0; if (d > g_step_most) g_step_most = d;
        if (g_job_next >= g_plan.jobs) { TE_PART_SYNC(); g_ms = MS_RENDERED; }
        return;
    }
    if (g_ms == MS_RENDERED && (g_mcancel || g_popup_now)) {
        if (!lock_take()) { ++g_lock_misses; return; }
        give_back(); lock_give(); fail_to(MS_CANCELLED, MR_CHANGED); g_mq = MQ_NONE; return;
    }
    if (rq == MQ_SWITCH && g_ms != MS_RENDERED) { g_mq = MQ_NONE; return; }   // a request for a state that moved on
    if (rq == MQ_SWITCH && g_ms == MS_RENDERED) {       // the request stays until the state moves (speedlock 2's order)
        if (!lock_take()) { ++g_lock_misses; return; }
        const int code = switch_now();
        if (code) { give_back(); lock_give(); fail_to(MS_REFUSED, code); g_mq = MQ_NONE; return; }
        const i32 cur = RI(A_SNAP);
        lock_give();
        TE_INVALIDATE(0, TAPE_END);
        if (g_plan.new_in != g_plan.loop_in || g_plan.new_out != g_plan.loop_out) loop_set(g_plan.new_in, g_plan.new_out);
        move_add(cur);
        ++g_moves_made;
        g_ms = MS_DONE; g_mq = MQ_NONE;
        return;
    }
    if (rq == MQ_NONE && g_ms != MS_RENDER && g_ms != MS_RENDERED && g_nmoves) follow_look(1);
    if (rq == MQ_RECOVER) { if (recover_step()) g_mq = MQ_NONE; return; }
}
// The third place (snap_places.s, op1f_temposnap_loop): one step, then the routine makes TE's load itself.
extern "C" void temposnap_service() OP1F_NAMED("temposnap_service");
extern "C" void temposnap_service() { service_step(); }

// ---------------------------------------------------------------- the frame
static u32 g_frames, g_said, g_turn_seen;
static void fail(int code, u32 ms) {
    op1f_log(3, "op1f/temposnap.cpp", 3, "temposnap: nothing set: %s (tape %d, track %d, %s, %d frames from %d; %u hops, %u onsets, loudest hop %u)", why(code),
             job.tape + 1, job.track + 1, job.loop ? "the loop" : "a take", job.frames, job.from, job.s.n, job.s.events, job.s.peak);
    message(why(code), "", ms);
}

// ---------------------------------------------------------------- the move's side of the frame
static const char* move_why(int code) {
    static const char* const w[MR_COUNT] = {"", "stop the tape", "disk mode on", "no tape", "tape is busy", "tape is full",
        "tracks 5 to 8", "no room", "not now", "tape changed", "write failed", "journal failed", "no memory"};
    return code > 0 && code < MR_COUNT ? w[code] : "not now";
}
enum : u32 { ASK_GUARD_MS = 600u, WAIT_FRAMES = 60u };
static u32 g_ask_since, g_move_yes_seen, g_wait_frames, g_work_since, g_logged_plan;
static i32 g_ask_shift;
static int g_journal_on_disk, g_journal_pending, g_journal_checks, g_journal_looked;
static u32 g_rec_again_at;
static u32 g_watch_ms, g_jr_bytes, g_doc_before, g_doc_before_ok, g_tags_made, g_follow_seen, g_kept_ms;
// a kept value to be put right after a start's recovery, once the tape's own value has been read
static i32 g_fix_tape = -1, g_fix_side, g_fix_old, g_fix_new, g_fix_prev_old, g_fix_prev_new;
static i32 g_kept_tape = -1;                     // the tape whose kept value `kept` holds (-1: not read yet)

static void put_ms(char* o, i32 f) {                    // a move of f frames as "210 ms" or "1.25 s"
    const u32 a = (u32)(f < 0 ? -f : f);
    const u32 ms = sn_div(a * 10u + 220u, 441u);         // frames / 44.1, rounded
    int k;
    if (ms < 1000u) { k = put_num(o, (i32)ms); put_str(o + k, " ms"); return; }
    const u32 cs = sn_div(ms + 5u, 10u), w = sn_div(cs, 100u), r = cs - w * 100u;
    k = put_num(o, (i32)w); o[k++] = '.'; o[k++] = (char)('0' + sn_div(r, 10u)); o[k++] = (char)('0' + (r - sn_div(r, 10u) * 10u));
    put_str(o + k, " s");
}
static int other_journals() {                           // another tape writer's journal waits: its start finishes it first
    return TE_FILE_SIZE("user/pf/speedlock/journal.bin") >= 0 || TE_FILE_SIZE("user/pf/stretch/journal.bin") >= 0 ||
           TE_FILE_SIZE("user/pf/fit/journal.bin") >= 0;
}
// The tempo was just set: once TE's beat word holds it, the move that puts bar 1 on TE's grid, and the question. 0: the
// popup closes (nothing to ask), 1: asked, 2: still waiting for the beat word.
static int propose(u32 ms) {
    if (kept.anchor < 0) return 0;
    const u32 beat = R32(A_BEAT), tenths = sn_tenths_of(R32(A_TEMPO));
    const u32 prod = (beat >> 14) * tenths;                // 2,646,000 / bpm frames x bpm x 10
    const u32 want = 26460000u, slack = 26460u + tenths;
    if ((prod > want ? prod - want : want - prod) > slack) {
        if (++g_wait_frames < WAIT_FRAMES) return 2;
        op1f_log(2, "op1f/temposnap.cpp", 20, "temposnap: the beat word %08x never held the tempo (%u tenths): no move asked; bar 1 is the metronome's", beat, tenths);
        return 0;
    }
    const MvBar one = mv_bar(beat, eighths_a_bar());
    u32 later, earlier; mv_offsets(kept.anchor, one, &later, &earlier);
    MvSpan sp = {0x7fffffff, -1, RI(A_LOOP_IN), RI(A_LOOP_OUT), R8(A_LOOP_SET) ? 1 : 0};
    int c58 = 0;
    const u8* t = (const u8*)R32(A_CLIP_PTR);
    if (t) for (int r = 0; r < CLIP_MAX; ++r) if (has_clip(t, r)) {
        const i32 st = clip_word(t, r, 0x14), e = clip_word(t, r, 0x18);
        if (st < sp.first) sp.first = st;
        if (e > sp.last) sp.last = e;
        if (clip_word(t, r, 0) >= 4) c58 = 1;
    }
    const i32 shift = mv_choose(later, earlier, sp);
    op1f_log(3, "op1f/temposnap.cpp", 21, "temposnap: bar 1 at frame %d, a bar %u:%08x/16384 frames (%u eighths): %u later or %u earlier; clips %d..%d, loop %d..%d%s: %s %d",
             kept.anchor, one.hi, one.lo, eighths_a_bar(), later, earlier, sp.first, sp.last, sp.loop_in, sp.loop_out, sp.loop_on ? " (on)" : "",
             shift == MV_NEEDED_NOT ? "on TE's grid already" : shift == MV_NO_ROOM ? "no room either way" : "the move", shift == MV_NO_ROOM ? 0 : shift);
    if (shift == MV_NEEDED_NOT) {                        // on a line already: as moved, no shift
        if (later || earlier) return 0;                  // (nothing recorded: as version 1)
        kept.moved = 1; g_kept_dirty = 1; return 0;
    }
    const char* refuse = shift == MV_NO_ROOM ? move_why(MR_NO_ROOM) : (c58 && !ext_api()) ? move_why(MR_EXT) :
                         (g_ms != MS_IDLE || g_mq != MQ_NONE || g_journal_on_disk || other_journals()) ? move_why(MR_BUSY) : 0;
    if (refuse) { message("can't move", refuse, ms); op1f_log(3, "op1f/temposnap.cpp", 22, "temposnap: no move (%s): bar 1 is the metronome's", refuse); return 1; }
    // the black field holds 14 of TE's letters a line (SNAP TO 112.3?): the question on top, the move under it
    char a[40]; put_ms(a, shift); int k = 0; while (a[k]) ++k; put_str(a + k, shift > 0 ? " later" : " earlier");
    bar(-1); show("rewrite tape?", a);
    g_ask_shift = shift; g_ask_since = ms; g_move_yes_seen = g_move_yes; g_ui = UI_ASK; g_ui_since = ms;
    g_rq_beat = beat; g_rq_tempo = R32(A_TEMPO);
    return 1;
}
static void progress(u32 done, u32 total) {
    const u32 q = total ? sn_div((done > total ? total : done) * 1024u, total) : 0u;
    show("moving tape", ""); bar((i32)(q > 1024u ? 1024u : q));
}
static int read_text(const char* path, char* buf, int room) {
    const int size = TE_FILE_SIZE(path);
    if (size < 0 || size >= room) return -1;
    const int fd = TE_FILE_OPEN(path, (const char*)A_MODE_RB);
    if (fd < 0) return -1;
    const int got = TE_FILE_READ(buf, 1, size, fd);
    TE_FILE_CLOSE(fd);
    if (got != size) return -1;
    buf[got] = 0;
    return got;
}
static int doc_read() {
    char path[24]; int k = put_str(path, "user/tape0"); path[k++] = (char)('1' + g_plan.tape); put_str(path + k, ".json");
    return read_text(path, (char*)(mem() + M_DOC), (int)DOC_ROOM - 1);
}
static u32 doc_sum(int bytes) { const u8* b = mem() + M_DOC; u32 s = 0x5317u; for (int i = 0; i < bytes; ++i) s = ((s << 5) | (s >> 27)) ^ b[i]; return s ^ (u32)bytes; }
static void doc_before() { const int n = doc_read(); g_doc_before_ok = n >= 0; g_doc_before = n >= 0 ? doc_sum(n) : 0u; }
// The journal's work is done: the live maps the target's and saved, the kept value written, and TE has written the
// tape's document again since the journal (it holds the clips as they are now), or 20 s have passed with the map saved.
static int files_hold(int target, u32 ms) {
    if (TE_TAPE_INDEX() != g_plan.tape) return 1;
    if (R8(A_MAP_DIRTY) || g_kept_dirty || ms - g_kept_ms < 2000u) return 0;
    const i32 cur = RI(A_SNAP);
    const u16* m = live_map(cur); const u16* want = target ? g_new_map : g_old_map;
    for (int i = 0; i < MAP_WORDS; ++i) if (m[i] != want[i]) return 1;     // the tape moved on (an undo, an edit): nothing to finish
    const int n = doc_read();
    if (n >= 0 && g_doc_before_ok && doc_sum(n) != g_doc_before) return 1;
    return ms - g_watch_ms > 20000u ? 1 : 0;
}
static int journal_write(int target, u32 ms) {
    if (g_disk_now) return OP1F_NOT_NOW;
    const u32 bytes = journal_make(target);
    doc_before();
    const int got = op1f_write(&op1f_card_temposnap, 0, "journal.bin", mem() + M_JRN, bytes);
    if (got == (int)bytes) { g_journal_on_disk = 1; g_watch_ms = ms; g_journal_checks = 0; }
    op1f_log(got == (int)bytes ? 3 : 2, "op1f/temposnap.cpp", 23, "temposnap: journal for tape %d, %u bytes: %d", g_plan.tape + 1, bytes, got);
    return got;
}
// bar 1 as the tape's state now has it: a move's side (1 moved, 0 as before), only where `kept` still says the other
static void kept_side(int side, i32 old_a, i32 new_a, i32 prev_old, i32 prev_new, const char* why_now) {
    if (side && !kept.moved && kept.anchor == old_a) { kept.anchor = new_a; kept.prev_anchor = prev_new; kept.moved = 1; }
    else if (!side && kept.moved && kept.anchor == new_a) { kept.anchor = old_a; kept.prev_anchor = prev_old; kept.moved = 0; }
    else return;
    g_kept_dirty = 1;
    op1f_log(3, "op1f/temposnap.cpp", 24, "temposnap: %s: bar 1 at frame %d, %s", why_now, kept.anchor, kept.moved ? "on TE's grid" : "the metronome's shift again");
}
static void move_frame(const Op1fFrame* now, u32 ms) {
    // a start: a journal left by a move the tape's files did not wholly take
    if (!g_journal_looked && g_frames >= 2u && mem()) {
        g_journal_looked = 1;
        u32* w = (u32*)(mem() + M_JRN);
        const int got = op1f_read(&op1f_card_temposnap, 0, "journal.bin", w, JRN_ROOM);
        if (got > 0) {
            g_jr_bytes = (u32)got;
            if (journal_take(w, (u32)got)) {
                op1f_log(3, "op1f/temposnap.cpp", 25, "temposnap: a journal for tape %d (%s, %d frames): looking at the tape", g_plan.tape + 1, g_rec_target ? "the move" : "as before it", g_plan.shift);
                g_mq = MQ_RECOVER;
            } else {
                op1f_log(2, "op1f/temposnap.cpp", 26, "temposnap: journal.bin is not one this pack wrote whole (%d bytes): kept aside as journal.old", got);
                op1f_write(&op1f_card_temposnap, 0, "journal.old", w, (u32)got);
                op1f_remove(&op1f_card_temposnap, 0, "journal.bin");
            }
        }
    }
    if (g_rec_again_at && g_frames >= g_rec_again_at && g_mq == MQ_NONE) { g_rec_again_at = 0; g_mq = MQ_RECOVER; }
    if (g_rec_result) {
        const i32 r = g_rec_result; g_rec_result = 0;
        if (r == -2) g_rec_again_at = g_frames + 256u;
        else {
            op1f_log(r < 0 ? 2 : 3, "op1f/temposnap.cpp", 27, "temposnap: the journal's tape %d %s (%d item(s))", g_plan.tape + 1,
                     r == 2 ? "was finished from the journal" : r == 1 ? "already held it whole" : r == 3 ? "never began the switch: as it was" :
                     r == -3 ? "is on tracks 5-8 and 8 tracks' API is not there: left as it is" : "has changed since: left as it is", g_rec_items);
            if (r > 0) { g_fix_tape = g_plan.tape; g_fix_side = g_rec_side; g_fix_old = g_plan.anchor_old; g_fix_new = g_plan.anchor_new;
                         g_fix_prev_old = g_plan.prev_old; g_fix_prev_new = g_plan.prev_new; }
            if (r == 2) { doc_before(); g_journal_on_disk = 1; g_watch_ms = ms; g_kept_ms = ms; }
            else {
                if (r < 0 && g_jr_bytes) op1f_write(&op1f_card_temposnap, 0, "journal.old", mem() + M_JRN, g_jr_bytes);
                op1f_remove(&op1f_card_temposnap, 0, "journal.bin");
            }
        }
    }
    if (g_fix_tape >= 0 && g_kept_tape == g_fix_tape && !g_load_wait) {
        kept_side(g_fix_side, g_fix_old, g_fix_new, g_fix_prev_old, g_fix_prev_new, "after the start's journal");
        g_fix_tape = -1;
    }
    // TE's undo or redo of a move, followed on the main loop: bar 1 here
    if (g_follow_seq != g_follow_seen) {
        g_follow_seen = g_follow_seq;
        const u32 info = g_follow_info; const MoveRec& m = g_moves[(info >> 1) & 7u];
        if (TE_TAPE_INDEX() == m.tape && g_kept_tape == m.tape)
            kept_side((int)(info & 1u), m.anchor_old, m.anchor_new, m.prev_old, m.prev_new, (info & 1u) ? "TE's redo gave the move again" : "TE's undo took the move back");
    }
    if (g_ui == UI_WAIT) {
        const int r = propose(ms);
        if (r == 0) page_close();
        return;
    }
    if (g_ui == UI_ASK && g_move_yes != g_move_yes_seen) {
        g_move_yes_seen = g_move_yes;
        if (ms - g_ask_since >= ASK_GUARD_MS) {
            g_rq_shift = g_ask_shift; g_rq_anchor = kept.anchor; g_rq_prev = kept.prev_anchor;
            g_mcancel = 0; g_journal_pending = 0; g_logged_plan = 0; g_ms = MS_IDLE;
            g_mq = MQ_PLAN; g_ui = UI_MOVE; g_work_since = ms; g_ui_since = ms; g_move_began_ms = ms; progress(0u, 1u);
            op1f_log(3, "op1f/temposnap.cpp", 28, "temposnap: the move asked: %d frames, bar 1 from frame %d", g_ask_shift, kept.anchor);
        }
    }
    if (g_ui != UI_MOVE) return;
    const i32 st = g_ms;
    if (st == MS_RENDER) {
        if (!g_logged_plan) {
            g_logged_plan = 1;
            op1f_log(3, "op1f/temposnap.cpp", 29, "temposnap: plan: %d frames, %d clip(s), %u chunk(s) to write of %u free, tracks 5-8 %s, loop %d..%d -> %d..%d%s, undo record %d of %d",
                     g_plan.shift, g_plan.nclips, g_plan.jobs, g_plan.free_before, g_plan.ext ? "too" : "not", g_plan.loop_in, g_plan.loop_out,
                     g_plan.new_in, g_plan.new_out, g_plan.loop_on ? " (on)" : "", g_plan.cur, g_plan.count);
        }
        progress(g_mdone, g_mtotal);
    } else if (st == MS_RENDERED && !g_journal_pending && !g_mcancel && !g_popup_now) {
        progress(1u, 1u);
        const int got = journal_write(1, ms);
        if (got == OP1F_NOT_NOW) { }
        else if (got < 0) { g_mcancel = 2; g_journal_pending = 1; }
        else { g_tag = (i32)(TAG_BASE | ((++g_tags_made) & 0xffu)); g_journal_pending = 1; g_mq = MQ_SWITCH; }
    } else if (st == MS_DONE) {
        kept_side(1, g_plan.anchor_old, g_plan.anchor_new, g_plan.prev_old, g_plan.prev_new, "moved onto TE's grid");
        g_kept_ms = ms;
        char a[40]; put_ms(a, g_plan.shift); int k = 0; while (a[k]) ++k; put_str(a + k, g_plan.shift > 0 ? " later" : " earlier");
        message("tape moved", a, ms);
        op1f_log(3, "op1f/temposnap.cpp", 30, "temposnap: moved %d frames: %u chunk(s) written in %u ms over %u pass(es) of the main loop (the longest %u cycles), undo record %d, loop %d..%d, %u of 8 tracks' entries refused",
                 g_plan.shift, g_plan.jobs, ms - g_work_since, g_render_passes, g_step_most, g_switch_cur, RI(A_LOOP_IN), RI(A_LOOP_OUT), g_ext_put_fails);
        g_ms = MS_IDLE;
    } else if (st == MS_REFUSED || st == MS_CANCELLED || st == MS_FAILED) {
        const i32 c = g_mcode;
        if (st == MS_CANCELLED && g_mcancel == 2) message("can't move", move_why(MR_JOURNAL), ms);
        else if (st == MS_CANCELLED) message("cancelled", "as it was", ms);
        else message("can't move", move_why(c), ms);
        op1f_log(3, "op1f/temposnap.cpp", 31, "temposnap: %s (%s) after %u of %u chunk(s); the reserved chunks given back; bar 1 is the metronome's",
                 st == MS_CANCELLED ? "the move cancelled" : st == MS_FAILED ? "the move failed" : "no move", st == MS_CANCELLED ? "a key" : move_why(c), g_mdone, g_mtotal);
        if (g_journal_on_disk) { op1f_remove(&op1f_card_temposnap, 0, "journal.bin"); g_journal_on_disk = 0; }
        g_ms = MS_IDLE;
    }
    (void)now;
}
static void journal_watch(u32 ms) {                     // the journal goes once the tape's files hold the move
    if (g_journal_on_disk && ms - g_watch_ms > 1500u && !g_disk_now && ((++g_journal_checks) & 31u) == 0u && g_ms == MS_IDLE && g_mq == MQ_NONE) {
        if (files_hold(1, ms)) {
            op1f_remove(&op1f_card_temposnap, 0, "journal.bin"); g_journal_on_disk = 0;
            op1f_log(3, "op1f/temposnap.cpp", 32, "temposnap: tape %d's files hold the move: journal removed", g_plan.tape + 1);
        }
    }
}

extern "C" void temposnap_frame(const Op1fFrame* now) OP1F_NAMED("temposnap_frame");
extern "C" void temposnap_frame(const Op1fFrame* now) {
    const u32 ms = now->ms;
    const u32 disk = now->bytes >= 36u ? now->disk : 0u;
    g_disk_now = (i32)disk; g_popup_now = (i32)now->popup;
    ++g_frames;
    if (!g_said && g_frames >= 2u) {
        g_said = 1;
        op1f_log(3, "op1f/temposnap.cpp", 1, "temposnap: version %u runs: 3 places of the firmware (the metronome's two, the main loop's load), %u bytes of working memory %s", op1f_card_temposnap.version,
                 (u32)M_BYTES, mem() ? "given" : "not given yet");
    }
    // the tape's kept value
    { const u32 told = g_told; g_told = 0;
      if (told & ((1u << OP1F_KEPT_LOADED) | (1u << OP1F_KEPT_MADE) | (1u << OP1F_KEPT_START))) { g_load_wait = 30u; g_kept_tape = -1; } }
    if (g_load_wait && !--g_load_wait) { tape_loaded(); if (!g_load_wait) g_kept_tape = TE_TAPE_INDEX(); }
    start_step(now);
    if (g_kept_dirty) g_kept_ms = ms;
    tape_keep();
    origin_upkeep();
    move_frame(now, ms);
    journal_watch(ms);

    // a snap just made on the key thread
    if (g_applied) {
        const u32 a = g_applied; g_applied = 0;
        g_kept_dirty = 1;
        op1f_log(3, "op1f/temposnap.cpp", 5, "temposnap: %s: tempo float %08x (%u tenths), sync mode %u, bar 1 at frame %d; before: %08x, mode %u",
                 a == 2u ? "given back" : "set", g_set_bits, sn_tenths_of(g_set_bits), g_set_mode, kept.anchor, kept.prev_bits, kept.prev_mode);
        if (st_given_up) { st_given_up = 0; op1f_remove(&op1f_card_temposnap, 0, "start.bin"); }
        if (a == 1u && kept.anchor >= 0) { g_ui = UI_WAIT; g_wait_frames = 0; g_ui_since = ms; const int r = propose(ms); if (r == 0) page_close(); }
        else page_close();
    }
    if (g_confirm && g_ui == UI_PICK) { g_confirm = 0; apply(); return; }   // a confirm that did not come on the key thread
    g_confirm = 0;

    // the popup's own end: TE's power popup, the disk mode, another screen under it, time (never while the move runs:
    // a key there cancels the move, which then says so)
    const u32 cancels = g_cancel;
    if (g_ui == UI_MOVE) {
        if (cancels != g_cancel_seen || now->popup || disk) { if (g_ms == MS_RENDER || g_ms == MS_RENDERED || g_mq == MQ_PLAN) g_mcancel = g_mcancel ? g_mcancel : 1; }
    } else if (g_ui != UI_NONE) {
        const int gone = now->popup || disk || cancels != g_cancel_seen ||
                         ((g_ui == UI_PICK || g_ui == UI_ASK) && ms - g_ui_since > PICK_MS) || (g_ui == UI_MESSAGE && ms - g_ui_since > MESSAGE_MS);
        if (gone) {
            if (g_ui == UI_LISTEN) op1f_log(3, "op1f/temposnap.cpp", 4, "temposnap: the listening was left (%s)", now->popup ? "TE's popup" : disk ? "the disk mode" : "a key");
            if (g_ui == UI_ASK) op1f_log(3, "op1f/temposnap.cpp", 33, "temposnap: no move (%s): bar 1 is the metronome's", now->popup ? "TE's popup" : disk ? "the disk mode" : cancels != g_cancel_seen ? "another key" : "no answer");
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
        // the listening shares its memory with the move: not while a move, its journal or a start's recovery is in hand
        const int moving = g_ms != MS_IDLE || g_mq != MQ_NONE || g_journal_on_disk || !g_journal_looked || g_rec_again_at;
        int code = disk ? R_DISK : !stopped() ? R_STOP : !mem() ? R_NO_MEMORY : moving ? R_BUSY : find_stretch();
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
            if (down && g_ui == UI_ASK) g_move_yes = g_move_yes + 1;       // the move: the frame asks the main loop
            if (down && g_ui == UI_MOVE) g_cancel = g_cancel + 1;          // while it moves, any key cancels it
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
