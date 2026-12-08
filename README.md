# tempo snap

[![Ko-fi: tips welcome](https://img.shields.io/badge/Ko--fi-tips%20welcome-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/antinomicus)

Sets the OP-1 Field's tape tempo from what is recorded on it. Record a breakbeat whose tempo you do not know, or play a guitar freely; tempo snap listens to it, finds its tempo and sets the tempo to match. Then, with one more click, it moves the recording by less than a bar so that its first beat lands on a bar line of TE's own grid: the metronome, TE's bar lines and snaps, MIDI song position and other packs' grids all agree with what you played. It never changes the tape's speed, its pitch or its sound.

tempo snap (the pack's file is `temposnap.pack`) is a pack for [open-field](https://github.com/LaP0573/open-field), on an OP-1 Field running **OS 1.7.3** (the original release, `1.7.3+0`).

| | |
| --- | --- |
| ![LISTENING, over TE's red progress line](shots/temposnap-listening.png) | ![SNAP TO 97.4? STEADY](shots/temposnap-popup.png) |
| ![the knob turned: SNAP TO 146.1? THREE HALVES](shots/temposnap-other-reading.png) | ![TE's tempo screen after the snap: SONG BPM 97.4, BEAT MATCH](shots/temposnap-set.png) |
| ![REWRITE TAPE? 869 MS LATER](shots/temposnap-rewrite.png) | ![MOVING TAPE, over TE's red progress line](shots/temposnap-moving.png) |
| ![TAPE MOVED 869 MS LATER](shots/temposnap-moved.png) | |

The pictures are the unit's screen with tempo snap on it, taken in an emulator that runs the unit's own firmware (OS 1.7.3): the first four with a breakbeat at 97.4 BPM recorded from the line input, the last three with a drum at 112.3 BPM.

## How to use it

1. Record something, or have a take on the tape. Stop the tape.
2. Press the metronome key: TE's tempo screen.
3. **Click the blue knob** (the tempo's own knob). A popup says LISTENING, with TE's red progress line. A take of 20 seconds takes about two and a half seconds.
4. The popup shows what it found: `SNAP TO 97.4?` and under it `STEADY` or `LOOSE` (how sure it is), or with a loop `4 BARS`.
5. **Turn the blue knob** for the other readings: HALF, TWO THIRDS, THREE HALVES, DOUBLE; with a loop, one bar more or fewer for each detent.
6. **Click the blue knob again** to set it. Any other key leaves everything as it was.
7. If the first beat it heard is not on a bar line of TE's grid at the new tempo, the popup asks **`REWRITE TAPE?`** with the move under it (`869 MS LATER`, or `EARLIER`). **Click** to move the recording onto the grid (below). Any other key, or no answer, leaves the tape as it was; bar 1 is then the metronome's alone, as in version 1.

**Shift + a click of the blue knob** on the tempo screen asks `BACK TO 130.0?`. A click gives back the tempo, the sync mode and bar 1 from before the last snap.

### What it listens to

- **The loop is on:** the loop, on the selected track. If that track has no take in the loop, the first of tracks 1 to 4 that has one.
- **No loop:** the take under the tape head on the selected track, or the nearest take on that track.
- At most 95 seconds, from the start of the loop or the take.
- Tracks 1 to 4. With `8 tracks` installed, a selected track 5 to 8 is refused (TRACKS 1 TO 4) unless a loop is on.

### What it sets

- **The tempo**, through TE's own setter, rounded as TE rounds it.
- **The sync mode**, from FREE to BEAT MATCH, through TE's own setter. MIDI SYNC and PO SYNC stay as they are.
- **Bar 1:** the loop's start, or with no loop the first beat it heard. The clicks then fall on the recorded beats, and the accent on the first of them. With `REWRITE TAPE`, by moving the recording onto TE's grid; without it, by shifting the metronome alone.
- **It never changes the tape's speed or the tape's sound.** `REWRITE TAPE` copies the audio sample for sample to a new place on the tape; nothing is resampled, nothing is cut.

With a loop, the tempo is the one at which a whole number of bars fills the loop exactly. The pack hears which number of bars fits the playing, and the knob steps through the others. A bar is a bar of the tape's meter when meter is installed (3/4, 7/8 ...), else 4/4.

## REWRITE TAPE: the recording moved onto TE's grid

TE counts bars from the tape's start: its bar lines, the bar steps, its snaps, MIDI song position, and the grids of other packs (`markers`, `lanes`). After a snap, the first beat of your take usually falls somewhere between two of those lines. `REWRITE TAPE` moves the whole recording by less than a bar so that it lands on one. Then everything counts bars from the same place, and the metronome needs no shift.

- **What moves:** every track (1 to 4, and 5 to 8 with `8 tracks`), every clip, and the loop's points. The audio is copied sample for sample into free space on the tape.
- **Which way:** later or earlier, whichever is shorter and keeps every clip, and a loop that is on, inside the tape. If neither fits, it says `CAN'T MOVE / NO ROOM`; nothing is cut, and bar 1 stays the metronome's.
- **While it moves:** `MOVING TAPE` with TE's red progress line. Any key cancels it, and the tape is as it was.
- **How long:** a short take moves in a second or two. A full tape is the most: a six-minute tape with all four tracks recorded takes about 2.3 minutes.
- **Undo:** TE's own. Hold the tape key and press `<<`: the move is one undo step, and bar 1 goes back with it. Redo (tape + `>>`) moves it again.
- **A power cut or a restart while it moves:** the move is written to the tape only at its end, in one step, after a journal (`user/pf/temposnap/journal.bin`). At the next start an unfinished move is either finished or left as it never began; the tape is never half moved.
- **Refused:** the tape playing, disk mode, a tape edit still running, too little free space on the tape (`TAPE IS FULL`), clips on tracks 5 to 8 without `8 tracks`, or another tape tool's journal waiting.

### What it says when it sets nothing

| Words | Why |
| --- | --- |
| STOP THE TAPE | The tape plays or records. It listens only to a stopped tape |
| NO SOUND HERE | No take on the track, or the take is silence |
| NO BEAT FOUND | Sound, but no steady pulse in it: noise, a hum, one held chord, a solo with no pulse |
| SHORT LOOP | No whole number of bars between 40 and 220 BPM fills the loop |
| TRACKS 1 TO 4 | Track 5 to 8 is selected and no loop is on |
| TAPE IS BUSY | The tape was being written or edited for four seconds |
| TAPE CHANGED | The tape was switched or edited while it listened |
| NO SNAP YET | Shift + click, and this tape has no snap to go back from |
| CAN'T MOVE / NO ROOM | `REWRITE TAPE`: no move of less than a bar keeps every clip inside the tape. The tempo is set; bar 1 is the metronome's |
| TAPE IS FULL | `REWRITE TAPE`: not enough free space on the tape for the copy |
| DISK MODE ON, NO TAPE, NO MEMORY, TAPE NOT READ | As they say |

## How it reads a tempo

`temposnap/snap_core.h` is the author's own code. The ideas are the published ones (Ellis 2007, Scheirer 1998, Davies and Plumbley 2007); no line of aubio or BTrack (GPL-3), librosa or madmom is in it.

1. The tape's frames go through two one-pole filters into three bands. Each band's size is summed over 256 frames (5.8 ms) and its log taken.
2. The onset strength is how much each band's log rises over 11.6 ms, summed. A rise under 1.5 dB counts as none, so a held note's own wavering is no onset.
3. Its autocorrelation, 16384 hops at most. For a loop it is taken round the loop, since the sound repeats.
4. Each tempo from 40 to 220 BPM gets a score: the autocorrelation at one, two, three and four beats and at half a beat, times a broad preference for tempos near 125. The best wins, then it is made finer on up to 16 beats.
5. With a loop, the same score for each whole number of bars.
6. Where the beats fall: the onsets, each weighted by how loud it is (low and middle sounds twice), summed by their place in the beat.

**It reads a beat between about 80 and 165 BPM.** Slower playing comes out doubled and faster halved. That is the same choice a person makes when counting, and one detent of the knob gives the other reading. **If the tempo is already set within 4 % of one of the readings, that reading wins:** tap or dial the tempo roughly first, and the snap makes it exact.

It needs at least eight onsets and a clear pulse. Otherwise it sets nothing. With a loop and no pulse heard, it still offers the number of bars nearest the tempo the tape has now, and says GUESS.

### How well, on a computer

The same text compiled for a computer, fed the tape's own 32-bit frames 4,096 at a time. GuitarSet's takes were played to a click, so the tempo in a take's name is the truth.

| Sound | Files | Within 1 BPM | An octave off (one or two detents away) | Wrong | No tempo |
| --- | ---: | ---: | ---: | ---: | ---: |
| Breakbeats made here (six patterns, 70 to 174 BPM, swing, a human's timing), as a loop | 84 | 65 (77 %) | 19 | 0 | 0 |
| The same as takes, with silence before and after | 84 | 64 (76 %) | 20 | 0 | 0 |
| The same takes, the tempo set within 3 % first | 84 | 84 (100 %) | 0 | 0 | 0 |
| Drum loops with the tempo in their name (Logic's Alchemy library), as a loop | 41 | 31 (76 %) | 10 | 0 | 0 |
| The same as takes | 41 | 28 (68 %) | 12 | 1 | 0 |
| The same, played 12 % faster and 11 % slower | 82 | 54 (66 %) | 26 | 2 | 0 |
| GuitarSet, comping (180 takes, 360 with the solos) | 180 | 125 (69 %) | 45 | 0 | 10 |
| GuitarSet comping, the tempo set within 3 % first | 90 | 80 (89 %) | 2 | 0 | 8 |
| GuitarSet, single-note solos | 180 | 97 (54 %) | 17 | 3 | 63 |
| GuitarSet, played 12 % faster and 16 % slower | 144 | 65 (45 %) | 39 | 1 | 39 |
| Silence, tape hiss, white and pink noise, a hum, a sweep, one held chord, one strum | 20 | - | - | 0 | 20 (all) |

- "An octave off" is half, double, two thirds, one and a half, four thirds: all but four thirds are on the knob.
- The hits are 0.00 to 0.19 BPM from the truth in the mean.
- The three "wrong" solos are 1.1 to 1.4 BPM off.
- Bar 1, on the 64 made takes read within 1 BPM: all 64 on the first beat played; 62 within 7 ms of it, 2 half a beat off (a pattern with half its kicks off the beat).

The pack's own build gives the computer's answers: three takes recorded in the emulator were read back from its disk and run through the computer's build. Tempo, sureness, hops and bar 1 were the same numbers. In a Blackfin simulator the detector's answers on eight made drums are the computer's too; `temposnap/tests/run_tests.sh` runs those eight on a computer.

## What follows bar 1, and what does not

| What | After `REWRITE TAPE` | Without it (the metronome's shift, as version 1) |
| --- | --- | --- |
| The metronome's clicks and its accent | Yes | Yes: the two places |
| TE's tape grid, the bar steps and snaps, lift and drop snap, MIDI song position | Yes | No: they count bars from the tape's start and can stand up to a bar off the clicks |
| Other packs' bar lines (`lanes`, `markers`) | Yes | No, unless they read `op1f_temposnap_origin` |
| Markers set before the move | **No:** they stay where they were, off by the move | - |
| The tempo, PLAY BPM, MIDI clock, sequencers, LFOs | The tempo: yes. Their phase is as stock | The same |
| An x/8 meter of `meter`'s | Yes | **Bar 1 is not moved.** meter clicks its eighth notes from the tape's own position. The tempo is set; the log says so |

`op1f_temposnap_origin` is offered to any pack: the metronome's shift in frames, 0 for a tape that was moved. Bar 1 falls wherever the tape's position plus the shift is a whole number of bars.

## What is kept with the tape

One member of the tape's own file, `tempo_snap`: the exact tempo, bar 1's place, and the tempo, the sync mode and bar 1 from before. TE's own file keeps a tenth of a BPM; over a 60 second loop a tenth is up to 75 ms. When a tape comes back and its tempo is the kept one rounded to a tenth, the pack sets the exact one again. If you changed the tempo since, it leaves the tempo alone and keeps bar 1.

That one call into the firmware runs in a start's path, so it counts its tries in `user/pf/temposnap/start.bin`. After two starts that did not get through it, the pack leaves it alone and says so in the log. A new snap clears the count.

## Risks and the way out

- **Three places of the firmware.** Two on the audio thread, both in the metronome: each replaces one load of the tape's position with the same load plus a shift (`temposnap/snap_places.s`, six instructions, no loop, no call). With no snap the shift is 0 and both give exactly the firmware's value. A mistake there would misplace or silence the click, not the tape's sound. The third is in TE's main loop (`0x8c0b2dc8`): an 8-byte load the loop makes on every pass, which ours makes after one step of a move in progress (nothing when no move runs).
- **The move** writes the tape the way the author's `speedlock` and `fit` packs do: only into chunks no undo step holds, reserved first; the switch under TE's own tape lock, behind TE's own undo snapshot, through TE's own block-map setters; TE's flush saves the files.
- They share no place with `meter`'s, nor with any other pack's profile the author could find. The main-loop place sits beside those of `speedlock`, `stretch` and `fit` (one instruction before `fit`'s call); they load together. The loader holds each to a checksum for OS 1.7.3, and leaves the pack out on any other firmware.
- **The setters** are TE's own (`0x8fc9eb40`, `0x8fc9f114`, `0x8fc9f07c`, `0x8c0c5028`, `0x8c0b6900`), called on the firmware's key thread from the knob's click, as TE's tempo screen calls them for its own knobs. TE's setter refuses a tempo outside 40 to 220; the pack never offers one.
- **Reading the tape**: TE's partition read, 16 KiB a call, four calls a frame, from the frame function, as other packs read the tape to draw it. Each call only while the disk's lock is free, TE's edit queue idle, the tape stopped and nothing waiting to be written. Listening writes nothing to the tape.
- If the unit misbehaves, **hold help while switching on** (no pack loads), then take `temposnap.pack` off.

## Install

You need open-field on the unit, on OS 1.7.3, with a base that keeps a pack's values with the tape (level 7). Version 2 runs on the author's unit with base 58; version 1 was tried with bases 50 and 51.

- **The install page** (once tempo snap is listed): open [the install page](https://lap0573.github.io/open-field/), tick **temposnap**, and apply.
- **By hand:** download `temposnap.pack`, put the unit in disk mode, copy the file into the folder `packs`, leave disk mode and restart.

To take it off, untick it on the install page, or delete `packs/temposnap.pack` in disk mode. The tempo stays what it was set to; the metronome's bar 1 goes back to the tape's start. A tape that was moved stays moved.

tempo snap writes a line to the unit's log at each start, one for each listening (`temposnap: heard ...` or `nothing set: ...`), one for each snap set or given back, and a few for each move (`plan`, `moved`).

If a pack ever acts up, hold the help key while you switch on: the unit starts without any packs, that one time.

## What was tested

### Version 2

- **On a unit:** the author's own OP-1 Field, with base 58 and 46 other packs, since 2026-12-07. It loaded with every pack and no fault in the log, and the author used it ("seems to be working"). That is everyday use, not a measured test.
- **In the emulator**, with this `temposnap.pack` (the same bytes as the unit's):
  - **The move:** a drum at 112.3 BPM whose first hit was on no bar line. Snap, `REWRITE TAPE?`, a click: the take's bar hit landed 1.4 ms from TE's own bar line, a marker set afterwards 1.8 ms from a hit, and 32 of 32 metronome clicks on the hits. Version 1 fails the same check.
  - **TE's undo and redo** take the move back and give it again, with bar 1 following.
  - **Power cuts:** nine cuts at chosen points of a move, then a start. Each tape was either as before the move or fully moved, never half.
  - **A full six-minute, four-track tape** moved in about 140 s at the unit's timing.
  - **A release soak** at the unit's timing with the author's 43-pack set: three segments of about 10 minutes, each starting from the disk the previous one left (a restart, with the snap kept with the tape). Every gesture of the README, `REWRITE TAPE` with a click, another key, or a key while it copies, and TE's undo and redo, mixed with takes, loops, playing, winding, lift and drop, other modes and `meter`'s meters. 9 tempos heard, 5 set, 4 given back; one move, its undo and redo; three moves cancelled mid-copy by a key, each giving back its chunks. No assert, no fault, no warning from the pack, nothing left out; the OS heap's free top flat within each segment. The emulator's sound checks flagged the same moments in a control run of the same input without tempo snap (line-input drum takes, and drum notes the emulator plays silent), so they come from the set and the emulator, not this pack. [QA.md](QA.md) has the numbers.

### Version 1

- **On a unit:** the author's own OP-1 Field, with base 50 and about 30 other packs, from 2026-12-01. It loaded with every pack, with no fault in the log; the popup, the listening and a refusal (`NO BEAT FOUND` on a take with no steady pulse) were seen there, and the author used it. That is everyday use, not a measured test: the measured tests ran in the emulator.
- **In an emulator** of the unit (the author's [op1emu](https://github.com/atticusmas/op1emu), running the unit's own firmware), with `temposnap.pack` itself and the author's packs:
  - **A breakbeat at 97.4 BPM**, no loop: `SNAP TO 97.4? STEADY`; the knob's readings 48.7, 64.9, 97.4, 146.1, 194.8; set; SONG BPM 97.4, BEAT MATCH.
  - **A low drum at 112.3 BPM**: set to 112.3; the tape played with the metronome: **24 of 24 clicks within 5 ms of a drum hit** in the unit's output.
  - **A loop of four bars** of it, the tape's tempo at 130: `SNAP TO 112.3? 4 BARS`; 5 BARS 140.4, 3 BARS 84.2; set; two passes of the loop with the metronome: 32 of 32 clicks within 2 ms of a hit, across the wrap.
  - **From FREE**: the snap sets BEAT MATCH with the tempo; the way back gives FREE again.
  - **With `lanes` and `markers`** beside it: the same, 24 of 24 clicks within 7 ms.
  - **With `meter`**: twelve beats in 3/4 read `4 BARS` at 112.3; fourteen beats in 7/8 read `4 BARS` at 112.3 with bar 1 left at the tape's start.
  - **Guitar** (GuitarSet, from the line input): a funk comp at 108 read 108.0 STEADY; a fingerstyle comp at 88 read 88.0 LOOSE; a single-note jazz solo read NO BEAT FOUND.
  - **A restart**: the tape's snap found, the exact tempo put back (try 1), bar 1 kept. Then shift + click: `BACK TO 130.0?`, and 130.
  - **Stock** (the base alone): the blue knob's click and press on the tempo screen, with and without shift, change no pixel and neither the tempo nor the mode.
  - a 35-minute soak with the author's 34 packs at the unit's timing, in three parts with a restart between each (the snap and bar 1 found again with the tape at each start): every gesture, mixed with takes, loops set and switched, the tape played and wound, tracks, lift and drop, TE's tempo and sync knobs and `meter`'s meters. 17 tempos heard, 6 set, 4 given back; no fault and no warning of the pack's. the same input without the pack had about as many late audio blocks (12 against 15), at the same moments while the two runs went alike: they are the set's own;
  - an empty tape, a loop over silence, an 81-second loop, a very short loop and the tape running, each answered as the table above says; and a breakbeat heard and set on base 51;
  - Earlier, with the same file: two idle soaks of 75 minutes at the unit's timing, stopped and playing a loop with the metronome: the heap and the frame's cost flat, no late audio block, the clicks still within 1 ms of the drum after 75 minutes.
- **On a computer:** the detector, as the table above says; `temposnap/tests/run_tests.sh` runs its arithmetic checks and eight made drums.

[QA.md](QA.md) has the details.

## Known limits

- **Markers set before a move do not follow it:** `markers` has no way for another pack to move them, so each stays where it was, off by the move. Set markers after the snap.
- **A full tape takes about 2.3 minutes to move** (six minutes, all four tracks). The unit stays usable meanwhile, but any key cancels the move.
- Without `REWRITE TAPE` (the question declined, or `CAN'T MOVE`), TE's grid, the bar steps and the snaps do not follow bar 1, as in version 1; and an x/8 meter of `meter`'s keeps bar 1 at the tape's start.
- Tracks 5 to 8 of `8 tracks` are not listened to (they are moved).
- It hears one tempo for the whole stretch. A take that speeds up or slows down gets its average.
- TE's undo takes back a move, not a snap's tempo; shift + click gives the tempo back.
- Tapes snapped by version 1 keep their metronome shift; a new snap offers the move.
- tempo snap changes three places of the firmware. Another pack that changes one of the same places cannot load beside it: the loader leaves one of them out. No listed pack is known to clash.

## Size

| | |
| --- | --- |
| `temposnap.pack` | 65,833 bytes, version 2 |
| SHA-256 | `2874e93d7225fef21ef764703ca9d92f03825dca7c5253209f4f36c240050e23` |
| Pack room on the unit | 65,232 bytes (body 45,588 + lists 19,644) |
| Working memory | 658,304 bytes, asked of the base at the start |
| Places of the firmware changed | 3 |

The pack carries no table of samples and no picture of the device: the popup is put together on the unit from its own `delete_popup.svg`, `tempo.svg` and `tapebrowser.svg` (2,109 bytes made from 505 bytes of instructions; `tools/temposnap_picture.py` makes them).

## For pack authors

`op1f_temposnap_origin` is offered to any pack: the metronome's shift, in frames. Bar 1 falls wherever the tape's position plus the shift is a whole number of bars. A pack that draws bar lines can read it to follow a snap.

## Building

[BUILDING.md](BUILDING.md) says how. In short, with open-field cloned beside this repository:

```bash
python -I build.py --open-field ../open-field
```

## Credit

open-field, its base, its loader and its build tools are Faust's ([LaP0573/open-field](https://github.com/LaP0573/open-field), MIT). `build.py` is adapted from the build of Faust's [open-field-packs](https://github.com/LaP0573/open-field-packs) (MIT). The detector follows published ideas (Ellis 2007, Scheirer 1998, Davies and Plumbley 2007); its code is the author's own. The guitar takes used to measure it are GuitarSet's (CC BY 4.0); none is in this repository.

## License

MIT: see [LICENSE](LICENSE).

Not affiliated with Teenage Engineering. "OP-1" and "OP-1 Field" are Teenage Engineering's names, used here only to say which instrument tempo snap runs on. No Teenage Engineering firmware, firmware bytes or unit files are in this repository or in `temposnap.pack`. The popup is made on the unit from its own pictures by picture instructions: the pack carries no picture or letter of TE's. The screenshots in `shots/` are pictures of the unit's screen with tempo snap on it.
