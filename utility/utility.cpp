// utility: gain, pan, width and bass mono for any sound, the master or a wagon of fx train: an open-field pack of
// level 10, one effect ask. The sound work is utility_dsp.h's.
//
// The knobs, on its page (T3):
//   blue    pan, 50 l to 50 r (centre), its dial top left; its click goes back to the centre
//   ochre   bass mono's frequency, 50 to 500 Hz (120), bottom left; its click switches bass mono on and off
//   grey    width, 0 to 200 % (100), top right; its click steps through 0, 100 and 200 %. 200 % is Ableton's 400 %
//   red     gain, -inf to +35 dB (0 dB), bottom right, 1 dB a detent (0.1 with shift) down to -70 dB, then -inf; its
//           click goes back to 0 dB
// With shift held, a knob moves in fine steps (0.1, 1 Hz, 0.1 dB) instead of coarse ones (1, 5 Hz, 1 dB); width moves
// 1 % either way. The bass mono switch is a more value (base 65), kept with the sound, or in a wagon's own settings.
//
// In the middle of the page, a box with the stereo field of the output; round it each value's label and figures.
#include "build_r6e_card.h"
#include "utility_dsp.h"
#include "utility_art.h"
#include "utility_face.h"

extern "C" const Op1fCard op1f_card_utility OP1F_NAMED("op1f_card_utility");

enum { ASK = 0, BLOCK_LEVEL_8 = 44, FRAME_LEVEL_4 = 40, FRAMES = 64, KNOBS = 4, KEY_CLICK0 = 54 };
enum { M_BASS = 0, M_DC = 1, MORE = 2 };                                // the more values
enum { HOSTED = 64, PLACES = 96 };

// ---------------------------------------------------------------- the switches of the places that are wagons

// For a wagon (place 32 + n) the switches and the width a snap left, as its settings hold them: written by the frame
// function, read by `process`. Bits 0..1 the switches.
static volatile u32 hosted_word[HOSTED];
static volatile u32 hosted_seen[2];              // `process` sets bit n when wagon n plays: its settings are read
static volatile u32 hosted_fresh[2];             // and when it starts anew: read at once

// ---------------------------------------------------------------- the sound, on the audio thread

// What the page's place puts out, for the page's vectorscope: the top 16 bits of each side, in a ring
enum { TAP_N = 2048 };
static short tap_l[TAP_N], tap_r[TAP_N];
static volatile u32 tap_w;                       // samples written, counted
static volatile u32 shown_where, shown_how;

extern "C" void utility_process(const Op1fEffectBlock* now) OP1F_NAMED("utility_process");
extern "C" void utility_process(const Op1fEffectBlock* now) {
    if (now->bytes < (u32)BLOCK_LEVEL_8 || now->state == 0) return;
    u32 place = now->place, sw = 0;
    if (place >= (u32)OP1F_PLACE_HOSTED) {
        u32 n = (place - (u32)OP1F_PLACE_HOSTED) & (HOSTED - 1u);
        sw = hosted_word[n] & (u32)SW_BASS;      // the DC filter is not offered
        u32 bit = 1u << (n & 31u);
        hosted_seen[n >> 5] = hosted_seen[n >> 5] | bit;
        if (now->fresh) hosted_fresh[n >> 5] = hosted_fresh[n >> 5] | bit;
    } else {
        unsigned count;
        const int* more = op1f_more_of_effect(now, &count);
        if (more != 0 && count >= (unsigned)MORE) sw = more[M_BASS] ? (u32)SW_BASS : 0u;   // the DC filter is not offered
    }
    u32 frames = now->frames > (u32)FRAMES ? (u32)FRAMES : now->frames;
    int v[KNOBS];
    for (int k = 0; k < KNOBS; ++k) v[k] = units_of(k, now->values[k]);
    util_block(now->left, now->right, frames, v, sw, (UtilState*)now->state, now->fresh ? 1 : 0);
    if (place == shown_where && (shown_how & (u32)OP1F_SHOWN_UP)) {
        u32 w = tap_w;
        for (u32 i = 0; i < frames; ++i) {
            tap_l[(w + i) & (TAP_N - 1u)] = (short)(now->left[i] >> 16);
            tap_r[(w + i) & (TAP_N - 1u)] = (short)(now->right[i] >> 16);
        }
        tap_w = w + frames;
    }
}

// ---------------------------------------------------------------- keys and knobs, on the key thread

static volatile int turned[2][KNOBS];            // [fine][knob]: the turns taken, in 1024ths of a step
static volatile u32 clicked[KNOBS];              // the clicks taken, counted

extern "C" void utility_shown(unsigned where, unsigned how) OP1F_NAMED("utility_shown");
extern "C" void utility_shown(unsigned where, unsigned how) {
    shown_where = where;
    shown_how = how;
}

extern "C" int utility_input(const Op1fInput* e) OP1F_NAMED("utility_input");
extern "C" int utility_input(const Op1fInput* e) {
    if (e->bytes < 36u || !e->mine || !(shown_how & (u32)OP1F_SHOWN_UP)) return 0;
    u32 key = e->key, what = e->what;
    if (what == (u32)OP1F_TURN) {
        if (key >= (u32)KNOBS) return 0;
        u32 fine = e->shift ? 1u : 0u;
        turned[fine][key] = turned[fine][key] + e->turn;   // 1024 a detent: two detents taken at once come as 2048
        return 1;
    }
    if (key < (u32)KEY_CLICK0 || key >= (u32)(KEY_CLICK0 + KNOBS)) return 0;
    if (what == (u32)OP1F_DOWN || what == (u32)OP1F_DOWN_SHIFT) clicked[key - KEY_CLICK0] = clicked[key - KEY_CLICK0] + 1u;
    return 1;                                     // the click's up too
}

// ---------------------------------------------------------------- the page, on the display thread

static const unsigned C_BLUE = OP1F_COLOUR(0x4c, 0x7d, 0xa8), C_DIMBLUE = OP1F_COLOUR(0x2e, 0x4a, 0x66);
static const unsigned C_OCHRE = OP1F_COLOUR(0xad, 0x89, 0x59), C_GREY = OP1F_COLOUR(0xa2, 0xa4, 0xa6);
static const unsigned C_ORANGE = OP1F_COLOUR(0xff, 0x37, 0x10), C_LIGHT = OP1F_COLOUR(0xcd, 0xd0, 0xc2);
static const unsigned C_DARK = OP1F_COLOUR(0x5b, 0x66, 0x70), C_DARK2 = OP1F_COLOUR(0x2c, 0x31, 0x36);
static const char LOG_FILE[] = "../src/main/utility.cpp";

// The steps of each knob, coarse and fine, in the value's own numbers.
static const int STEP[2][KNOBS] = { { 10, 5, 10, 10 }, { 1, 1, 10, 1 } };   // width in whole percent
static const int LOW[KNOBS] = { -BALANCE_TOP, FREQ_LOW, 0, 0 }, HIGH[KNOBS] = { BALANCE_TOP, FREQ_HIGH, WIDTH_TOP, GAIN_TOP };

static struct {
    void* doc;
    u32 stood, said_stand, said_text;
    int taken[2][KNOBS];
    u32 clicks_taken[KNOBS];
    char want[F_COUNT][16];
    char given[F_COUNT][16];                     // each text as last handed to the base
    u32 given_ok;
    u32 frame, sig;
    u32 notice;                                  // the notice's shapes as shown: 0 not yet set, 1 hidden, 2 shown
} ui;

// ---- the switches, wherever the place keeps them

static int hosted_read(u32 n) {
    char t[24];
    u32 word = 0;
    if (op1f_value_get(&op1f_card_utility, (unsigned)OP1F_KEEP_HOSTED, n, "u", t, sizeof t) > 0) {
        u32 v = 0;
        for (u32 i = 0; t[i] >= '0' && t[i] <= '9' && i < 12u; ++i) v = v * 10u + (u32)(t[i] - '0');
        word = v;
    }
    hosted_word[n] = word;
    return 0;
}

static void hosted_write(u32 n, u32 word) {
    hosted_word[n] = word;
    char t[12];
    static const u32 POW[10] = { 1000000000u, 100000000u, 10000000u, 1000000u, 100000u, 10000u, 1000u, 100u, 10u, 1u };
    u32 at = 0, started = 0;
    for (u32 i = 0; i < 10u; ++i) {
        u32 q = 0;
        while (word >= POW[i]) { word -= POW[i]; ++q; }
        if (q || started || i == 9u) { t[at++] = (char)('0' + q); started = 1; }
    }
    t[at] = 0;
    op1f_value_set(&op1f_card_utility, (unsigned)OP1F_KEEP_HOSTED, n, "u", t);
}

struct Switches { u32 bass, dc; };

static Switches switches_of(u32 place) {
    Switches s = { 0, 0 };
    if (place >= (u32)OP1F_PLACE_HOSTED) {
        u32 w = hosted_word[(place - (u32)OP1F_PLACE_HOSTED) & (HOSTED - 1u)];
        s.bass = w & 1u; s.dc = (w >> 1) & 1u;
        return s;
    }
    int v = 0;
    if (op1f_more_get(&op1f_card_utility, ASK, place, M_BASS, &v) == 0) s.bass = v ? 1u : 0u;
    if (op1f_more_get(&op1f_card_utility, ASK, place, M_DC, &v) == 0) s.dc = v ? 1u : 0u;
    return s;
}

static void switches_set(u32 place, const Switches& s) {
    if (place >= (u32)OP1F_PLACE_HOSTED) {
        hosted_write((place - (u32)OP1F_PLACE_HOSTED) & (HOSTED - 1u), s.bass | (s.dc << 1));
        return;
    }
    op1f_more_set(&op1f_card_utility, ASK, place, M_BASS, (int)s.bass);
    op1f_more_set(&op1f_card_utility, ASK, place, M_DC, (int)s.dc);
}

// ---- the knobs' turns and clicks

// A value set in the pack's own numbers, as the least knob word that reads as it.
static void set_units(u32 place, u32 k, int u) {
    op1f_param_set(&op1f_card_utility, ASK, place, k, word_of((int)k, u));
}

static void take_input(u32 place) {
    u32 any = 0;                                  // nothing turned or clicked: nothing read
    for (u32 k = 0; k < (u32)KNOBS; ++k)
        any |= (u32)(turned[0][k] - ui.taken[0][k]) | (u32)(turned[1][k] - ui.taken[1][k]) | (clicked[k] ^ ui.clicks_taken[k]);
    if (!any) return;
    int v[KNOBS];
    for (u32 k = 0; k < (u32)KNOBS; ++k)
        if (op1f_param_get(&op1f_card_utility, ASK, place, k, &v[k]) != 0) return; else v[k] = units_of((int)k, v[k]);
    for (u32 fine = 0; fine < 2u; ++fine)
        for (u32 k = 0; k < (u32)KNOBS; ++k) {
            int pending = turned[fine][k] - ui.taken[fine][k];
            int steps = pending >= 0 ? pending >> 10 : -((-pending) >> 10);
            if (!steps) continue;
            ui.taken[fine][k] += steps * 1024;
            int to = held_int(v[k] + steps * STEP[fine][k], LOW[k], HIGH[k]);
            if (!fine || k == (u32)V_WIDTH) {     // a coarse step lands on the coarse grid (5 or 10 apart); width on whole %
                int g = STEP[0][k], off = to - LOW[k];
                int q = (off * (g == 5 ? 13108 : 6554)) >> 16;      // off / g for off up to 5000, with no division
                int r = off - q * g;
                if (r) to -= steps > 0 ? r : r - g;
                to = held_int(to, LOW[k], HIGH[k]);
            }
            if (to != v[k]) { v[k] = to; set_units(place, k, to); }
        }
    for (u32 k = 0; k < (u32)KNOBS; ++k) {
        u32 n = clicked[k];
        if (n == ui.clicks_taken[k]) continue;
        u32 times = n - ui.clicks_taken[k];
        ui.clicks_taken[k] = n;
        if (k == (u32)V_GAIN) { set_units(place, V_GAIN, GAIN_MID); continue; }
        if (k == (u32)V_WIDTH) {                  // grey: the width through 0, 100 and 200 %, the next one up
            for (u32 t = 0; t < times; ++t) v[V_WIDTH] = v[V_WIDTH] < WIDTH_UNIT ? WIDTH_UNIT : v[V_WIDTH] < WIDTH_TOP ? WIDTH_TOP : 0;
            set_units(place, V_WIDTH, v[V_WIDTH]);
            continue;
        }
        if (k == (u32)V_BALANCE) { set_units(place, V_BALANCE, 0); continue; }   // blue: the pan to the middle
        if (!(times & 1u)) continue;              // an even count of clicks: as it was
        Switches s = switches_of(place);
        s.bass ^= 1u;                             // ochre: bass mono on and off
        switches_set(place, s);
    }
}

// ---- text

static u32 put_num(char* out, u32 at, int n) {        // a whole number, with no division
    if (n < 0) { out[at++] = '-'; n = -n; }
    char d[8];
    u32 k = 0;
    static const int TEN[5] = { 10000, 1000, 100, 10, 1 };
    u32 started = 0;
    for (u32 i = 0; i < 5u; ++i) {
        int q = 0;
        while (n >= TEN[i]) { n -= TEN[i]; ++q; }
        if (q || started || i == 4u) { d[k++] = (char)('0' + q); started = 1; }
    }
    for (u32 i = 0; i < k && at < 15u; ++i) out[at++] = d[i];
    out[at] = 0;
    return at;
}

static void set(u32 f, const char* t) { u32 i = 0; for (; t[i] && i < 15u; ++i) ui.want[f][i] = t[i]; ui.want[f][i] = 0; }

// ---- drawing: shapes of the pack's own, soft-edged, scaled as the page needs

static unsigned char scratch[48 * 48];           // one stroke of the dial at a time

static u32 udiv(u32 n, u32 d) {                  // n / d by shifts: the unit's code has no division
    if (!d) return 0xffffffffu;
    u32 q = 0, r = 0;
    for (int i = 31; i >= 0; --i) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    return q;
}

static u32 isqrt(u32 v) {                        // the whole square root
    u32 r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return r;
}

static int sin16(int a) {                        // sin in Q14 of a in 1/16ths of a degree, -2880 .. 2880
    int s = 1;
    if (a < 0) { a = -a; s = -1; }
    if (a > 1440) a = 2880 - a;
    int i = a >> 4, f = a & 15;
    int lo = SIN_Q14[i], hi = SIN_Q14[i < 90 ? i + 1 : 90];
    return s * (lo + (((hi - lo) * f) >> 4));
}
static int cos16(int a) { return sin16(a + 1440 > 2880 ? a + 1440 - 5760 : a + 1440); }

// A capsule: the segment from (ax, ay) to (bx, by) grown by r all round (a disc when the ends meet), all in 1/16ths
// of a pixel; its cover, a pixel wide at the edge, added into buf, bw x bh pixels with its top-left at (ox, oy).
static void capsule(unsigned char* buf, int bw, int bh, int ox, int oy, int ax, int ay, int bx, int by, int r) {
    int x0 = (((ax < bx ? ax : bx) - r - 8) >> 4) - ox, x1 = (((ax < bx ? bx : ax) + r + 8) >> 4) - ox;
    int y0 = (((ay < by ? ay : by) - r - 8) >> 4) - oy, y1 = (((ay < by ? by : ay) + r + 8) >> 4) - oy;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > bw - 1) x1 = bw - 1;
    if (y1 > bh - 1) y1 = bh - 1;
    int sx = bx - ax, sy = by - ay, l2 = sx * sx + sy * sy;
    u32 inv = l2 ? udiv(1u << 28, (u32)l2) : 0u;  // the nearest point's place along: dot x inv >> 16, in Q12
    int in2 = r > 8 ? (r - 8) * (r - 8) : -1, out2 = (r + 8) * (r + 8);
    for (int y = y0; y <= y1; ++y) {
        int py = ((y + oy) << 4) + 8;
        unsigned char* row = buf + y * bw;
        for (int x = x0; x <= x1; ++x) {
            int dx = ((x + ox) << 4) + 8 - ax, dy = py - ay;
            if (l2) {
                int dot = dx * sx + dy * sy;
                dot = dot < 0 ? 0 : dot > l2 ? l2 : dot;
                int t = (int)(((u32)dot * inv) >> 16);
                dx -= (sx * t) >> 12;
                dy -= (sy * t) >> 12;
            }
            int d2 = dx * dx + dy * dy;
            if (d2 >= out2) continue;
            int cov = 255;
            if (d2 > in2) {
                cov = ((r - (int)isqrt((u32)d2)) << 4) + 128;
                if (cov <= 0) continue;
                if (cov > 255) cov = 255;
            }
            int v = row[x] + cov;
            row[x] = (unsigned char)(v > 255 ? 255 : v);
        }
    }
}

// A capsule painted straight onto the page in one colour.
static void soft(void* c, int ax, int ay, int bx, int by, int r, unsigned colour) {
    int x0 = (((ax < bx ? ax : bx) - r) >> 4) - 1, y0 = (((ay < by ? ay : by) - r) >> 4) - 1;
    int x1 = (((ax < bx ? bx : ax) + r) >> 4) + 1, y1 = (((ay < by ? by : ay) + r) >> 4) + 1;
    int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (w > 48 || h > 48) return;
    for (int i = 0; i < w * h; ++i) scratch[i] = 0;
    capsule(scratch, w, h, x0, y0, ax, ay, bx, by, r);
    op1f_paint_mask(c, x0, y0, w, h, scratch, w, colour);
}

// ---- the texts: the unit's letters, each placed and aligned by the pack (its placeholder at the corner)

static int matrix[9];                            // filled a number at a time: an initialised array would call memset

enum { HZ_GAP = 5 };
static void place_text(u32 f) {
    void* node = op1f_text_node(ui.doc, F_ID[f]);
    if (!node) return;
    int w = op1f_text_width(ui.doc, F_ID[f]);  // laid out from the corner, at its size (its placeholder's stroke)
    if (w < 0) w = 0;
    int x = F_X[f] << 10;                        // 1024ths of a pixel
    u32 twin = f >= (u32)PAGE_TEXTS && f < 2u * (u32)PAGE_TEXTS ? (u32)PAGE_TEXTS : 0u, g = f - twin;
    if (g == (u32)F_HZ || g == (u32)F_HZD) {     // "hz" just after the frequency's figures
        int n = op1f_text_width(ui.doc, F_ID[(g == (u32)F_HZ ? F_FQ : F_FQD) + twin]);
        x += (n > 0 ? n + HZ_GAP : 0) << 10;
    }
    if (F_ALIGN[f] == 1) x -= w << 9;
    else if (F_ALIGN[f] == 2) x -= w << 10;
    matrix[0] = 1024; matrix[1] = 0; matrix[2] = 0; matrix[3] = 0; matrix[4] = 1024; matrix[5] = 0;
    matrix[6] = x; matrix[7] = F_Y[f] << 10; matrix[8] = 1024;
    op1f_move(node, matrix);
}

// ---- the picture: the stereo field as a radar draws it, in the page's box
//
// What utility puts out, left against right, turned 45 degrees: the middle (L + R) up, the side (R - L) across, so
// that mono is a thin shape straight up the middle, a panned sound one tilted toward its side, and wide stereo one
// that spreads sideways. Not every sample is drawn: in each of 72 directions the page keeps how far the sound
// reaches, and one closed line through those reaches is drawn 40 times a second; the lines before it fade as echoes
// (an eighth dimmer each take) over half a second. Behind it, black lines 2 px across: the middle, the left's and the
// right's lines, and the gate's circle. Sound at the peak on both sides reaches that circle: the square the two
// sides make is drawn round. The shape is scaled to 1.10 times its recent peak (as a goniometer's automatic gain, up
// to 36 dB), so that quiet sound fills the scope too; the gain's own mark is the meter.
//
// The samples come from `process` (the place on the page only) through a ring; the frame draws those come since its
// last. Drawn a band of rows at a time into pix and painted with op1f_paint_block, the box's colour left out.

enum { BX0 = 141, BX1 = 352, BY0 = 5, BY1 = 217, CW = BX1 - BX0, CH = BY1 - BY0, BAND = 42,
       SC_X = 246 - BX0, SC_Y16 = (111 - BY0) * 16, SC_R = 100,   // the middle (y 111.0, 1/16 px), the gate's radius px
       GLOW_HIT = 180, GLOW_KEEP = 224, SC_STEP = 2, GHOST = 2, GS = 212 };   // the beam's light a pixel, what a frame
       // keeps (Q8), samples taken a step; light of GHOST or less is dark but still to paint (once in each of the
       // display's two pictures); a row of light's length in memory (whole words)
enum { BG_R = 0x08, BG_G = 0x1c, BG_B = 0x21, BL_R = 0x4c, BL_G = 0x7d, BL_B = 0xa8, LI_R = 0xcd, LI_G = 0xd8,
       LI_B = 0xe4 };
static u32 pix_w[GS * BAND / 2];
static u32 glow_w[GS * CH / 4];
#define pix ((unsigned short*)pix_w)
#define glow ((unsigned char*)glow_w)
static unsigned char row_lit[CH];                // a row holds light
static unsigned char row_lo[CH], row_hi[CH];     // a row's lit span (lo .. hi - 1; empty when lo >= hi)
static unsigned short bg565;                     // the box's own colour
static unsigned short glut[256];                 // the light's colours
static unsigned char guide[CW * CH];            // the guides' cover of each pixel, 0 .. 255
static unsigned short guide_lut[256];            // their colour at each cover: black
static u32 tap_read;
static int scope_env = 1024;                     // the recent peak, of 32767: the trace is scaled to it

static void over(int* c, int R, int G, int B, int a) {
    c[0] += ((R - c[0]) * a) >> 8; c[1] += ((G - c[1]) * a) >> 8; c[2] += ((B - c[2]) * a) >> 8;
}
static unsigned short pack565(const int* c) { return (unsigned short)(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)); }

static void scope_init(void) {
    for (int i = 1; i < 256; ++i) {
        int c[3] = { BG_R, BG_G, BG_B };
        if (i < 96) over(c, BL_R, BL_G, BL_B, (i * 683) >> 8);
        else { over(c, BL_R, BL_G, BL_B, 256); over(c, LI_R, LI_G, LI_B, ((i - 96) * 412) >> 8); }
        glut[i] = pack565(c);
    }
    for (int a = 0; a < 256; ++a) {
        int g[3] = { BG_R, BG_G, BG_B };
        over(g, 0, 0, 0, a);
        unsigned short v = pack565(g);
        guide_lut[a] = a ? (v ? v : 0x0020) : 0;  // black, but not the key: 0 leaves the box's own colour
    }
    { int g[3] = { BG_R, BG_G, BG_B }; bg565 = pack565(g); }
    // the guides, black lines 2 px across: the middle up, the left's line
    // and the right's at 45 degrees above the middle, and the gate's circle
    int cx = SC_X * 16 + 8, cy = SC_Y16;
    for (int y = 0; y < CH; ++y)
        for (int x = 0; x < CW; ++x) {
            int dx = x * 16 + 8 - cx, dy = y * 16 + 8 - cy;
            int d = dx < 0 ? -dx : dx;
            if (dy <= 0) {
                int e = dx + dy, f = dx - dy;
                e = ((e < 0 ? -e : e) * 181) >> 8; f = ((f < 0 ? -f : f) * 181) >> 8;
                if (e < d) d = e;
                if (f < d) d = f;
            }
            int dd = dx * dx + dy * dy;          // the circle: a root only near it
            if (dd > (SC_R * 16 - 24) * (SC_R * 16 - 24) && dd < (SC_R * 16 + 24) * (SC_R * 16 + 24)) {
                int r = (int)isqrt((u32)dd) - SC_R * 16;
                r = r < 0 ? -r : r;
                if (r < d) d = r;
            }
            int a = (24 - d) * 16;
            a = a <= 0 ? 0 : a > 255 ? 255 : a;
            // within the box's rounded corners only (as drawn: x 141 .. 352.25, y 5.25 .. 216.75, corners 7)
            int px16 = (BX0 + x) * 16 + 8, py16 = (BY0 + y) * 16 + 8;
            int kx = px16 < 148 * 16 ? 148 * 16 - px16 : px16 > 345 * 16 + 4 ? px16 - (345 * 16 + 4) : 0;
            int ky = py16 < 12 * 16 + 4 ? 12 * 16 + 4 - py16 : py16 > 209 * 16 + 12 ? py16 - (209 * 16 + 12) : 0;
            int edge = py16 - (5 * 16 + 4) + 8;   // the box as drawn: its top edge at 5.25, its bottom at 216.75
            int e2 = (216 * 16 + 12) - py16 + 8;
            if (e2 < edge) edge = e2;
            if (edge < 16) a = edge <= 0 ? 0 : (a * edge) >> 4;
            if (kx && ky) {
                int out = (int)isqrt((u32)(kx * kx + ky * ky)) - 7 * 16;   // past the corner's arc, 1/16 px
                int cov = (8 - out) * 16;
                cov = cov <= 0 ? 0 : cov > 256 ? 256 : cov;
                a = (a * cov) >> 8;
            }
            guide[y * CW + x] = (unsigned char)a;
        }
    glut[0] = 0;
}

static int lit_now;
static unsigned short half_root[65];             // sqrt(x) for x 0.5 .. 1 in 64 steps, Q12
static inline int root_half(int a) {             // sqrt(1 - a^2 / 2), Q12, a Q12 within +-1
    int t = 4096 - ((a * a) >> 13) - 2048, k = t >> 5, f = t & 31;
    return k >= 64 ? half_root[64] : half_root[k] + (((half_root[k + 1] - half_root[k]) * f) >> 5);
}
enum { GATE = SC_R * 16 * 181 >> 8 };
static inline void lend(int x, int y, int a) {   // light the pixel x, y (box's own) to a, if it is dimmer: one brightness
    if ((unsigned)x >= (unsigned)CW || (unsigned)y >= (unsigned)CH) return;
    unsigned char* p = glow + y * GS + x;
    if (*p < a) *p = (unsigned char)a;
    if (!row_lit[y] || x < row_lo[y]) row_lo[y] = (unsigned char)x;
    if (!row_lit[y] || x >= row_hi[y]) row_hi[y] = (unsigned char)(x + 1);
    row_lit[y] = 1;
    lit_now = 1;
}

// The beam: a line from where it was to (xs, ys), 1/16 px, lit a pixel's step at a time, each step shared out over the
// 2 px wide with soft edges, all at the one brightness: only its age dims it
static int beam_x, beam_y, beam_on;
// The beam's steps a draw at most: loud, dense sound (a ball of long lines at full gain) would otherwise cost the
// display thread tens of milliseconds and stall the screen. Past it the beam moves on undrawn until the next draw.
enum { BEAM_BUDGET = 3000, SC_TAKE = 1536 };
static int beam_budget;
static void beam_to(int xs, int ys) {
    if (beam_on) {
        int dx = xs - beam_x, dy = ys - beam_y, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        int n = ((ax > ay ? ax : ay) >> 4) + 1;
        if (n > beam_budget) { beam_x = xs; beam_y = ys; beam_budget = 0; return; }
        beam_budget -= n;
        int sx = (int)udiv((u32)ax << 8, (u32)n), sy = (int)udiv((u32)ay << 8, (u32)n);   // a step, 1/4096 px
        if (dx < 0) sx = -sx;
        if (dy < 0) sy = -sy;
        int px = beam_x << 8, py = beam_y << 8;
        int xmaj = ax >= ay;
        for (int k = 0; k < n; ++k) {
            px += sx; py += sy;
            // a pixel a step along the long way; across it, the pixels a line 2 px wide covers: 16 - f, 16, f of 16
            int c = (xmaj ? py : px) >> 8, m = (xmaj ? px : py) >> 12, ci = c >> 4, f = c & 15;
            int a0 = (GLOW_HIT * (16 - f)) >> 4, a2 = (GLOW_HIT * f) >> 4;
            if (xmaj) { lend(m, ci - 1, a0); lend(m, ci, GLOW_HIT); lend(m, ci + 1, a2); }
            else { lend(ci - 1, m, a0); lend(ci, m, GLOW_HIT); lend(ci + 1, m, a2); }
        }
    }
    beam_x = xs; beam_y = ys; beam_on = 1;
}            // the gate's radius times sqrt(1/2), 1/16 px: turned 45 degrees

// The samples since the last frame (at most the ring's newest TAP_N / 2), into the light; the old light fades first.
// Returns whether anything is lit.
// The outline: the stereo field as a radar draws it. Around the middle, ANG directions (5 degrees apart); in each,
// how far out the sound reached since the last take (the farthest of its points in that direction), held against
// the outline's own reach, which rises half way to it and falls back 3/16 a take (40 a second). Drawn as one closed line through the
// ANG reaches, each smoothed a little with its two neighbours; the line of the take before fades within a few frames.
enum { ANG = 72, QN = 64 };
static short ang_c[ANG], ang_s[ANG];             // each direction's unit vector, Q14 (0: straight up, then clockwise)
static unsigned char ang_of[QN * QN];            // the direction of each cell of a 64 x 64 grid over the gate (4 px a cell)
static int reach[ANG], far2[ANG];                // the outline's reach (1/16 px), and this take's farthest (squared)
static void angles_init(void) {
    int c = 0, sn = -16384;                      // (x, y) = (0, -1): up; turned 5 degrees a step
    for (int k = 0; k < ANG; ++k) {
        ang_c[k] = (short)c; ang_s[k] = (short)sn;
        int c2 = (c * 16322 + sn * -1428) >> 14, s2 = (c * 1428 + sn * 16322) >> 14;
        c = c2; sn = s2;
    }
    for (int qy = 0; qy < QN; ++qy)
        for (int qx = 0; qx < QN; ++qx) {
            // the direction nearest the cell's: from the last cell's, a step at a time while a neighbour is nearer
            int x = qx * 64 + 32 - 2048, y = qy * 64 + 32 - 2048;
            int k = qx ? ang_of[qy * QN + qx - 1] : qy ? ang_of[(qy - 1) * QN] : 0;
            for (int moved = 1; moved;) {
                int kl = k ? k - 1 : ANG - 1, kr = k == ANG - 1 ? 0 : k + 1;
                int d = x * ang_c[k] + y * ang_s[k], dl = x * ang_c[kl] + y * ang_s[kl], dr = x * ang_c[kr] + y * ang_s[kr];
                moved = 0;
                if (dl > d && dl >= dr) { k = kl; moved = 1; }
                else if (dr > d) { k = kr; moved = 1; }
            }
            ang_of[qy * QN + qx] = (unsigned char)k;
        }
}
static int scope_take(void) {
    u32 w = tap_w, n = w - tap_read;
    if (n > (u32)SC_TAKE) n = (u32)SC_TAKE;    // at most the newest 1536: what came while the page was away is old
    n &= ~1u;
    int peak = 0;
    lit_now = 0;
    beam_budget = BEAM_BUDGET;
    if (!ang_c[0] && !ang_s[0]) angles_init();
    for (u32 i = w - n; i != w; i += 2u) {      // every second sample
        int l = tap_l[i & (TAP_N - 1u)], r = tap_r[i & (TAP_N - 1u)];
        if (l < 0) l = -l;
        if (r < 0) r = -r;
        if (l > peak) peak = l;
        if (r > peak) peak = r;
    }
    scope_env -= scope_env >> 6;                 // the peak held, falling about 1 dB every 8 takes
    if (peak > scope_env) scope_env = peak;
    if (scope_env < 512) scope_env = 512;
    int K = (int)udiv(4522u << 16, (u32)scope_env);   // a side at the peak: 1.10, Q12 (past 1 held at the gate)
    if (!half_root[0]) for (int k = 0; k <= 64; ++k) half_root[k] = (unsigned short)isqrt((u32)(2048 + 32 * k) << 12);
    for (u32 i = w - n; i != w; i += 2u) {
        int l = tap_l[i & (TAP_N - 1u)], r = tap_r[i & (TAP_N - 1u)];
        if ((u32)(l + 32) < 64u && (u32)(r + 32) < 64u) continue;   // below -60 dB: nothing to show
        int a = (l * K) >> 16, b = (r * K) >> 16;   // each side against the peak, Q12, within +-1
        a = a > 4096 ? 4096 : a < -4096 ? -4096 : a;
        b = b > 4096 ? 4096 : b < -4096 ? -4096 : b;
        // the gate: the square the two sides can fill, drawn round (u = a sqrt(1 - b^2 / 2), v = b sqrt(1 - a^2 / 2)),
        // so that sound held at full scale fills a circle, not a square; small sound is as it was
        int u = (a * root_half(b)) >> 12, v = (b * root_half(a)) >> 12;
        int px = ((v - u) * GATE) >> 12, py = -(((u + v) * GATE) >> 12);   // from the middle, 1/16 px
        int qx = (px + 2048) >> 6, qy = (py + 2048) >> 6;
        if ((unsigned)qx >= (unsigned)QN || (unsigned)qy >= (unsigned)QN) continue;
        int k = ang_of[qy * QN + qx], d2 = px * px + py * py;
        if (d2 > far2[k]) far2[k] = d2;
    }
    tap_read = w;
    int most = 0;
    for (int k = 0; k < ANG; ++k) {
        int f = (int)isqrt((u32)far2[k]);
        far2[k] = 0;
        reach[k] = f > reach[k] ? reach[k] + ((f - reach[k]) >> 1) : reach[k] - (reach[k] >> 3) - (reach[k] >> 4);   // up half way, down 3/16
        if (reach[k] > most) most = reach[k];
    }
    if (most < 16) return 0;                     // under a pixel all round: nothing to draw
    int cx = SC_X * 16 + 8, cy = SC_Y16, x0 = 0, y0 = 0;
    beam_on = 0;
    for (int k = 0; k <= ANG; ++k) {
        int j = k == ANG ? 0 : k, jl = j == 0 ? ANG - 1 : j - 1, jr = j == ANG - 1 ? 0 : j + 1;   // no division
        int jll = jl == 0 ? ANG - 1 : jl - 1, jrr = jr == ANG - 1 ? 0 : jr + 1;
        int d = (reach[jll] + 4 * reach[jl] + 6 * reach[j] + 4 * reach[jr] + reach[jrr]) >> 4;
        int x = cx + ((d * ang_c[j]) >> 14), y = cy + ((d * ang_s[j]) >> 14);
        if (k == 0) { x0 = x; y0 = y; }
        beam_to(k == ANG ? x0 : x, k == ANG ? y0 : y);
    }
    return lit_now;
}

// Each frame: the light paints itself and fades a step, in one pass over the rows that hold any. Only the pixels with
// light, or just gone dark, are painted (the rest are the key, so the picture keeps them): a held picture is two
// frames old, and a pixel gone dark is painted as the ground in each of the two. Four dark pixels at a time are passed
// over with one word. On a frame drawn whole (paint 0), the light was painted with the rest and only fades.
static void scope_pass(void* c, int paint, int fade) {
    if (!glut[1]) paint = 0;
    for (int y0 = 0; y0 < CH;) {
        if (!row_lit[y0]) { ++y0; continue; }
        int rows = 0, lo = GS, hi = 0;           // a band of rows with light, and the span that holds it
        while (y0 + rows < CH && row_lit[y0 + rows] && rows < BAND) {
            int y = y0 + rows++;
            if (row_lo[y] < lo) lo = row_lo[y];
            if (row_hi[y] > hi) hi = row_hi[y];
        }
        lo &= ~3;
        hi = (hi + 3) & ~3;
        if (hi > GS) hi = GS;
        int wd = hi - lo;
        for (int j = 0; j < rows; ++j) {
            int y = y0 + j, nlo = GS, nhi = 0;
            u32* gw = glow_w + ((y * GS + lo) >> 2);
            u32* ow = pix_w + ((j * wd) >> 1);
            const unsigned char* gd = guide + y * CW + lo;
            for (int k = 0; k < (wd >> 2); ++k) {
                if (!gw[k]) { ow[2 * k] = 0; ow[2 * k + 1] = 0; continue; }
                unsigned char* bq = (unsigned char*)(gw + k);
                unsigned short* o = (unsigned short*)(ow + 2 * k);
                for (int q = 0; q < 4; ++q) {
                    int v = bq[q];
                    if (!v) { o[q] = 0; continue; }
                    if (v > GHOST) {
                        o[q] = glut[v];
                        if (fade) { v = ((v * GLOW_KEEP) >> 8) - 1; if (v < GHOST) v = GHOST; }
                    } else {                             // dark: the ground, or a guide's line under it
                        int g = gd[4 * k + q];
                        o[q] = g ? guide_lut[g] : bg565;
                        if (fade) --v;
                    }
                    bq[q] = (unsigned char)v;
                }
                if (gw[k]) { if (nlo == GS) nlo = lo + 4 * k; nhi = lo + 4 * k + 4; }
            }
            row_lit[y] = (unsigned char)(nhi > 0);
            row_lo[y] = (unsigned char)nlo;
            row_hi[y] = (unsigned char)nhi;
        }
        if (paint && wd > 0) op1f_paint_block(c, BX0 + lo, BY0 + y0, (hi > CW ? CW : hi) - lo, rows, pix, wd, 0);
        y0 += rows;
    }
}

static void scope_paint(void* c) {
    if (!glut[1]) scope_init();
    for (int y0 = 0; y0 < CH; y0 += BAND) {
        int rows = CH - y0 < BAND ? CH - y0 : BAND;
        for (int j = 0; j < rows; ++j) {
            int y = y0 + j;
            unsigned short* out = pix + j * CW;
            const unsigned char* gd = guide + y * CW;   // the guides, under the light
            if (row_lit[y]) { const unsigned char* p = glow + y * GS; for (int x = 0; x < CW; ++x) out[x] = p[x] > GHOST ? glut[p[x]] : guide_lut[gd[x]]; }
            else for (int x = 0; x < CW; ++x) out[x] = guide_lut[gd[x]];
        }
        op1f_paint_block(c, BX0, BY0 + y0, CW, rows, pix, CW, 0);
    }
}

// Switched off: a colour darkened under the FX OFF notice (red to a half, green
// and blue to five eighths), two pixels of a word at a time.
static inline u32 dimmed2(u32 p) { return ((p >> 1) & 0x7BEF7BEFu) + ((p >> 3) & 0x00E300E3u); }

// A round corner's inset on a row `e` rows into it (0 .. r), for radius r: how many pixels of the row it leaves out.
static int corner_in(int r, int e) {
    int in = 0;
    if (e > 0) while (in < r && (r - in) * (r - in) + e * e > r * r) ++in;
    return in;
}

// Switched off: the box and its guides, darkened, on its rows above and below the FX OFF notice (which spans the
// box's width); its round corners left black as the page's.
static void scope_guides(void* c) {
    if (!glut[1]) scope_init();
    enum { BOX_R = 7 };
    static unsigned short guide_dim[256];        // the box's colour under each cover of the guides, darkened
    if (!guide_dim[0]) for (int g = 0; g < 256; ++g) guide_dim[g] = (unsigned short)dimmed2(g ? guide_lut[g] : bg565);
    const int part[2][2] = { { 0, NOTICE_Y - BY0 }, { NOTICE_Y + NOTICE_H - BY0, CH } };   // the rows it paints
    for (int k = 0; k < 2; ++k)
        for (int y0 = part[k][0]; y0 < part[k][1]; y0 += BAND) {
            int rows = part[k][1] - y0 < BAND ? part[k][1] - y0 : BAND;
            for (int j = 0; j < rows; ++j) {
                int y = y0 + j;
                unsigned short* out = pix + j * CW;
                const unsigned char* gd = guide + y * CW;
                for (int x = 0; x < CW; ++x) out[x] = guide_dim[gd[x]];
                int e = y < BOX_R ? BOX_R - y : y > CH - 1 - BOX_R ? y - (CH - 1 - BOX_R) : 0, in = corner_in(BOX_R, e);
                for (int x = 0; x < in; ++x) { out[x] = 0; out[CW - 1 - x] = 0; }
            }
            op1f_paint_block(c, BX0, BY0 + y0, CW, rows, pix, CW, -1);
        }
}

// The gain meter: ten bars, lit red from the bottom up to the gain, the one at 0 dB blue and a
// little wider. Each bar's level in dB, the bottom first.
enum { MET_X = 441, MET_W = 10, MET_ZERO = 6, MET_ZX = 427, MET_ZW = 37 };   // red bars 10 wide, the blue as wide as "gain": a cross
static const signed char MET_DB[10] = { -54, -45, -36, -27, -18, -9, 0, 12, 24, 35 };
static const unsigned char MET_Y[10] = { 205, 198, 191, 185, 178, 171, 165, 158, 151, 145 };
static u32 ink_dim;                              // switched off: what utility paints itself, darkened
static inline unsigned ink(unsigned colour) { return ink_dim ? (unsigned)(dimmed2(colour) & 0xffffu) : colour; }

static void gain_meter(void* c, int gq) {
    int u = gq >> 8, db10 = u - GAIN_MID;
    for (int i = 0; i < 10; ++i) {
        int lit = u > 0 && db10 >= MET_DB[i] * 10;
        if (i == MET_ZERO) op1f_paint_box(c, MET_ZX, MET_Y[i], MET_ZW, 2, ink(lit ? C_BLUE : C_DIMBLUE));
        else op1f_paint_box(c, MET_X, MET_Y[i], MET_W, 2, ink(lit ? OP1F_COLOUR(0xce, 0x1c, 0x00) : OP1F_COLOUR(0xa5, 0xa6, 0xa5)));
    }
}

// The pan's dial: eleven ticks over 150 degrees, the middle one long and light, and the needle at bq
// (the pan shown, in 256ths of its steps: 500 the far right) about the corner of pixels (cx, cy).
enum { DIAL_X = 44, DIAL_Y = 66 };
static void pan_dial(void* c, int cx, int cy, int bq) {
    enum { TICKS = 11, R_OUT = 496, R_IN = 400, R_LONG = 304, R_NEEDLE = 448, PEN = 14, NEEDLE_PEN = 16, PIVOT_R = 56 };
    int X = cx << 4, Y = cy << 4;
    for (int i = 0; i < TICKS; ++i) {
        int a = -1200 + i * 240;
        int s = sin16(a), co = cos16(a), rin = i == TICKS / 2 ? R_LONG : R_IN;
        soft(c, X + ((s * rin + 8192) >> 14), Y - ((co * rin + 8192) >> 14), X + ((s * R_OUT + 8192) >> 14),
             Y - ((co * R_OUT + 8192) >> 14), PEN, ink(i == TICKS / 2 ? C_LIGHT : C_GREY));
    }
    int a = (int)((bq * 615) >> 16);             // b x 2.4 sixteenths of a degree: 75 degrees at 500
    int s = sin16(a), co = cos16(a);
    soft(c, X, Y, X + ((s * R_NEEDLE + 8192) >> 14), Y - ((co * R_NEEDLE + 8192) >> 14), NEEDLE_PEN, ink(C_BLUE));
    soft(c, X, Y, X, Y, PIVOT_R, ink(C_BLUE));
}

// What the page shows of each value, following it over a few frames.
static struct { int wq, gq, bq, fq; u32 up, place; } seen;

static int ease(int cur, int to, int snap) {
    int d = to - cur;
    if (d <= snap && d >= -snap) return to;
    int step = (d * 66) >> 8;                    // about a quarter of the way each frame
    return cur + (step ? step : d > 0 ? 1 : -1);
}

static void follow(const int* v, u32 place) {
    int wq = v[V_WIDTH] << 8, gq = v[V_GAIN] << 8, bq = v[V_BALANCE] << 8, fq = v[V_FREQ] << 8;
    if (!seen.up || seen.place != place) {        // a page just come: no motion
        seen.wq = wq; seen.gq = gq; seen.bq = bq; seen.fq = fq;
        seen.up = 1; seen.place = place;
        return;
    }
    seen.wq = ease(seen.wq, wq, 255);
    seen.fq = ease(seen.fq, fq, 255);
    seen.gq = ease(seen.gq, gq, 255);
    seen.bq = ease(seen.bq, bq, 255);
}

// The page's texts, handed to the base every frame but only where they changed: a change shows in the next frame,
// with the notice's shapes (op1f_show) asked in the same frame.
static void texts(u32 how, const int* v, const Switches& s) {
    char t[16];
    set(F_PN, "pan");
    set(F_WN, "width");
    put_num(t, 0, ((v[V_WIDTH] + 5) * 6554) >> 16);   // whole percent
    set(F_WV, t);
    set(s.bass ? F_BM : F_BMD, "bass mono");
    set(s.bass ? F_BMD : F_BM, "");
    put_num(t, 0, v[V_FREQ]);
    set(s.bass ? F_FQ : F_FQD, t);
    set(s.bass ? F_FQD : F_FQ, "");
    set(s.bass ? F_HZ : F_HZD, "hz");
    set(s.bass ? F_HZD : F_HZ, "");
    set(F_GN, "gain");
    u32 off = (how & (u32)OP1F_SHOWN_OFF) != 0;
    for (u32 f = 0; f < (u32)PAGE_TEXTS; ++f) {  // switched off: each text by its darkened twin
        u32 from = off ? f : f + (u32)PAGE_TEXTS, to = off ? f + (u32)PAGE_TEXTS : f;
        if (off) set(to, ui.want[from]);
        set(off ? from : to + (u32)PAGE_TEXTS, "");
    }
    set(F_FXA, off ? "FX" : "");
    set(F_FXB, off ? "OFF" : "");
    // Only a text that changed is handed to the base, and placed: every text handed over, even unchanged or empty,
    // has the base draw the page whole for the next frames, which would never let the page be held. "hz" moves
    // with its frequency's width.
    u32 moved = 0;
    for (u32 f = 0; f < (u32)F_COUNT; ++f) {
        u32 same = ui.given_ok, i = 0;
        for (; same && i < 16u; ++i) { if (ui.given[f][i] != ui.want[f][i]) same = 0; if (!ui.want[f][i]) break; }
        if (same) continue;
        for (i = 0; i < 16u; ++i) { ui.given[f][i] = ui.want[f][i]; if (!ui.want[f][i]) break; }
        moved |= 1u << f;
        if (!op1f_text_set(ui.doc, F_ID[f], ui.want[f], 0, OP1F_LEFT) && !ui.said_text) {
            ui.said_text = 1;
            op1f_log(2, LOG_FILE, 1, "utility: a text of its page was not taken (%s)", F_ID[f]);
        }
    }
    ui.given_ok = 1;
    static_assert(F_COUNT <= 32, "a bit a text");
    const u32 FQ_BITS = (1u << F_FQ) | (1u << F_FQD) | (1u << F_FQO) | (1u << F_FQDO);
    if (moved & FQ_BITS) moved |= (1u << F_HZ) | (1u << F_HZD) | (1u << F_HZO) | (1u << F_HZDO);
    for (u32 f = 0; f < (u32)F_COUNT; ++f) if (moved & (1u << f)) place_text(f);
}

static void dress(void* c, u32 doc_off) {
    ink_dim = doc_off;
    if (!doc_off) scope_paint(c);
    else scope_guides(c);                        // switched off: the notice stands over the box, the guides round it
    gain_meter(c, seen.gq);
    pan_dial(c, DIAL_X, DIAL_Y, seen.bq);
}

// ---- switched off: the FX OFF notice's badge, its "F" and "X" (the rest of the notice is the page's own, fxn)

static void notice_badge(void* c) {
    static const unsigned C_PURPLE = OP1F_COLOUR(0x52, 0x2d, 0x4a);
    op1f_paint_mask(c, BADGE_X, BADGE_Y, BADGE_W, BADGE_H, BADGE, BADGE_W, C_PURPLE);
}

extern "C" void utility_frame(const Op1fFrame* now) OP1F_NAMED("utility_frame");
extern "C" void utility_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    ++ui.frame;
    // the wagons' settings: at once for a wagon started anew, and every 32 frames for those that play
    for (u32 h = 0; h < 2u; ++h) {
        u32 fresh = hosted_fresh[h];
        if (fresh) { hosted_fresh[h] = hosted_fresh[h] & ~fresh; for (u32 i = 0; i < 32u; ++i) if ((fresh >> i) & 1u) hosted_read(h * 32u + i); }
    }
    if ((ui.frame & 31u) == 0u)
        for (u32 h = 0; h < 2u; ++h) {
            u32 seen = hosted_seen[h];
            hosted_seen[h] = hosted_seen[h] & ~seen;
            for (u32 i = 0; i < 32u; ++i) if ((seen >> i) & 1u) hosted_read(h * 32u + i);
        }
    if (!ui.doc) {
        // the mark of held pages (base 33), so that an older base names what it lacks
        op1f_log(3, LOG_FILE, 1, "utility: version 8, held pages (mark %u), more values", op1f_hold_1);
        ui.doc = op1f_picture(&op1f_card_utility, "utility-page.svg");
        if (!ui.doc && !ui.said_stand) { ui.said_stand = 1; op1f_log(2, LOG_FILE, 1, "utility: its page's picture was not made"); }
    }
    if (ui.doc && !ui.stood) {
        if (op1f_page_stand_in(&op1f_card_utility, ASK, ui.doc)) ui.stood = 1;
        else if (!ui.said_stand) { ui.said_stand = 1; op1f_log(2, LOG_FILE, 1, "utility: the base did not take its page"); }
    }
    u32 how = shown_how, place = shown_where;
    // The page's document shows a change made here one frame later than what utility paints in this one: so what is
    // painted follows what the document shows in this frame (the notice's shapes, the texts' twins), as set in the
    // last, and a change of state is asked here for the next.
    u32 doc_off = ui.notice == 2u;
    if (ui.doc) {                                // the FX OFF notice's shapes, shown while the effect is off
        u32 off = (how & (u32)(OP1F_SHOWN_UP | OP1F_SHOWN_OFF)) == (u32)(OP1F_SHOWN_UP | OP1F_SHOWN_OFF) ? 2u : 1u;
        if (off != ui.notice) {
            void* n = op1f_node(ui.doc, "fxn");
            if (n) op1f_show(n, off == 2u);
            ui.notice = off;
        }
    }
    if (!(how & (u32)OP1F_SHOWN_UP)) {           // turns made while the page was away are not kept
        for (u32 f = 0; f < 2u; ++f) for (u32 k = 0; k < (u32)KNOBS; ++k) ui.taken[f][k] = turned[f][k];
        for (u32 k = 0; k < (u32)KNOBS; ++k) ui.clicks_taken[k] = clicked[k];
        seen.up = 0;
        return;
    }
    take_input(place);
    if (now->page != &op1f_card_utility || now->canvas == 0 || !ui.doc) return;
    // What the page shows, as heard (an LFO's move included). The picture is held from frame to frame (base 33) and
    // painted anew only when any of it changed or is still moving: a still page costs next to nothing.
    int v[KNOBS];
    for (u32 k = 0; k < (u32)KNOBS; ++k)
        v[k] = op1f_param_heard(&op1f_card_utility, ASK, place, k, &v[k]) != 0 ? (k == (u32)V_FREQ ? 120 : k == (u32)V_WIDTH ? WIDTH_UNIT : k == (u32)V_GAIN ? GAIN_MID : 0)
                                                                                  : units_of((int)k, v[k]);
    Switches s = switches_of(place);
    follow(v, place);                            // and what it shows of them, a step nearer each frame
    static u32 take_phase;                       // the scope's outline: drawn anew in two frames of three (40 a second)
    take_phase += 2u;
    int take = take_phase >= 3u;
    if (take) { take_phase -= 3u; scope_take(); }

    u32 sig = 2166136261u;
    const u32 parts[11] = { (u32)v[0], (u32)v[1], (u32)v[2], (u32)v[3], s.bass, how & (u32)OP1F_SHOWN_OFF, place,
                            (u32)seen.wq, (u32)seen.fq, (u32)seen.gq, (u32)seen.bq };
    for (u32 i = 0; i < 11u; ++i) sig = (sig ^ parts[i]) * 16777619u;
    texts(how, v, s);
    u32 held = op1f_frame_held(now);
    op1f_page_hold(&op1f_card_utility, sig != ui.sig ? 1u : 0u);   // changed: the next two frames drawn whole
    ui.sig = sig;
    if (doc_off) {                               // switched off: drawn whole and darkened, then held as it is
        if (!held) { dress(now->canvas, doc_off); notice_badge(now->canvas); }
        return;
    }
    if (!held) dress(now->canvas, doc_off);
    scope_pass(now->canvas, (int)held, take);          // the rest of a held picture stands as it was
}
