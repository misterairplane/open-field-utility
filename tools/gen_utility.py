#!/usr/bin/env python3
"""Make utility's generated sources from nothing but arithmetic: its tables, its artwork and its page.

    python3 -I tools/gen_utility.py

Writes:
  utility/utility_tables.h   the gain law (a mantissa and a shift for each of the 1051 gain steps) and the bass mono
                             crossover's coefficients for every hertz from 50 to 500
  utility/utility_art.h      small tables for the picture: logarithms and powers of two, and sines
  utility/utility.svg.make   the page: the head and the foot of the unit's own tempo.svg around places for the
                             labels and values in the unit's letters (op1f_text_set)
  utility/utility_face.h     the ids of those places, their alignment and their anchors

Standard library only.
"""

import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "utility")
FS = 44100.0

# ---------------------------------------------------------------- the gain law
# The orange knob's value u is 0 to 1050, 700 the middle and 0 dB, a tenth of a dB a step all the way, so that a detent
# (10) is always 1 dB and a fine step 0.1 dB, as Ableton's:
#   u 1..1050   dB = (u - 700) / 10           (-69.9 dB .. +35 dB)
#   u 0         -inf: silence
GAIN_TOP, GAIN_MID = 1050, 700


def gain_of(u):
    if u <= 0:
        return 0.0
    return 10 ** ((u - GAIN_MID) / 200.0)


def mant_exp(g):
    if g == 0:
        return 0, 0
    m, e = math.frexp(g)              # g = m * 2^e, m in [0.5, 1)
    q = int(round(m * 2 ** 31))
    if q >= 2 ** 31:
        q, e = 2 ** 30, e + 1
    return q, e


def tables():
    out = ["// Made by tools/gen_utility.py: never edit by hand.", "#pragma once", ""]
    ms, es = zip(*[mant_exp(gain_of(u)) for u in range(GAIN_TOP + 1)])
    out.append("// The gain of each orange step u (0 to %d): GAIN_M[u] x 2^GAIN_E[u], GAIN_M in Q31 within [0.5, 1)." % GAIN_TOP)
    out.append("enum { GAIN_TOP = %d, GAIN_MID = %d };" % (GAIN_TOP, GAIN_MID))
    out.append("static const int GAIN_M[%d] = {%s};" % (GAIN_TOP + 1, ", ".join(str(m) for m in ms)))
    out.append("static const signed char GAIN_E[%d] = {%s};" % (GAIN_TOP + 1, ", ".join(str(e) for e in es)))
    # bass mono: two Butterworth high passes of the side in a row (24 dB an octave, Linkwitz-Riley's slope), each a
    # state-variable filter of the trapezoid kind: g = tan(pi f / fs), h = 1 / (1 + sqrt2 g + g^2)
    gs, hs = [], []
    for f in range(50, 501):
        g = math.tan(math.pi * f / FS)
        h = 1.0 / (1.0 + math.sqrt(2) * g + g * g)
        gs.append(int(round(g * 2 ** 31)))
        hs.append(min(2 ** 31 - 1, int(round(h * 2 ** 31))))
    out.append("// The crossover at f Hz (50 to 500): SVF_G[f - 50] = tan(pi f / 44100) and SVF_H = 1 / (1 + sqrt2 g + g^2), Q31.")
    out.append("enum { FREQ_LOW = 50, FREQ_HIGH = 500 };")
    out.append("static const int SVF_G[451] = {%s};" % ", ".join(str(g) for g in gs))
    out.append("static const int SVF_H[451] = {%s};" % ", ".join(str(h) for h in hs))
    out.append("static const int SQRT2_Q30 = %d;" % int(round(math.sqrt(2) * 2 ** 30)))
    # the DC filter: a one-pole high pass at 5 Hz
    out.append("static const int DC_K = %d;   // 1 - exp(-2 pi 5 / 44100), Q31" % int(round((1 - math.exp(-2 * math.pi * 5 / FS)) * 2 ** 31)))
    return "\n".join(out) + "\n"


# ---------------------------------------------------------------- tables for the picture

def art():
    out = ["// Made by tools/gen_utility.py: never edit by hand. Tables for the page's picture.", "#pragma once", ""]
    # -log2 of e in 1/256ths of its range (e 0 the first, Q12), and 2^-f for f 0..1 in 1/256ths, Q16
    out.append("static const unsigned short NLOG2[257] = {%s};" % ", ".join(
        str(min(65535, int(round(-math.log2(max(i, 0.25) / 256.0) * 4096)))) for i in range(257)))
    out.append("static const unsigned short EXP2N[257] = {%s};" % ", ".join(
        str(min(65535, int(round(2 ** (-i / 256.0) * 65535)))) for i in range(257)))
    # sin of whole degrees 0..90, Q14
    out.append("static const short SIN_Q14[91] = {%s};" % ", ".join(str(int(round(math.sin(math.radians(d)) * 16384))) for d in range(91)))
    out += badge()
    return "\n".join(out) + "\n"


# The FX OFF notice's badge: "F" and "X" drawn from bars (1.8 px) and strokes (2 px), as a cover of 0..255 a pixel, 16 x 16 samples each.
BADGE_X, BADGE_Y, BADGE_W, BADGE_H = 130, 103, 26, 17
BADGE_BARS = [(132.1, 105.0, 134.0, 118.9), (132.1, 105.0, 140.8, 106.8), (132.1, 111.2, 140.1, 113.0)]   # x0 y0 x1 y1
BADGE_STROKES = [((144.0, 104.9), (153.45, 118.8)), ((153.15, 104.9), (143.63, 118.8))]   
BADGE_PEN = 2.0


def badge():
    def inside(x, y):
        if any(a <= x < c and b <= y < d for a, b, c, d in BADGE_BARS):
            return True
        for (ax, ay), (bx, by) in BADGE_STROKES:
            if not (ay <= y < by):
                continue
            t = (y - ay) / (by - ay)
            cx = ax + (bx - ax) * t
            dx, dy = bx - ax, by - ay
            half = BADGE_PEN / 2 * math.hypot(dx, dy) / dy     # the pen's half width, across the row
            if abs(x - cx) <= half:
                return True
        return False
    cover = []
    for y in range(BADGE_H):
        for x in range(BADGE_W):
            n = sum(inside(BADGE_X + x + (i + 0.5) / 16, BADGE_Y + y + (j + 0.5) / 16) for j in range(16) for i in range(16))
            cover.append(min(255, n))
    return ["enum { BADGE_X = %d, BADGE_Y = %d, BADGE_W = %d, BADGE_H = %d };" % (BADGE_X, BADGE_Y, BADGE_W, BADGE_H),
            "static const unsigned char BADGE[BADGE_W * BADGE_H] = {%s};" % ", ".join(map(str, cover))]


# ---------------------------------------------------------------- the page
BLUE, OCHRE, GREY, ORANGE = "#4C7DA8", "#AD8959", "#A2A4A6", "#FF3710"
LIGHT, DARK, DIMBLUE, DIMGREY = "#CDD0C2", "#5B6670", "#2E4A66", "#5B6670"
DIMOCHRE, DIMLIGHT = "#3A2E1F", "#3A4249"     # bass mono switched off: well down from its lit colours
PURPLE = "#522D4A"                 # the FX OFF notice's purple
# The page's texts, in the unit's letters: a small label over each value, the left
# column's centred over x 44 (pan, over its dial) or from x 12, the right column's ending at x 468; the values big and
# thin under them (labels 10 px tall at y 15 and 127, values 37 px at y 35 and 148). The unit's letters
# take their size from the placeholder's stroke: 15 px long makes the usual size. Each placeholder stands at the
# page's corner and the pack moves and aligns its text there (op1f_move, op1f_text_width).
LBL, NUM = 0.70, 2.45              # the labels' size and the values', against the unit's 15 px letters
LBL_PEN, NUM_PEN = 1.3, 1.25       # their strokes, pixels as shown
PLACES = [
    # id, colour, anchor x, top, alignment, size, pen
    ("pn", BLUE, 44, 8, "c", LBL, LBL_PEN),           # "pan", over its dial
    ("wn", GREY, 468, 8, "r", LBL, LBL_PEN),          # "width"
    ("wv", LIGHT, 468, 29, "r", NUM, NUM_PEN),        # its value
    ("bm", OCHRE, 12, 123, "l", LBL, LBL_PEN),        # "bass mono", lit
    ("bmd", DIMOCHRE, 12, 123, "l", LBL, LBL_PEN),    # and dimmed
    ("fq", LIGHT, 12, 145, "l", NUM, NUM_PEN),        # its frequency, lit
    ("fqd", DIMLIGHT, 12, 145, "l", NUM, NUM_PEN),    # and dimmed
    ("hz", OCHRE, 12, 171, "l", LBL, LBL_PEN),        # "hz" after it (moved there by utility.cpp), lit
    ("hzd", DIMOCHRE, 12, 171, "l", LBL, LBL_PEN),    # and dimmed
    ("gn", ORANGE, 446, 123, "c", LBL, LBL_PEN),      # "gain", over its meter
    ("fxa", LIGHT, 235, 102, "l", 0.98, LBL_PEN),     # and "FX OFF" in its panel, a word at a time where the
    ("fxb", LIGHT, 270, 102, "l", 0.98, LBL_PEN),     # unit's stand (its space is narrower than the letters' own)
]

NOTICE_TEXTS = 2                   # the last two places are the notice's words, above its shapes


def darkened(colour):              # under the FX OFF notice: red to a half, green and blue to 5/8
    r, g, b = (int(colour[i:i + 2], 16) for i in (1, 3, 5))
    return "#%02X%02X%02X" % (r // 2, g * 5 // 8, b * 5 // 8)


# Each of the page's own texts has a twin in its colour darkened, which utility.cpp shows in its place while the
# effect is switched off (the texts are drawn over the whole document, so nothing laid over them could darken them).
PAGE_TEXTS = len(PLACES) - NOTICE_TEXTS
PLACES = PLACES[:PAGE_TEXTS] + [(p[0] + "o", darkened(p[1])) + p[2:] for p in PLACES[:PAGE_TEXTS]] + PLACES[PAGE_TEXTS:]

# The FX OFF notice, shown while the effect is switched off: a light frame with round corners, a purple square
# holding a light disc with a boxed "FX", and a black panel saying "FX OFF". Shapes only here, "FX OFF" in the unit's
# letters above them and the badge's "FX" drawn by utility.cpp (BADGE, above). Under it the page darkens: its texts
# by darkened twins, its box and what utility paints by utility.cpp. The shapes are one group, which utility.cpp
# shows while the effect is off.
NOTICE = [
    (107, 75, 266, 72, 8, "#1C1C1C"),      # a dark ring round the frame
    (108, 76, 264, 70, 7, LIGHT),          # the frame
    (113, 81, 60, 61, 5, PURPLE),          # the square
    (118, 86, 50, 50, 25, LIGHT),          # the disc
    (127, 100, 32, 23, 0, PURPLE),         # the box round "FX", 2 px
    (129, 102, 28, 19, 0, LIGHT),
    (180, 81, 186, 60, 8, "#000000"),      # the panel
]
NOTICE_SPAN = (107, 75, 266, 72, 8)        # the rows and columns the notice covers on the screen: utility paints round them
NOTICE_DY = -1                             # the unit draws a document's rectangles a row lower than placed

BOX = ("141", "4.25", "211.25", "211.5", "7", "#081C21")   # x, y, width, height, corner, colour: the page's box
HEAD = (b"from tempo.svg 43996 eb050950\n", 371)     # the unit's tempo.svg, its first 371 bytes: the svg's opening
FOOT = (43989, 7)                                    # and its last 7: </svg>


def page():
    def placeholder(pid, colour, x, y, align, size, pen):
        return '<g id="%s"><path fill="none" stroke="%s" stroke-width="%.2f" stroke-linecap="square" d="M0,%dV0"/></g>\n' % (
            pid, colour, pen, int(round(15 * size)))
    ids = [p[0] for p in PLACES]
    assert len(ids) == len(set(ids)) and all(len(i) <= 5 and "_x" not in i for i in ids)
    # the picture's box: drawn with the page, so the pack paints only what lies in it
    box = '<rect x="%s" y="%s" width="%s" height="%s" rx="%s" fill="%s"/>\n' % BOX
    notice = '<g id="fxn">' + "".join('<rect x="%d" y="%d" width="%d" height="%d" rx="%d" fill="%s"/>' % (x, y + NOTICE_DY, w, h, r, f) for x, y, w, h, r, f in NOTICE) + '</g>\n'
    page_places, notice_places = PLACES[:-NOTICE_TEXTS], PLACES[-NOTICE_TEXTS:]   # the page's texts and their twins
    literal = (box + "".join(placeholder(*p) for p in page_places) + notice +
               "".join(placeholder(*p) for p in notice_places)).encode("ascii")
    header = ["// Made by tools/gen_utility.py: never edit by hand. The places for text on utility's page, by id, and",
              "// each one's alignment (op1f_text_set's), and where the page's columns stand.", "#pragma once",
              "enum { %s, F_COUNT };" % ", ".join("F_" + p[0].upper() for p in PLACES),
              "enum { PAGE_TEXTS = %d };   // the page's own texts, then each one's darkened twin, then the notice's" % PAGE_TEXTS,
              "static const char F_ID[F_COUNT][6] = {%s};" % ", ".join('"%s"' % p[0] for p in PLACES),
              "static const unsigned char F_ALIGN[F_COUNT] = {%s};" % ", ".join(str("lcr".index(p[4])) for p in PLACES),
              "// each text's anchor: x, and its top",
              "static const short F_X[F_COUNT] = {%s};" % ", ".join(str(p[2]) for p in PLACES),
              "static const short F_Y[F_COUNT] = {%s};" % ", ".join(str(p[3]) for p in PLACES),
              "// the FX OFF notice's frame: x, y, width, height, corner (the page is darkened round it)",
              "enum { NOTICE_X = %d, NOTICE_Y = %d, NOTICE_W = %d, NOTICE_H = %d, NOTICE_R = %d };" % NOTICE_SPAN]
    size = HEAD[1] + len(literal) + FOOT[1]
    make = b"op1f picture 2\nsize %d\n" % size + HEAD[0] + b"c 0 0 %d\n" % HEAD[1]
    make += b"a %d\n" % len(literal) + literal + b"\n"
    make += b"c 0 %d %d\n" % FOOT
    return "\n".join(header) + "\n", make


def write(name, data):
    path = os.path.join(SRC, name)
    mode = "wb" if isinstance(data, bytes) else "w"
    with open(path, mode, **({} if mode == "wb" else {"encoding": "utf-8", "newline": "\n"})) as f:
        f.write(data)
    print("wrote", os.path.relpath(path), len(data), "bytes")


def main():
    write("utility_tables.h", tables())
    write("utility_art.h", art())
    face, make = page()
    write("utility_face.h", face)
    write("utility.svg.make", make)


if __name__ == "__main__":
    main()
