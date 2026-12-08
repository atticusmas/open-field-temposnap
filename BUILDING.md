# Building tempo snap

tempo snap is built the way any pack by anyone is built: with open-field's own tools, linker scripts and the base's card header, and nothing else of open-field. `open-field.json` names the commit of open-field they are taken from. tempo snap's own profile of OS 1.7.3 (its three places, each with its checksum) is `temposnap/profile.json`. The build needs no firmware file and reads none.

## What you need

- A checkout of [open-field](https://github.com/LaP0573/open-field) that has the commit `open-field.json` names (`78f9bd2dc6553b1faaefed79a88e6c3d2bca93cc`, on open-field's `main`). It does not have to stand at that commit: the build takes the files out of the checkout's history with `git archive`.
- The toolchain in that checkout's folder `open-xy/`. open-field's [docs/build.md](https://github.com/LaP0573/open-field/blob/main/docs/build.md) says how to get it. Or name another folder with `--open-xy`.
- Python 3.10 or later. The build uses the standard library only.

## Build

From this repository's folder, with open-field cloned beside it:

```bash
python -I build.py --open-field ../open-field
```

It builds into `out/` (the folder must be new or empty; name another with `--out`), and prints:

```
the same  temposnap.pack        65833 bytes  2874e93d7225fef21ef764703ca9d92f03825dca7c5253209f4f36c240050e23
room: 65232 bytes of pack room (body 45588 + lists 19644)
```

`the same` means the file came out byte for byte as `built.json` keeps it, and as `temposnap.pack` at the top of this repository is. It answers 0 then, 1 when the file differs, and 2 when it could not build. The full log of each step is `out/build.log`.

What it does:

1. Makes `out/work`: open-field's `tools/`, `linker/` and `module/build_r6e_card.h` at the named commit, a link to the toolchain, and a copy of `temposnap/`.
2. Makes the table of places again from `temposnap/profile.json` (`tools/table_build.py`) and holds it to its file in `temposnap/`.
3. Makes the directory of pictures again from `temposnap/recipe.json` (`tools/pack_build.py pictures`) and holds it to its file.
4. Makes the card again from `temposnap/recipe.json` (`tools/pack_build.py card`) and holds it to its file.
5. Builds the pack (`tools/pack_build.py build3`) and checks it (`tools/pack_build.py check`). A name the pack wants that no pack offers would leave it out on a unit, so that stops the build.
6. Holds the result to `built.json` and to `temposnap.pack`.

## The sources

| File | What |
| --- | --- |
| `temposnap/temposnap.cpp` | The pack: the popup, the knob, the tape's reading, TE's setters, the value kept with the tape, the metronome's shift, the move and its journal |
| `temposnap/snap_core.h` | The detector, with no address of the firmware in it |
| `temposnap/move_core.h` | The move onto TE's grid (version 2): the arithmetic of the bar, the offset and the way, with no address of the firmware in it |
| `temposnap/speedlock_core.h` | The tape-writing arithmetic shared with the author's speedlock pack |
| `temposnap/snap_places.s` | The three routines at the places of the firmware |
| `temposnap/profile.json` | The three places, each with its checksum for OS 1.7.3+0 and what ours does there |
| `temposnap/recipe.json` | The recipe: its card (level 7), its folder, its working memory, its kept value, its picture |
| `temposnap/temposnap-page.svg.make` | The popup's picture instructions |
| `temposnap/temposnap_table.s`, `temposnap_pictures.s`, `temposnap_card.s` | Made by open-field's tools from the profile and the recipe. Never edit them by hand |
| `temposnap/tests/` | Checks on a computer: `sh temposnap/tests/run_tests.sh` |
| `tools/temposnap_picture.py` | Makes `temposnap-page.svg.make` from a copy of your unit's pictures |

## The popup's picture

`temposnap/temposnap-page.svg.make` is the popup: instructions the unit follows to put the page together from its own `delete_popup.svg`, `tempo.svg` and `tapebrowser.svg`. Nothing of the unit's pictures is in it: only places in them, found by the parts' names. To make it again after a change to `tools/temposnap_picture.py`:

```bash
OPEN_FIELD=../open-field python3 -I tools/temposnap_picture.py <your copy of content/display>
```

Never put the unit's pictures, or the picture made from them, into this repository.

## Changing tempo snap

1. Change the source in `temposnap/`.
2. Give the pack a higher `version` in `temposnap/recipe.json`.
3. Make the made files again, in a scratch folder outside this repository, and copy them back:

   ```bash
   mkdir -p /tmp/temposnap-made && cd /tmp/temposnap-made
   git -C <your open-field> archive 78f9bd2dc6553b1faaefed79a88e6c3d2bca93cc tools | tar -x
   cp -R <this repository>/temposnap temposnap
   python -I tools/table_build.py --profile temposnap/profile.json --all
   python -I tools/pack_build.py pictures --recipe temposnap/recipe.json --out temposnap/temposnap_pictures.s
   python -I tools/pack_build.py card --recipe temposnap/recipe.json --out temposnap/temposnap_card.s
   cp temposnap/temposnap_table.s temposnap/temposnap_pictures.s temposnap/temposnap_card.s <this repository>/temposnap/
   ```

4. Build and keep the result (this writes `built.json` and `temposnap.pack` anew):

   ```bash
   python -I build.py --open-field ../open-field --out out-new --update
   ```

Never edit `built.json` by hand.

A new place in the firmware takes its checksum from open-field's `tools/place_sum.py`, run on your own copy of OS 1.7.3+0's file. The firmware's bytes never go into the profile or anywhere in this repository.

A build on a computer is not a try on a unit. The README says what was tried where.
