# What was tested, and how

Everything below ran in an emulator of the OP-1 Field, [op1emu](https://github.com/atticusmas/op1emu), which runs the unit's own firmware (OS 1.7.3+0) with open-field's loader. Each run counted ran to its end (op1emu's verdict `RUN-OK`); a run that did not finish counts as a failure.

A test in an emulator is not a test on a unit. What ran on a unit is in the README, under "What was tested".

## Version 2: the release soak (2026-12-07, `temposnap.pack` SHA-256 `2874e93d…`)

**The set:** the author's unit's 43 packs (`8 tracks`, `meter`, `lanes`, `markers`, `speedlock`, `stretch`, `fit` among them), base 58 as the unit runs it, at the unit's timing (`--timing unit`), a drum loop on the line input. Tape 8 starts with a 40-second take of a drum at 112.3 BPM whose first hit is on no bar line. The metronome is off for the sound checks: TE's own click over a low drum trips the emulator's block-edge check with no pack in the path. The clicks were checked separately, with the metronome on, in the move's own test.

**The soak:** three segments (640, 630 and 625 s of the unit's time), each starting from the disk the last one left. The first starts with the new path: snap, `REWRITE TAPE?`, a click, the move, TE's undo, TE's redo; then the line input on and a take. Seeds 41, 42, 43. A control ran the same three scripts on the same disk without tempo snap.

| Segment | Result | Control (no tempo snap) | tempo snap |
| --- | --- | --- | --- |
| 1 | RUN-OK, AUDIO-OK; 1,087 of 1,087 events | RUN-OK, AUDIO-OK | 3 heard, 2 set, 2 given back; moved 38,322 frames (110 chunks in 4.2 s), undo, redo; one move cancelled by a key after 31 of 142 chunks |
| 2 | sound flagged from 429 s (block-locked pattern, hard jumps, block-edge steps); 1,145 of 1,145 events | the same flags from 429 s, stronger | at the start: `the tape holds a snap`; 6 heard, 3 set, 1 given back; a move cancelled after 67 of 121 chunks, one declined (another key) |
| 3 | sound flagged: drum notes silent, one block-edge window; 1,167 of 1,167 events | the same notes silent, two block-edge windows | the snap found at the start; 1 given back |

No assert, no fault, no warning or error line from tempo snap, no pack left out, nothing refused by the base. The frame call took 32 to 194 µs on average and 22 ms at most (while it listens). The OS heap's free top: 7,743 → 6,983, 7,724 → 7,474, 7,705 → 7,472 KiB. Every flagged sound moment comes up in the control too, at the same time: drum takes from the line input locking to the audio block grid, and the emulator's silent drum kit.

## Version 1: the release soak (2026-12-01, this repository's `temposnap.pack` of version 1, SHA-256 `3e3d4df7…`)

**The set:** the author's unit as it stood that night, 34 packs (`meter`, `8 tracks` 14, `lanes`, `markers`, `speedlock`, `loopend` among them), base 50 as the unit runs it. Every start ran all 34 and left none out. The emulator ran at the unit's timing (`--timing unit`), with a breakbeat at 104 BPM on the line input.

**The soak:** three segments of about 11 minutes on one disk, each starting from the disk the last one left (a restart, with the tape and its kept snap). The input is seeded (seeds 3101, 3102, 3103): every gesture of the README (the click on TE's tempo screen, the turns, the second click, another key, shift + the click, the click while the tape plays) mixed with what a player does around it: takes from the line input, the input switched on and off, the tape played, stopped and wound, the loop set, moved and switched, tracks picked, lift and drop, TE's own tempo, sync and speed knobs, `meter`'s page and its meters (x/8 too), other modes, notes. The first segment starts the stock way: an empty tape, the input on, a take.

| Segment | Result | tempo snap |
| --- | --- | --- |
| 1 | RUN-OK 704.9 s; 1,386 of 1,386 events | 13 listenings heard a tempo, 3 snaps set, 2 given back, 6 listenings left by a key |
| 2 | RUN-OK 686.5 s; 1,353 of 1,353 events | 3 heard, 2 set, 1 given back, 2 left. At the start: `the tape holds a snap`, bar 1 kept with the tape |
| 3 | RUN-OK 685.2 s; 1,374 of 1,374 events | 1 heard, 1 set, 1 given back, 13 left. At the start: the snap found again |

No fault, assert or warning of the pack's; the base refused nothing and left nothing out. The pack's frame call took 19 to 80 µs in the mean and 20.6 ms at most (while it listens). A listening took 0.14 to 1.5 s. The OS heap's free top: 7,934 → 7,349 KiB, 7,911 → 7,387, 7,893 → 7,024; each start begins near 7,900.

**The modes it crosses** (the soak above, plus two scripted runs):

| Mode | Where | What it did |
| --- | --- | --- |
| An empty tape | `ts1rc-modes2` | `NO SOUND HERE`, nothing changed |
| A loop over silence | `ts1rc-modes2` | `NO SOUND HERE` |
| A very long loop (81.5 s, over takes) | `ts1rc-modes3` | Heard 3,596,290 frames; with no clear pulse it offered the bars nearest the tempo now (`GUESS`); the second click set it; shift + click gave it back |
| A very short loop | the soak | `SHORT LOOP`, 138 times over the three segments |
| The tape running | `ts1rc-modes2`, `ts1rc-modes3`, the soak | `STOP THE TAPE`, 28 times |
| Sound with no pulse | the soak | `NO BEAT FOUND`, 17 times |
| A key while it listens | the soak, `ts1rc-modes3` | The listening left (`the listening was left (a key)`), nothing changed |

**The gates.** The pack has no fallback, guard or budget counter. The counts it does have:

| Counter | Count | Why |
| --- | --- | --- |
| tempo snap's warnings and errors | 0 | |
| `nothing set: ...` (NO SOUND HERE, SHORT LOOP, STOP THE TAPE, NO BEAT FOUND) | 71, 90, 82 a segment | Refusals the popup shows at the gesture, as the README says, in the cases the input made on purpose (empty stretches, loops set in a second, clicks while playing) |
| `the start ... did not get through` (the guard of the exact tempo's put-back at a start) | 0 | |
| late audio blocks | 1, 15, 4 | The set's own. Segment 2's input run again on the same disk without tempo snap (`ts1rc-soak-s2-ctl`) had 12, the first six at exactly the same moments (30, 71, 184, 229, 245, 245 s). The two runs part after 340 s, where the pack takes keys that go to TE in the control; the rest fall at the starts of takes in both (1.5 ms at most) |
| Other packs' notes (vtape's start legend, value 0) | 1 a segment | Not tempo snap's lines |

**On base 51** (open-field's `builder/base.pack` at the commit `open-field.json` names): a breakbeat take heard and set to 104.0 BPM (`ts1-base51`).

**Pictures:** the README's pictures are from the emulator run of the breakbeat at 97.4 BPM (2026-11-30, the same file).

## Earlier, with the same file (2026-11-30)

- The gestures, one by one: a breakbeat at 97.4 BPM (`SNAP TO 97.4? STEADY`, the knob's readings 48.7, 64.9, 97.4, 146.1, 194.8); a low drum at 112.3 BPM (24 of 24 metronome clicks within 5 ms of a drum hit in the unit's output); a loop of four bars (32 of 32 clicks within 2 ms, across the loop's wrap); from FREE to BEAT MATCH and back; `meter`'s 3/4 and 7/8; guitar takes (a steady comp, a loose one, a solo with no pulse); a restart (the exact tempo put back, bar 1 kept); the base alone (the click changes nothing).
- Two idle soaks of 75 minutes at the unit's timing, stopped and playing a loop with the metronome: the heap and the frame's cost flat, no late audio block, the clicks still within 1 ms of the drum after 75 minutes.
- The two routines at the firmware's places, in a Blackfin simulator: 520,000 register checks, none failed.

## On a computer

```bash
sh temposnap/tests/run_tests.sh
```

The detector's arithmetic against the computer's own (`--selftest`), and eight made drums (four tempos, each as a take and as a loop) with their tempo, sureness and bar 1. The README's table of how well it reads tempos came from the same text run on 360 GuitarSet takes, 41 drum loops and 168 made breakbeats; those files are not in this repository.

## The key scripts

`qa/inputs/` holds the soak's and the mode runs' input scripts, in op1emu's form (one event a line: `TIME_MS down|up|press KEY`, `TIME_MS turn KNOB STEPS`, `TIME_MS shot NAME`). Key 1 is the metronome, 4 tape, 54 the blue knob's click, 38 shift, 33 REC, 34 PLAY, 35 STOP, 43 the input, 45 / 46 the loop's in and out, 47 the loop's switch. Shots of the unit's screen may be shared; the disk, the firmware and the unit's files may not.
