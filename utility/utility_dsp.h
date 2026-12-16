// utility's sound work: gain, balance, width, bass mono and the DC filter, on one block of 64 frames. Shared by the
// pack (utility.cpp) and the computer's test (tests/check.cpp), so that what is tested is what plays.
//
// For each frame (L and R the sides as they come, Q1.31):
//   DC (when on)   each side less what a one-pole low pass at 5 Hz follows of it
//   M, S           the middle and the side, (L + R) / 4 and (L - R) / 4: a quarter each, room for the filter's swing
//   bass mono      (when on) a Linkwitz-Riley crossover at the blue frequency: S through two Butterworth high
//                  passes in a row (24 dB an octave), so below it the side is gone and the two sides alike, and M
//                  through the allpass the crossover's two halves sum to, so that above it M and S keep the same
//                  phase and the stereo picture stays as it came
//   out            L' = gain x left share x (M + width x S) x 2, R' = gain x right share x (M - width x S) x 2
// The four products are worked out once a block (`coefs`) as mantissas of 28 bits or so and one shared shift, and
// each side's sum is shifted back up with the DSP's saturation: past full scale it holds, never wraps. Every value
// at its middle (0 dB, centre, 100 %, both switches off) is no work at all: the sound goes by bit for bit.
// A knob's change glides there (the slew, below), so turning gain, balance or width does not zipper.
// Nothing here divides, nothing multiplies in 64 bits on the unit, nothing allocates; the loop has no branch.
#pragma once
#include "utility_tables.h"

typedef unsigned int u32;

#if defined(__bfin__)
static inline int mf(int a, int b) { return __builtin_bfin_mult_fr1x32x32(a, b); }        // (a x b) >> 31, held
static inline int sat_add(int a, int b) { return __builtin_bfin_add_fr1x32(a, b); }
static inline int sat_shl(int a, int n) { return __builtin_bfin_shl_fr1x32(a, (short)n); }  // n 0..15, held
#else
static inline int clamp64(long long v) { return v > 0x7fffffffLL ? 0x7fffffff : v < -0x80000000LL ? (int)0x80000000 : (int)v; }
static inline int mf(int a, int b) { return clamp64(((long long)a * b) >> 31); }
static inline int sat_add(int a, int b) { return clamp64((long long)a + b); }
static inline int sat_shl(int a, int n) { return clamp64((long long)a << n); }
#endif

// The knob values (in the pack's own numbers) and the switches.
enum { V_BALANCE = 0, V_FREQ = 1, V_WIDTH = 2, V_GAIN = 3 };   // the knobs: blue, ochre, grey, red
enum { WIDTH_TOP = 2000, WIDTH_UNIT = 1000, BALANCE_TOP = 500 };
enum { SW_BASS = 1, SW_DC = 2 };

// What stays from one block to the next, at each place: the DC filter's two followers, the two crossover stages'
// four states, the switches the last block had (a filter switched on starts from rest), and the slew: the four
// output products as they stand now, their shift, and whether they are still on their way to the knobs' values.
struct UtilState { int dc_l, dc_r, s1a, s2a, s1b, s2b, s1m, s2m; u32 last; int cur[4]; int cur_sh; u32 moving; u32 young; };
static_assert(sizeof(UtilState) <= 64, "the recipe gives each place 64 bytes of state");

struct Coefs {
    int ml, sl, mr, sr;     // L' = (M x ml + S x sl) << sh, R' = (M x mr + S x sr) << sh
    int sh;
    int gl, gr;             // the gain path: L' = (L x gl) << sh, R' = (R x gr) << sh (width 100 %, no bass mono)
    int g, h, k;            // the crossover: g and h Q31, k = sqrt2 + g Q30
    int fsh;                // the full path's shift (sh is the gain path's when that is taken)
};

static inline int held_int(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// The knobs as the base keeps them: each value is the knob's word itself, 0 .. 32767 (a range the base carries onto the
// word and back unchanged), and the pack's own numbers are worked out from it here, rounded to the nearest. The base
// floors both ways, so with the pack's numbers as its range some of them (2.0 %, 7.0 % ...) could not be set at all.
enum { WORD_TOP = 32767 };
static const int UNIT_SPAN[4] = { 1000, 450, 2000, 1050 }, UNIT_LOW[4] = { -500, 50, 0, 0 };
static inline int units_of(int k, int w) {      // the word as the balance, Hz, tenths of a percent, the gain's step
    w = held_int(w, 0, WORD_TOP);
    u32 x = (u32)w * (u32)UNIT_SPAN[k] + 16383u;  // round (w x span / 32767), the division by shifts (exact to 2^26)
    return UNIT_LOW[k] + (int)((x + (x >> 15) + 1u) >> 15);
}
static inline int word_of(int k, int u) {       // the least word that reads as u (the display thread only: it divides)
    int d = u - UNIT_LOW[k];
    if (d <= 0) return 0;
    if (d >= UNIT_SPAN[k]) return WORD_TOP;
    u32 n = (u32)(2 * d - 1) * (u32)WORD_TOP + (u32)(2 * UNIT_SPAN[k] - 1), m = (u32)(2 * UNIT_SPAN[k]), q = 0, r = 0;
    for (int bit = 31; bit >= 0; --bit) {
        r = (r << 1) | ((n >> bit) & 1u);
        if (r >= m) { r -= m; q |= 1u << bit; }
    }
    return (int)q;
}

// 0: nothing to do (every value at its middle, both switches off). The full path's products are worked out either way.
static inline int coefs_of(const int* v, u32 sw, Coefs* c) {
    int u = held_int(v[V_GAIN], 0, GAIN_TOP);
    int w = held_int(v[V_WIDTH], 0, WIDTH_TOP);
    int b = held_int(v[V_BALANCE], -BALANCE_TOP, BALANCE_TOP);
    int f = held_int(v[V_FREQ], FREQ_LOW, FREQ_HIGH);
    // the balance: the far side down to silence at 50 (linear), the near side whole
    int share_l = b > 0 ? (BALANCE_TOP - b) * 4294967 : 0x7fffffff;   // (500 - b) x 2^31 / 500
    int share_r = b < 0 ? (BALANCE_TOP + b) * 4294967 : 0x7fffffff;
    int gm = GAIN_M[u], ge = GAIN_E[u];
    int cl = mf(gm, share_l), cr = mf(gm, share_r);                     // Q31, below 1
    // the gain path, for a width of 100 % and no bass mono
    int sh1 = ge, gl = cl, gr = cr;
    if (sh1 < 0) { gl = sh1 < -31 ? 0 : gl >> -sh1; gr = sh1 < -31 ? 0 : gr >> -sh1; sh1 = 0; }
    c->gl = gl; c->gr = gr;
    // the full path: x (M + w S) x 2 with M, S quarters, so the shift is ge + 1 (x2) + 3 (w / 8 within Q31)
    // the side's factor in thousandths: the knob's percent up to 100 %, then three times as fast, so that the top,
    // 200 %, is the side x 4, as Ableton's Utility at 400 % (measured: its mid kept, its side x 4.000)
    int ws = w <= WIDTH_UNIT ? w : WIDTH_UNIT + (w - WIDTH_UNIT) * 3;
    int wq = ws * 268435;                                               // ws / 1000 / 8, Q31 (4000 -> 0.5)
    int ml = cl >> 3, mr = cr >> 3, sl = mf(cl, wq), sr = -mf(cr, wq);
    int sh = ge + 4;
    if (sh < 0) {
        int n = -sh > 31 ? 31 : -sh;
        ml >>= n; mr >>= n; sl >>= n; sr >>= n; sh = 0;
    }
    c->ml = ml; c->mr = mr; c->sl = sl; c->sr = sr; c->fsh = sh;
    c->sh = (w == WIDTH_UNIT && !(sw & SW_BASS)) ? -1 - sh1 : sh;      // < 0: the gain path, its shift -1 - value
    c->g = SVF_G[f - FREQ_LOW];
    c->h = SVF_H[f - FREQ_LOW];
    c->k = SQRT2_Q30 + (c->g >> 1);
    return !(u == GAIN_MID && w == WIDTH_UNIT && b == 0 && (sw & (SW_BASS | SW_DC)) == 0);
}

// The slew. A knob's new value is not taken at once: the four output products move a sixteenth of the way to it
// each block (64 frames, so about 23 ms to go most of the way, and done within a third of a second), in a straight
// line across each block's frames, so gain, balance and width glide rather than step. Within 2^11 of the values
// (a millionth of full scale) they are taken exactly, and the plain, cheaper paths are back: so every value at its
// middle is still bit for bit once the slew is over. `t` the target; returns 1 while still moving, with `step` the
// change a frame and `sh` the shift to use. A fresh place starts at its values, with no slew.
enum { SLEW_SNAP = 1 << 11 };
static inline int slew_of(UtilState* st, const Coefs* c, int fresh, int* step, int* sh) {
    int t[4] = { c->ml, c->sl, c->mr, c->sr }, tsh = c->fsh;
    if (!fresh && !st->moving) {
        if (st->cur[0] == t[0] && st->cur[1] == t[1] && st->cur[2] == t[2] && st->cur[3] == t[3] && st->cur_sh == tsh) return 0;
        st->moving = 1;
    }
    if (fresh) st->moving = 0;
    if (st->moving) {
        if (tsh > st->cur_sh) {                   // a shift going up: the products now kept with it
            int d = tsh - st->cur_sh;
            for (int k = 0; k < 4; ++k) st->cur[k] >>= d;
            st->cur_sh = tsh;
        }
        int dn = st->cur_sh - tsh, near = 1;      // a shift going down is taken at the end
        for (int k = 0; k < 4; ++k) {
            int d = (t[k] >> dn) - st->cur[k];
            if (d >= SLEW_SNAP || d <= -SLEW_SNAP) near = 0;
            step[k] = d >> 10;                    // a sixteenth of the way a block, over 64 frames
        }
        if (!near) { *sh = st->cur_sh; return 1; }
        st->moving = 0;
    }
    for (int k = 0; k < 4; ++k) st->cur[k] = t[k];
    st->cur_sh = tsh;
    return 0;
}

// The work is done in passes over the block, each a small loop with few values alive: one loop doing it all
// keeps more values than the DSP has registers, and its spills cost more than the passes' extra loads and stores
// (measured on the compiled loops: 242 instructions a frame in one loop, about half as passes).
#if defined(__bfin__)
#define UTIL_PASS __attribute__((noinline))
#else
#define UTIL_PASS
#endif

static UTIL_PASS void pass_dc(int* x, u32 n, int* follow) {
    int f = *follow, k = DC_K;
    for (u32 i = 0; i < n; ++i) {
        int y = sat_add(x[i], -f);
        f += mf(y, k);
        x[i] = y;
    }
    *follow = f;
}

static UTIL_PASS void pass_gain(int* x, u32 n, int g, int sh) {
    for (u32 i = 0; i < n; ++i) x[i] = sat_shl(mf(x[i], g), sh);
}

// l, r to M, S in place (quarters: room for the crossover's swing)
static UTIL_PASS void pass_ms(int* l, int* r, u32 n) {
    for (u32 i = 0; i < n; ++i) {
        int a = l[i] >> 2, b = r[i] >> 2;
        l[i] = a + b;
        r[i] = a - b;
    }
}

// One stage of the crossover's high pass, in place; `st` its two states.
static UTIL_PASS void pass_hp(int* x, u32 n, int* st, int g, int h, int k) {
    int s1 = st[0], s2 = st[1];
    for (u32 i = 0; i < n; ++i) {
        int hp = mf(x[i] - (mf(k, s1) << 1) - s2, h);
        int v1 = mf(g, hp);
        int bp = v1 + s1;
        s1 = bp + v1;
        int v2 = mf(g, bp);
        s2 = v2 + s2 + v2;
        x[i] = hp;
    }
    st[0] = s1; st[1] = s2;
}

// The crossover's allpass for the middle, in place: x - 2 sqrt2 bp (its low and high pass summed).
static UTIL_PASS void pass_ap(int* x, u32 n, int* st, int g, int h, int k) {
    int s1 = st[0], s2 = st[1];
    for (u32 i = 0; i < n; ++i) {
        int in = x[i];
        int hp = mf(in - (mf(k, s1) << 1) - s2, h);
        int v1 = mf(g, hp);
        int bp = v1 + s1;
        s1 = bp + v1;
        int v2 = mf(g, bp);
        s2 = v2 + s2 + v2;
        x[i] = in - (mf(SQRT2_Q30, bp) << 2);
    }
    st[0] = s1; st[1] = s2;
}

// As pass_out, with the products moving by `step` each frame (the slew); `cur` left where they end.
static UTIL_PASS void pass_out_slew(int* l, int* r, u32 n, int* cur, const int* step, int sh) {
    int ml = cur[0], sl = cur[1], mr = cur[2], sr = cur[3];
    for (u32 i = 0; i < n; ++i) {
        ml += step[0]; sl += step[1]; mr += step[2]; sr += step[3];
        int m = l[i], s = r[i];
        l[i] = sat_shl(sat_add(mf(m, ml), mf(s, sl)), sh);
        r[i] = sat_shl(sat_add(mf(m, mr), mf(s, sr)), sh);
    }
    cur[0] = ml; cur[1] = sl; cur[2] = mr; cur[3] = sr;
}

// M, S (in l, r) to the two sides, in place: L' = (M ml + S sl) << sh, R' = (M mr + S sr) << sh.
static UTIL_PASS void pass_out(int* l, int* r, u32 n, const Coefs* c) {
    int ml = c->ml, mr = c->mr, sl = c->sl, sr = c->sr, sh = c->sh;
    for (u32 i = 0; i < n; ++i) {
        int m = l[i], s = r[i];
        l[i] = sat_shl(sat_add(mf(m, ml), mf(s, sl)), sh);
        r[i] = sat_shl(sat_add(mf(m, mr), mf(s, sr)), sh);
    }
}

// Just after a start the knob values are not to be trusted: when utility is picked from the list, the base hands it
// the last effect's knobs for a display frame or so (about 10 blocks) before its own start values,
// and those can be anything, gain at +35 dB among them. So for YOUNG blocks after a start (about 90 ms) the gain is
// held at 0 dB or below and the width at 100 % or below (the balance only ever turns a side down), so nothing comes
// out louder than the sound going in, and the values are taken at once rather than glided to, so a wrong value lasts
// as long as the base takes to mend it and no longer. A sound loaded with a quieter setting has it from the first
// block; a louder one glides up to it when the time is out.
enum { YOUNG = 64 };

// The block: `v` the four knob values, `sw` the switches, `st` the place's state (zeroed when it is fresh).
static inline void util_block(int* l, int* r, u32 n, const int* knobs, u32 sw, UtilState* st, int fresh) {
    if (fresh) { st->dc_l = st->dc_r = st->s1a = st->s2a = st->s1b = st->s2b = st->s1m = st->s2m = 0; st->last = 0; st->moving = 0; st->young = YOUNG; }
    int v[4] = { knobs[0], knobs[1], knobs[2], knobs[3] };
    int young = st->young != 0;
    if (young) {
        st->young = st->young - 1u;
        if (v[V_GAIN] > GAIN_MID) v[V_GAIN] = GAIN_MID;
        if (v[V_WIDTH] > WIDTH_UNIT) v[V_WIDTH] = WIDTH_UNIT;
    }
    u32 was = st->last;
    st->last = sw;
    if ((sw & SW_DC) && !(was & SW_DC)) { st->dc_l = 0; st->dc_r = 0; }
    if ((sw & SW_BASS) && !(was & SW_BASS)) { st->s1a = st->s2a = st->s1b = st->s2b = st->s1m = st->s2m = 0; }
    Coefs c;
    int work = coefs_of(v, sw, &c), step[4], sh = 0;
    int slew = slew_of(st, &c, fresh || young, step, &sh);
    if (!work && !slew) return;
    if (sw & SW_DC) { pass_dc(l, n, &st->dc_l); pass_dc(r, n, &st->dc_r); }
    if (c.sh < 0 && !slew) {                               // width 100 %, no bass mono: a gain each side
        int sh = -1 - c.sh;
        pass_gain(l, n, c.gl, sh);
        pass_gain(r, n, c.gr, sh);
        return;
    }
    pass_ms(l, r, n);
    if (sw & SW_BASS) {
        pass_hp(r, n, &st->s1a, c.g, c.h, c.k);
        pass_hp(r, n, &st->s1b, c.g, c.h, c.k);
        pass_ap(l, n, &st->s1m, c.g, c.h, c.k);
    }
    if (slew) pass_out_slew(l, r, n, st->cur, step, sh);
    else pass_out(l, r, n, &c);
}
