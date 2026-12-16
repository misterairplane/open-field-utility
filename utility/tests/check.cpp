// The computer's check of utility_dsp.h (the same code the pack runs, with the computer's forms of the DSP's
// fractional product, saturating add and shift). Run by tests/check.sh. Prints each check and exits 1 on a failure.
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../utility_dsp.h"

static int failures = 0;
static void expect(bool ok, const char* what, double got, double want) {
    printf("%-4s %-58s got %12.5f  want %12.5f\n", ok ? "ok" : "FAIL", what, got, want);
    if (!ok) ++failures;
}

struct Run { double rms_l, rms_r, peak; double corr; };

// Plays `secs` of a stereo signal through utility with values v and switches sw; measures the last half.
static Run play(const int* v, u32 sw, double fl, double al, double fr, double ar, double dc = 0, double secs = 1.0, int pr = 0) {
    UtilState st; memset(&st, 0, sizeof st);
    int n = (int)(secs * 44100) / 64;
    double sl = 0, sr = 0, peak = 0, xy = 0;
    int count = 0;
    for (int b = 0; b < n; ++b) {
        int l[64], r[64];
        for (int i = 0; i < 64; ++i) {
            double t = (b * 64 + i) / 44100.0;
            l[i] = (int)lrint((al * sin(2 * M_PI * fl * t) + dc) * 2147483647.0);
            r[i] = (int)lrint((ar * sin(2 * M_PI * fr * t + pr * 1.0) + dc) * 2147483647.0);
        }
        util_block(l, r, 64, v, sw, &st, b == 0);
        if (b >= n / 2)
            for (int i = 0; i < 64; ++i) {
                double a = l[i] / 2147483648.0, c = r[i] / 2147483648.0;
                sl += a * a; sr += c * c; xy += a * c; ++count;
                peak = fmax(peak, fmax(fabs(a), fabs(c)));
            }
    }
    Run out = { sqrt(sl / count), sqrt(sr / count), peak, xy / (sqrt(sl * sr) + 1e-30) };
    return out;
}

static double db(double x) { return 20 * log10(x + 1e-30); }

int main() {
    // 0. the knobs' words: every value of every knob is set exactly, and the ends and starts are where they should be
    {
        int bad = 0, back = 0;
        for (int k = 0; k < 4; ++k) {
            for (int u = UNIT_LOW[k]; u <= UNIT_LOW[k] + UNIT_SPAN[k]; ++u) if (units_of(k, word_of(k, u)) != u) ++bad;
            for (int w = 1; w <= WORD_TOP; ++w) if (units_of(k, w) < units_of(k, w - 1)) ++back;
        }
        expect(bad == 0, "knob words: every value sets exactly (misses)", bad, 0);
        expect(back == 0, "knob words: values never go back as the word rises", back, 0);
        const int starts[4] = { 16368, 5061, 16376, 21830 }, want[4] = { 0, 120, 1000, 700 };
        int off = 0;
        for (int k = 0; k < 4; ++k) off += units_of(k, starts[k]) != want[k] || word_of(k, want[k]) != starts[k];
        expect(off == 0, "knob words: the recipe's starts read as C, 120 Hz, 100 %, 0 dB", off, 0);
    }
    // 1. every value at its middle: bit for bit
    {
        int v[4] = { 0, 120, 1000, 700 };
        UtilState st; memset(&st, 0, sizeof st);
        int l[64], r[64], l0[64], r0[64];
        for (int i = 0; i < 64; ++i) { l[i] = l0[i] = (int)(i * 33554431u * 7u); r[i] = r0[i] = -l[i] ^ 12345; }
        util_block(l, r, 64, v, 0, &st, 1);
        expect(!memcmp(l, l0, sizeof l) && !memcmp(r, r0, sizeof r), "middle values: the sound goes by bit for bit", 0, 0);
    }
    const double A = 0.25, ref = A / sqrt(2);
    // 2. the gain law
    struct { int u; double dbv; } gains[] = { { 700, 0 }, { 760, 6 }, { 1050, 35 }, { 520, -18 }, { 650, -5 }, { 10, -69 }, { 1, -69.9 } };
    for (auto g : gains) {
        int v[4] = { 0, 120, 1000, g.u };
        double a = g.u == 1050 ? 0.001 : A;            // keep +35 dB under full scale
        Run x = play(v, 0, 1000, a, 1000, a);
        char what[80]; snprintf(what, sizeof what, "gain step %d: %.2f dB", g.u, g.dbv);
        expect(fabs(db(x.rms_l / (a / sqrt(2))) - g.dbv) < 0.02, what, db(x.rms_l / (a / sqrt(2))), g.dbv);
    }
    {
        int v[4] = { 0, 120, 1000, 0 };
        Run x = play(v, 0, 1000, A, 1000, A);
        expect(x.peak == 0, "gain step 0: -inf, silence", x.peak, 0);
    }
    // 3. +35 dB on a loud sound holds at full scale, never wraps
    {
        int v[4] = { 0, 120, 1000, 1050 };
        Run x = play(v, 0, 100, 0.9, 100, -0.9);
        expect(x.peak > 0.99 && x.rms_l > 0.95, "+35 dB on a loud sound: held at full scale (rms near 1)", x.rms_l, 1);
        int w[4] = { 0, 120, 2000, 1050 };
        Run y = play(w, SW_BASS, 100, 0.9, 100, -0.9);
        expect(y.rms_l > 0.95, "+35 dB, width 200 %, bass mono: held, not wrapped", y.rms_l, 1);
    }
    // 4. balance
    {
        int v[4] = { 500, 120, 1000, 700 };
        Run x = play(v, 0, 1000, A, 1000, A);
        expect(x.rms_l < 1e-6 && fabs(db(x.rms_r / ref)) < 0.02, "balance 50 r: left silent, right whole", db(x.rms_r / ref), 0);
        int w[4] = { -250, 120, 1000, 700 };
        Run y = play(w, 0, 1000, A, 1000, A);
        expect(fabs(db(y.rms_r / ref) - db(0.5)) < 0.02 && fabs(db(y.rms_l / ref)) < 0.02, "balance 25 l: right -6 dB, left whole", db(y.rms_r / ref), db(0.5));
    }
    // 5. width: a sound on the left only
    {
        int v[4] = { 0, 120, 0, 700 };
        Run x = play(v, 0, 1000, A, 1000, 0);
        expect(fabs(x.rms_l - x.rms_r) < 1e-6 && fabs(db(x.rms_l / ref) - db(0.5)) < 0.02, "width 0: both sides the mean (-6 dB)", db(x.rms_l / ref), db(0.5));
        int w[4] = { 0, 120, 2000, 700 };
        Run y = play(w, 0, 1000, A, 1000, 0);
        // 200 % is Ableton's 400 %: M = A/2, S = A/2 x 4: L = 2.5 A, R = -1.5 A
        expect(fabs(db(y.rms_l / ref) - db(2.5)) < 0.02 && fabs(db(y.rms_r / ref) - db(1.5)) < 0.02, "width 200 % (Ableton's 400 %): left 2.5x, right -1.5x", db(y.rms_l / ref), db(2.5));
        expect(y.corr < -0.999, "width 200 %: right opposite in phase", y.corr, -1);
        int h[4] = { 0, 120, 1500, 700 };
        Run m = play(h, 0, 1000, A, 1000, 0);
        // 150 % is Ableton's 250 %: S x 2.5: L = 1.75 A, R = -0.75 A
        expect(fabs(db(m.rms_l / ref) - db(1.75)) < 0.02 && fabs(db(m.rms_r / ref) - db(0.75)) < 0.02, "width 150 % (Ableton's 250 %): left 1.75x, right -0.75x", db(m.rms_l / ref), db(1.75));
        int z[4] = { 0, 120, 1000, 700 };
        Run q = play(z, SW_DC, 1000, A, 1000, 0);
        expect(fabs(db(q.rms_l / ref)) < 0.02 && q.rms_r < 1e-6, "width 100 %, dc on: left whole, right silent", db(q.rms_l / ref), 0);
    }
    // 6. bass mono at 120 Hz, a sound on the left only
    {
        int v[4] = { 0, 120, 1000, 700 };
        Run lo = play(v, SW_BASS, 30, A, 30, 0, 0, 2.0);
        expect(lo.corr > 0.99 && fabs(db(lo.rms_l / lo.rms_r)) < 0.1, "bass mono 120 Hz, 30 Hz on the left: mono", lo.corr, 1);
        Run hi = play(v, SW_BASS, 2000, A, 2000, 0);
        expect(fabs(db(hi.rms_l / ref)) < 0.05 && db(hi.rms_r / ref) < -40, "bass mono 120 Hz, 2 kHz on the left: untouched", db(hi.rms_r / ref), -60);
        // the side at 30 Hz, two octaves down, 24 dB an octave: about -48 dB
        Run side = play(v, SW_BASS, 30, A, 30, -A, 0, 2.0);
        expect(db(side.rms_l / ref) < -40, "bass mono 120 Hz, side at 30 Hz: gone", db(side.rms_l / ref), -48);
        Run side_hi = play(v, SW_BASS, 1200, A, 1200, -A);
        expect(fabs(db(side_hi.rms_l / ref)) < 0.1, "bass mono 120 Hz, side at 1.2 kHz: whole", db(side_hi.rms_l / ref), 0);
        int w[4] = { 0, 50, 1000, 700 };
        Run lo50 = play(w, SW_BASS, 25, A, 25, -A, 0, 3.0);
        expect(db(lo50.rms_l / ref) < -10, "bass mono 50 Hz, side at 25 Hz: down", db(lo50.rms_l / ref), -24);
        Run mid = play(v, SW_BASS, 60, A, 60, A, 0, 2.0);
        expect(fabs(db(mid.rms_l / ref)) < 0.02, "bass mono: the middle untouched at 60 Hz", db(mid.rms_l / ref), 0);
    }
    // 7. the DC filter
    {
        int v[4] = { 0, 120, 1000, 700 };
        Run x = play(v, SW_DC, 1000, 0.0, 1000, 0.0, 0.3, 3.0);
        expect(x.peak < 0.001, "dc on: an offset of 0.3 is gone after 1.5 s", x.peak, 0);
        Run y = play(v, SW_DC, 100, A, 100, A, 0.2, 3.0);
        expect(fabs(db(y.rms_l / ref)) < 0.05, "dc on: 100 Hz passes whole", db(y.rms_l / ref), 0);
    }
    // 9. the slew: a knob's change glides, with no step from one frame to the next, and lands exactly
    {
        struct Move { const char* what; int a[4], b[4]; } moves[] = {
            { "slew: gain 0 dB to +12 dB", { 0, 120, 1000, 700 }, { 0, 120, 1000, 820 } },
            { "slew: gain -inf to 0 dB", { 0, 120, 1000, 0 }, { 0, 120, 1000, 700 } },
            { "slew: gain +35 dB to -inf", { 0, 120, 1000, 1050 }, { 0, 120, 1000, 0 } },
            { "slew: pan centre to 50 r", { 0, 120, 1000, 700 }, { 500, 120, 1000, 700 } },
            { "slew: width 100 % to 200 %", { 0, 120, 1000, 700 }, { 0, 120, 2000, 700 } },
        };
        for (auto& mv : moves) {
            UtilState st; memset(&st, 0, sizeof st);
            double big = 0, last_l = 0, last_r = 0, end_l = 0, end_r = 0, before_l = 0, before_r = 0;
            int settled_at = -1;
            const double in_l = 0.004, in_r = 0.002;      // steady input (left louder): the output is the gain itself
            for (int b = 0; b < 1400; ++b) {
                int l[64], r[64];
                for (int i = 0; i < 64; ++i) { l[i] = (int)(in_l * 2147483647.0); r[i] = (int)(in_r * 2147483647.0); }
                util_block(l, r, 64, b < 300 ? mv.a : mv.b, 0, &st, b == 0);
                for (int i = 0; i < 64; ++i) {
                    double x = l[i] / 2147483648.0, y = r[i] / 2147483648.0;
                    if (b >= 300) big = fmax(big, fmax(fabs(x - last_l), fabs(y - last_r)));
                    last_l = x; last_r = y;
                }
                if (b == 299) { before_l = last_l; before_r = last_r; }
                if (b >= 300 && settled_at < 0 && !st.moving) settled_at = b - 300;
                end_l = last_l; end_r = last_r;
            }
            // the same values held from the start: where the glide must land, to the bit
            UtilState s2; memset(&s2, 0, sizeof s2);
            int l[64], r[64];
            for (int i = 0; i < 64; ++i) { l[i] = (int)(in_l * 2147483647.0); r[i] = (int)(in_r * 2147483647.0); }
            for (int b = 0; b < 400; ++b) {                  // past the start's guard
                for (int i = 0; i < 64; ++i) { l[i] = (int)(in_l * 2147483647.0); r[i] = (int)(in_r * 2147483647.0); }
                util_block(l, r, 64, mv.b, 0, &s2, b == 0);
            }
            char w[96];
            snprintf(w, sizeof w, "%s: largest step a frame (of the change)", mv.what);
            double change = fmax(fabs(end_l - before_l), fabs(end_r - before_r));
            expect(big / change < 0.002, w, big / change, 0.002);
            snprintf(w, sizeof w, "%s: lands exactly (blocks to settle)", mv.what);
            expect(end_l == l[63] / 2147483648.0 && end_r == r[63] / 2147483648.0 && settled_at > 10 && settled_at < 250, w, settled_at, 160);
        }
        // back to every middle value: bit for bit again once the slew is over
        UtilState st; memset(&st, 0, sizeof st);
        int mid[4] = { 0, 120, 1000, 700 }, off[4] = { 200, 120, 1500, 760 }, same = 1;
        for (int b = 0; b < 600; ++b) {
            int l[64], r[64], l0[64], r0[64];
            for (int i = 0; i < 64; ++i) { l[i] = l0[i] = (int)((b * 64 + i) * 2654435761u); r[i] = r0[i] = l[i] ^ 0x5555; }
            util_block(l, r, 64, b < 50 ? off : mid, 0, &st, b == 0);
            if (b >= 400) same &= !memcmp(l, l0, sizeof l) && !memcmp(r, r0, sizeof r);
        }
        expect(same, "slew: back to the middle values, the sound goes by bit for bit", same, 1);
    }
    // 10. a start with the last effect's knobs for a while (a pick from the list): never louder than the sound going in
    {
        struct Start { const char* what; int stale[4], real[4]; int stale_blocks; double most_db; } starts[] = {
            { "start: gain +35 dB for 10 blocks, then 0 dB", { 0, 120, 1000, 1050 }, { 0, 120, 1000, 700 }, 10, 0.0 },
            { "start: width 200 %, +35 dB for 40 blocks, then -6 dB", { 0, 120, 2000, 1050 }, { 0, 120, 1000, 640 }, 40, 0.0 },
            { "start: a sound at -20 dB from the first block", { 0, 120, 1000, 500 }, { 0, 120, 1000, 500 }, 0, -19.9 },
        };
        for (auto& sv : starts) {
            UtilState st; memset(&st, 0, sizeof st);
            double most = 0;
            for (int b = 0; b < 600; ++b) {
                int l[64], r[64];
                for (int i = 0; i < 64; ++i) {
                    double t = (b * 64 + i) / 44100.0;
                    l[i] = (int)lrint(0.3 * sin(2 * M_PI * 220 * t) * 2147483647.0);
                    r[i] = (int)lrint(0.3 * sin(2 * M_PI * 330 * t) * 2147483647.0);
                }
                util_block(l, r, 64, b < sv.stale_blocks ? sv.stale : sv.real, 0, &st, b == 0);
                for (int i = 0; i < 64; ++i) most = fmax(most, fmax(fabs(l[i] / 2147483648.0), fabs(r[i] / 2147483648.0)));
            }
            char w[96]; snprintf(w, sizeof w, "%s: loudest peak against the input's (dB)", sv.what);
            expect(db(most / 0.3) <= sv.most_db + 0.01, w, db(most / 0.3), sv.most_db);
        }
        // a sound saved at +12 dB: held at 0 dB while young, then up to +12 dB
        UtilState st; memset(&st, 0, sizeof st);
        int v[4] = { 0, 120, 1000, 820 };
        double at_end = 0;
        for (int b = 0; b < 600; ++b) {
            int l[64], r[64];
            for (int i = 0; i < 64; ++i) { l[i] = (int)(0.01 * 2147483647.0); r[i] = l[i]; }
            util_block(l, r, 64, v, 0, &st, b == 0);
            at_end = l[63] / 2147483648.0;
        }
        expect(fabs(db(at_end / 0.01) - 12) < 0.05, "start: a sound saved at +12 dB gets there", db(at_end / 0.01), 12);
    }
    printf("%s\n", failures ? "FAILED" : "all good");
    return failures ? 1 : 0;
}
