#!/usr/bin/env python3
"""tempo snap's popup: temposnap/temposnap-page.svg.make, from the unit's own pictures.

  OPEN_FIELD=<your open-field> python3 -I tools/temposnap_picture.py <your copy of content/display>

The instructions are of the second kind (open-field's docs/base.md): the unit puts the page together from its own
delete_popup.svg (the head, the black ground and TE's popup box: a light grey frame with an icon's place on the left
and a black field for two rows of words; and its tape icon's red square and light disc), tempo.svg (the BPM page's
big metronome, made 0.55 as large and moved onto the disc) and tapebrowser.svg (the red line of the tape list's erase,
TE's bar for a long tape operation, moved into the black field's second row inside a group of ours, ts_bar, which the
pack scales at run time from the line's left end). Two text placeholders of ours stand where TE's delete popup sets
its two rows of words; the words are set at run time in TE's own letters (op1f_text_set, centred). Nothing of the
unit's pictures is written into the instructions: only places in them, found here by the parts' names. Without a copy
of the unit's pictures the file is kept as it is. Never put the unit's pictures into this repository.

speedlock's popup is the model (open-field-speedlock's tools/speedlock_picture.py).
"""
import os
import re
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
PACK = os.path.join(os.path.dirname(HERE), "temposnap")
ROOT = os.environ.get("OPEN_FIELD") or os.path.join(os.path.dirname(os.path.dirname(HERE)), "open-field")   # open-field: its tools/picture_map.py
OUT = os.path.join(PACK, "temposnap-page.svg.make")

LIGHT = "#CDD0C2"                 # TE's popup words (delete_popup.svg's letters)
CENTRE_X = 272.5                  # the middle of delete_popup's black field (177.5 .. 367.5)
ROWS = (89.25 - 1.0, 114.35 - 1.0)   # op1f_text puts the letters' top stroke 1 px below the placeholder's y
ICON_SCALE = 550                  # the big metronome (x 203 .. 253, y 47.5 .. 130.3) made 27.5 x 45.5
ICON_CX, ICON_CY = 143.0, 110.25  # the disc's middle in delete_popup.svg
SRC_CX, SRC_CY = 228.0, 88.9      # the metronome's middle in tempo.svg
BAR_SCALE = 782                   # tapebrowser's erase line (x 131.7 .. 349.2, y 135.4) to x 187.5 .. 357.6 in 1000ths
BAR_LEFT, BAR_Y = 187.5, 120.85   # its left end, and row 2's middle (113.35 .. 128.35)


def element_span(text, start):
    """The bytes of the element whose tag starts at `start`, through its matching end tag."""
    depth = 0
    for m in re.compile(r"<(/?)g\b[^>]*?(/?)>").finditer(text, start):
        if m.group(2):
            continue
        depth += -1 if m.group(1) else 1
        if depth == 0:
            return start, m.end()
    raise SystemExit("no end to the group at %d" % start)


def fmt(v):
    return ("%.2f" % v).rstrip("0").rstrip(".")


def main():
    display = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("UNIT_DISPLAY", "")
    paths = [os.path.join(display, n) for n in ("delete_popup.svg", "tempo.svg", "tapebrowser.svg")]
    if not all(os.path.isfile(p) for p in paths):
        print("no unit pictures in %s: %s kept as it is" % (display, OUT))
        return 0
    dbytes, tbytes, bbytes = (open(p, "rb").read() for p in paths)
    dtext, ttext, btext = (b.decode("latin-1") for b in (dbytes, tbytes, bbytes))
    # delete_popup: from the start through its box's two paths, up to the first icon group (drum) inside the box
    box = dtext.index('<g id="save">')
    head_len = dtext.index('<g id="drum">', box)
    # delete_popup: its tape icon's group tag, red square and light disc, up to the reels (the group T)
    tape_at = dtext.index('<g id="tape">', box)
    tape_len = dtext.index('<g id="T">', tape_at) - tape_at
    # tempo.svg: the big metronome's group
    f0, f1 = element_span(ttext, ttext.index('<g id="freeicon"'))
    # tapebrowser: the erase's progress line, one tag
    l0 = btext.index('<line id="eraseprogress"'); l1 = btext.index("/>", l0) + 2
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    from picture_map import map_range
    idx = int(round(ICON_CX * 1000 - ICON_SCALE * SRC_CX)); idy = int(round(ICON_CY * 1000 - ICON_SCALE * SRC_CY))
    icon = bytes(map_range(tbytes[f0:f1], ICON_SCALE, idx, idy))
    bdx = int(round(BAR_LEFT * 1000 - BAR_SCALE * 131.7)); bdy = int(round(BAR_Y * 1000 - BAR_SCALE * 135.4))
    bar = bytes(map_range(bbytes[l0:l1], BAR_SCALE, bdx, bdy))
    close_icon = '\n</g>\n<g id="ts_bar">'            # the tape group's end, then our bar's group
    rows = "".join('\n<g id="ts_r%d"><path fill="none" stroke="%s" stroke-width="1.3" stroke-linecap="square" d="M%s,%sV%s"/></g>'
                   % (i + 1, LIGHT, CENTRE_X, fmt(y + 15.0), fmt(y)) for i, y in enumerate(ROWS))
    tail = "</g>" + rows + "\n</g>\n</svg>"            # the bar's group's end, the rows, the box's group's end
    size = head_len + tape_len + len(icon) + len(close_icon) + len(bar) + len(tail.encode("latin-1"))
    lines = [
        "op1f picture 2",
        "size %d" % size,
        "from delete_popup.svg %d %08x" % (len(dbytes), zlib.crc32(dbytes)),
        "from tempo.svg %d %08x" % (len(tbytes), zlib.crc32(tbytes)),
        "from tapebrowser.svg %d %08x" % (len(bbytes), zlib.crc32(bbytes)),
        "c 0 0 %d" % head_len,
        "c 0 %d %d" % (tape_at, tape_len),
        "m 1 %d %d %d %d %d" % (f0, f1 - f0, ICON_SCALE, idx, idy),
        "a %d" % len(close_icon),
    ]
    after = ["m 2 %d %d %d %d %d" % (l0, l1 - l0, BAR_SCALE, bdx, bdy), "a %d" % len(tail.encode("latin-1"))]
    with open(OUT, "wb") as f:
        f.write(("\n".join(lines) + "\n").encode("ascii") + close_icon.encode("ascii") + b"\n"
                + ("\n".join(after) + "\n").encode("ascii") + tail.encode("latin-1") + b"\n")
    print("%s: %d bytes made on the unit (%d + %d of delete_popup.svg, %d of tempo.svg made %d, %d of tapebrowser.svg, %d ours)"
          % (OUT, size, head_len, tape_len, f1 - f0, len(icon), l1 - l0, len(close_icon) + len(tail)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
