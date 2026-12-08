# tempo snap: versions

## 2 (2026-12-07)

- **REWRITE TAPE.** After a snap that found bar 1 off TE's grid, the popup asks `REWRITE TAPE?` with the move under it (`869 MS LATER`). A click moves the whole recording (tracks 1 to 4, tracks 5 to 8 through `8 tracks`, every clip, the loop's points) by less than a bar, so that bar 1 lands on TE's own grid: TE's bar lines, bar steps, snaps, MIDI song position, other packs' grids and the metronome then all agree with the take. The metronome's shift is then 0, and `op1f_temposnap_origin` gives 0 for the tape.
- The move goes later or earlier, whichever is shorter and keeps every clip (and a loop that is on) inside the tape. If neither fits: `CAN'T MOVE / NO ROOM`, and bar 1 stays the metronome's (version 1's shift). Nothing is ever cut.
- Any other key, or no answer, leaves the tape as it was, and bar 1 the metronome's.
- `MOVING TAPE` with TE's red progress line while it copies; any key cancels.
- TE's undo (hold tape, `<<`) takes the move back, and redo gives it again; bar 1 follows both.
- The copy runs on TE's main loop (a third place of the firmware, `0x8c0b2dc8`): new chunks only, reserved first, a journal before the switch, the switch in one pass under TE's tape lock behind TE's own undo snapshot. A power cut at any point is finished or left as it was at the next start.
- Tapes snapped by version 1 keep their shift and its export.
- Built with open-field at `78f9bd2` (main, 2026-12-07). 65,833 bytes; working memory 658,304 bytes.

## 1 (2026-11-30)

The first version.

- On TE's tempo screen, the tape stopped, a click of the blue knob listens to the loop (or, with no loop, to the take under the tape head on the selected track) and shows the tempo it found in a popup made of TE's own parts. The blue knob steps to the other readings. A second click sets the tempo, and BEAT MATCH from FREE, through TE's own setters. The tape's speed and sound are never touched.
- With a loop, the tempo is the one at which a whole number of bars of the tape's meter fills the loop exactly.
- Bar 1 of the metronome moves to the loop's start, or to the first beat heard: two places of the firmware, both in the metronome on the audio thread.
- Shift and a click of the blue knob gives back the tempo, the sync mode and bar 1 from before the last snap.
- The exact tempo, bar 1 and the state from before are kept with the tape.
- It reads no tempo from silence, noise, a hum or one held chord.
