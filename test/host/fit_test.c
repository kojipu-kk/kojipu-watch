// The slot row fitting (src/c/fit.c).
// sources: fit.c
#include "check.h"
#include "fit.h"

static FitItem one(int w) { FitItem f = { 0, { 0 } }; if (w > 0) { f.n = 1; f.w[0] = (int16_t)w; } return f; }
static FitItem forms(int a, int b, int c) {
    FitItem f = { 0, { 0 } };
    int v[3] = { a, b, c };
    for (int i = 0; i < 3 && v[i] > 0; i++) f.w[f.n++] = (int16_t)v[i];
    return f;
}

// The row as row_draw laid it out before fitting existed (slots.c, one width per item): the right
// goes when it collides with the left, then the middle goes when it does not fit between them.
static void before_fit(const int w[3], int W, int shown[3]) {
    int wl = w[0], wm = w[1], wr = w[2], xr = W - wr;
    if (w[0] && wl + (wr ? wr + 4 : 0) > W) wr = 0;
    int gl = wl ? wl + 4 : 0, gr = wr ? xr - 4 : W;
    if (wm > gr - gl) wm = 0;
    shown[0] = wl > 0; shown[1] = wm > 0; shown[2] = wr > 0;
}

static void tests(void) {
    uint8_t f[3];
    // everything fits: all at their widest
    FitItem a[3] = { forms(60, 30, 0), one(40), forms(50, 20, 0) };
    fit_row(a, 184, 4, f);
    CHECK_EQ(f[0], 0); CHECK_EQ(f[1], 0); CHECK_EQ(f[2], 0);
    // too wide by a little: the widest with a narrower form (the left, 60) steps down, nothing else
    fit_row(a, 150, 4, f);
    CHECK_EQ(f[0], 1); CHECK_EQ(f[1], 0); CHECK_EQ(f[2], 0);
    CHECK(fit_width(a, f, 4) <= 150);
    // a tie between left and right: the right steps down first
    FitItem t[3] = { forms(50, 20, 0), one(10), forms(50, 20, 0) };
    fit_row(t, 110, 4, f);
    CHECK_EQ(f[0], 0); CHECK_EQ(f[2], 1);
    // all at their narrowest and still too wide: the middle goes, the others get their long forms back
    FitItem m[3] = { forms(60, 50, 0), one(50), forms(60, 50, 0) };
    fit_row(m, 150, 4, f);
    CHECK_EQ(f[0], 0); CHECK_EQ(f[1], FIT_DROP); CHECK_EQ(f[2], 0);
    // ... and shortened again only as far as the row needs
    fit_row(m, 120, 4, f);
    CHECK_EQ(f[1], FIT_DROP); CHECK(fit_width(m, f, 4) <= 120); CHECK_EQ(f[0] + f[2], 1);
    // a shortened item gets its long form back once another is left out: "THURSDAY" alone, never "THU"
    FitItem d[3] = { forms(100, 40, 0), one(0), forms(90, 0, 0) };
    fit_row(d, 120, 4, f);
    CHECK_EQ(f[0], 0); CHECK_EQ(f[2], FIT_DROP);
    // left and right alone collide: the right goes, the middle stays when it fits beside the left
    FitItem r[3] = { one(100), one(40), one(100) };
    fit_row(r, 184, 4, f);
    CHECK_EQ(f[0], 0); CHECK_EQ(f[1], 0); CHECK_EQ(f[2], FIT_DROP);
    // the left is never left out, even when it alone is too wide
    FitItem l[3] = { one(300), one(10), one(10) };
    fit_row(l, 184, 4, f);
    CHECK_EQ(f[0], 0); CHECK_EQ(f[1], FIT_DROP); CHECK_EQ(f[2], FIT_DROP);
    // empty positions stay empty and cost no gap
    FitItem e[3] = { one(0), one(184), one(0) };
    fit_row(e, 184, 4, f);
    CHECK_EQ(f[0], FIT_DROP); CHECK_EQ(f[1], 0); CHECK_EQ(f[2], FIT_DROP);
    CHECK_EQ(fit_width(e, f, 4), 184);

    // Items with one form: exactly what the row showed before fitting, for every combination of
    // widths (0: empty) in 4 px steps up to the row, in two row widths.
    int rooms[2] = { 184, 120 }, bad = 0, runs = 0;
    for (int ri = 0; ri < 2; ri++)
        for (int w0 = 0; w0 <= 200; w0 += 4)
            for (int w1 = 0; w1 <= 200; w1 += 4)
                for (int w2 = 0; w2 <= 200; w2 += 4) {
                    if (!w0 && !w1 && !w2) continue;
                    int w[3] = { w0, w1, w2 }, shown[3];
                    before_fit(w, rooms[ri], shown);
                    FitItem it[3] = { one(w0), one(w1), one(w2) };
                    fit_row(it, rooms[ri], 4, f);
                    runs++;
                    for (int j = 0; j < 3; j++) if (shown[j] != (f[j] != FIT_DROP)) { if (bad++ < 6) printf("  room %d widths %d %d %d: before %d%d%d, fit %d%d%d\n", rooms[ri], w0, w1, w2, shown[0], shown[1], shown[2], f[0] != FIT_DROP, f[1] != FIT_DROP, f[2] != FIT_DROP); break; }
                }
    CHECK_EQ(bad, 0);
    CHECK(runs > 200000);
}
