/* tempo snap: the two routines the firmware reaches at the pack's `call` places (profile.json), both on the audio
 * thread, both in the metronome. Each stands in for one instruction, a load of the tape's position (frames x 64) into
 * a register, and gives that register the position plus the pack's shift: the metronome then counts its beats from
 * the place the pack found (bar 1 at the loop's start, or the first strong beat heard) instead of the tape's start.
 * Neither calls anything, so RETS needs no keeping: each host function made its frame with LINK before the place.
 *
 * op1f_temposnap_words, as temposnap.cpp lays them out:
 *   +0  the shift, frames x 64: written by the frame function, one word; 0 with no snap (then both routines answer
 *       exactly what the firmware's own instruction does)
 *   +4  where the firmware keeps the tape's position (so that a check can point it at a word of its own)
 *
 * The registers each may change were read in the code about each place: P0 is free at both (a call of the firmware's
 * stands before each, and none of its code reads P0 behind it); R2 is written right behind P1; R1 is free behind P2 (a call follows before anything reads it). The add changes the
 * arithmetic flags, which nothing behind either place reads before it sets them; CC is not touched. */
.text
.align 2

/* P1, in the metronome's beat function: R1 = the position + the shift. Changes R2 and P0. */
.global op1f_temposnap_pos1
.type op1f_temposnap_pos1, STT_FUNC
op1f_temposnap_pos1:
    P0.H = op1f_temposnap_words;
    P0.L = op1f_temposnap_words;
    R2 = [P0];
    P0 = [P0 + 4];
    R1 = [P0];
    R1 = R1 + R2;
    RTS;
.size op1f_temposnap_pos1, .-op1f_temposnap_pos1

/* P2, in the metronome's phase at the tape's start: R0 = the position + the shift. Changes R1 and P0. */
.global op1f_temposnap_pos2
.type op1f_temposnap_pos2, STT_FUNC
op1f_temposnap_pos2:
    P0.H = op1f_temposnap_words;
    P0.L = op1f_temposnap_words;
    R1 = [P0];
    P0 = [P0 + 4];
    R0 = [P0];
    R0 = R0 + R1;
    RTS;
.size op1f_temposnap_pos2, .-op1f_temposnap_pos2
