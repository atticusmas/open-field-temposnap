// A drum made of whole numbers, the same on a computer and in a Blackfin simulator: a hit every beat (loud on the first of four,
// softer between), a softer one on some half beats, each a burst of noise that dies away. `beat` is a beat's length
// in frames x 256. Fills `count` frames from frame `at` (left and right 32-bit words in turn).
#pragma once
static inline void snap_synth(int* out, unsigned at, unsigned count, unsigned beat256) {
    for (unsigned i = 0; i < count; ++i) {
        const unsigned t = at + i;
        const unsigned half = beat256 >> 1;                    // half a beat, frames x 256
        const unsigned pos = t << 8;                           // (takes under 2^24 frames)
        unsigned k = 0, r = 0;                                 // the half beat we are in: pos / half, by shifts (no library in the simulator either)
        for (int b = 31; b >= 0; --b) { r = (r << 1) | ((pos >> b) & 1u); if (r >= half) { r -= half; k |= 1u << b; } }
        const unsigned into = (pos - k * half) >> 8;           // frames into it
        unsigned level = (k & 1u) ? ((k * 2654435761u >> 28) < 6u ? 6000u : 0u) : (k & 7u) == 0u ? 28000u : 17000u;
        int v = 0;
        if (level && into < 4096u) {
            unsigned s = (t * 1103515245u + 12345u) ^ (t >> 3) * 2246822519u;
            s ^= s >> 15; s *= 2654435761u; s ^= s >> 13;
            const int noise = (int)(s >> 16) - 32768;          // -32768 .. 32767
            const unsigned env = level >> (into >> 9);         // halves every 512 frames
            v = (noise * (int)env) >> 15;
        }
        out[2 * i] = v << 16; out[2 * i + 1] = v << 16;
    }
}
