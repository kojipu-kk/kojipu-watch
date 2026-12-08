// Kojipu Watch: Text measuring and drawing helpers, the colour theme.

#include "face.h"

// Per-font metric cache. graphics_text_layout_get_content_size() is a full text
// layout pass, and the digit height + digit/colon/slash cell widths are needed by
// EVERY draw — once a second while the seconds window is up. They never change for
// a loaded font, so measure each font once at load and read them back from here.
typedef struct { GFont f; int dh, dw, cw, sw; } FontMetrics;

Theme s_theme = { GColorBlackARGB8, GColorWhiteARGB8, GColorRedARGB8, ACC_FIXED, 0, {0}, {0}, {0} };
// Measure in a very wide box so long titles report their TRUE width. A narrow box
// clamps the result, which makes the overflow-hidden draw box too small and trips
// Fill's ellipsis. Short strings (time, labels) are unaffected.
int text_w(GFont f, const char *s) {
    return graphics_text_layout_get_content_size(
        s, f, GRect(0, 0, 2000, 90), GTextOverflowModeFill, GTextAlignmentLeft).w;
}
static int text_h(GFont f, const char *s) {
    return graphics_text_layout_get_content_size(
        s, f, GRect(0, 0, 2000, 90), GTextOverflowModeFill, GTextAlignmentLeft).h;
}
static FontMetrics s_fm[4];
int s_fm_n = 0;
void fm_register(GFont f) {
    if (s_fm_n >= (int)ARRAY_LENGTH(s_fm)) return;
    s_fm[s_fm_n].f  = f;
    s_fm[s_fm_n].dh = text_h(f, "8");
    s_fm[s_fm_n].dw = text_w(f, "8");
    s_fm[s_fm_n].cw = text_w(f, ":");
    s_fm[s_fm_n].sw = text_w(f, "/");
    s_fm_n++;
}
static const FontMetrics *fm(GFont f) {
    for (int i = 0; i < s_fm_n; i++) if (s_fm[i].f == f) return &s_fm[i];
    return NULL;
}
// Each falls back to a live measurement if the font was never registered.
int digit_h(GFont f)       { const FontMetrics *m = fm(f); return m ? m->dh : text_h(f, "8"); }
int digit_w(GFont f)       { const FontMetrics *m = fm(f); return m ? m->dw : text_w(f, "8"); }
int colon_w(GFont f)       { const FontMetrics *m = fm(f); return m ? m->cw : text_w(f, ":"); }
int digit_slash_w(GFont f) { const FontMetrics *m = fm(f); return m ? m->sw : text_w(f, "/"); }
// The one shared vertical-centering rule. Returns the y to draw text at so it's
// centered in a layer of height `lb_h`, correcting LECO's top leading.
int vy(GFont f, int fsz, int lb_h) {
    return (lb_h - digit_h(f)) / 2 - fsz / 8;
}
// Draw one vertically-centered text segment.
void draw_vcn(GContext *ctx, GRect lb, const char *s, GFont f, int fsz,
                     GColor col, int x, int wd, GTextAlignment a) {
    graphics_context_set_text_color(ctx, col);
    // Fill -> hard cut at the edge, no ellipsis (shows as many chars as fit).
    graphics_draw_text(ctx, s, f, GRect(x, vy(f, fsz, lb.size.h), wd, digit_h(f)),
                       GTextOverflowModeFill, a, NULL);
}
// The same, returning its width: a second text layout pass, so only where the width is used.
int draw_vc(GContext *ctx, GRect lb, const char *s, GFont f, int fsz,
                   GColor col, int x, int wd, GTextAlignment a) {
    draw_vcn(ctx, lb, s, f, fsz, col, x, wd, a);
    return text_w(f, s);
}
// ---- colour theme ------------------------------------------------------------
// Relative luminance x10000 of a 2-bit channel (0x00, 0x55, 0xAA, 0xFF), sRGB-linearised.
static const int16_t LUM[4] = { 0, 908, 4020, 10000 };
static int lum(GColor c) {
    return (2126 * LUM[c.r] + 7152 * LUM[c.g] + 722 * LUM[c.b]) / 10000;
}
bool readable(GColor a, GColor b) {                 // contrast ratio >= 3:1 (what the phone offers)
    int x = lum(a), y = lum(b);
    int hi = x > y ? x : y, lo = x > y ? y : x;
    return hi + 500 >= 3 * (lo + 500);
}
// readable(), plus the pairs the phone offers as exceptions (colors.js EXCEPTIONS: none now).
static bool readable_pair(GColor c, GColor bg) { return readable(c, bg); }
// Text on a fill of colour c: the theme's text or background colour, whichever reads better.
GColor on_color(GColor c) {
    int l = lum(c), f = lum(s_fg), b = lum(s_bg);
    int cf = (l > f ? (l + 500) * 100 / (f + 500) : (f + 500) * 100 / (l + 500));
    int cb = (l > b ? (l + 500) * 100 / (b + 500) : (b + 500) * 100 / (l + 500));
    return cf >= cb ? s_fg : s_bg;
}
static uint32_t mix(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
// The accent for now. Hourly: a fixed step through the readable list that is never 0 mod n
// and coprime with n, so two hours in a row never share a colour and every one comes round.
static uint8_t accent_now(void) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    if (!t) return s_theme.acc;
    switch (s_theme.mode & ~ACC_FLAGS) {
    case ACC_HOURLY: {
        int n = s_theme.n;
        if (n < 2) return n ? s_theme.list[0] : s_theme.acc;
        static const int STEPS[] = { 5, 7, 3, 2, 1 };
        int k = 1;
        for (unsigned i = 0; i < sizeof(STEPS) / sizeof(STEPS[0]); i++) {
            int a = STEPS[i], b = n;                 // first step coprime with n, below n
            while (b) { int r = a % b; a = b; b = r; }
            if (STEPS[i] < n && a == 1) { k = STEPS[i]; break; }
        }
        // Real hours elapsed, with the boundary on the local :00 (half-hour zones too):
        // strictly one step per hour, also across a daylight-saving change.
        long off = t->tm_gmtoff % 3600;
        uint32_t hours = (uint32_t)(((long)now + off) / 3600);
        uint32_t start = mix(0x5eed) % n;
        return s_theme.list[(start + hours * k) % n];
    }
    case ACC_DAYTIME: {
        int h = t->tm_hour;
        return s_theme.day[h >= 5 && h < 9 ? 0 : h >= 9 && h < 17 ? 1 : h >= 17 && h < 21 ? 2 : 3];
    }
    case ACC_TEMP: {
        // The band is remembered, not the colour, so a new palette never shows an old accent.
        static int band = -1;
        if (s_temp_val > NO_TEMP) {
            // 9 x °C, exact for °F too (31°F is below freezing): bands at 0, 10, 18, 25, 32 °C
            int c9 = (s_opts & OPT_FAHRENHEIT) ? (s_temp_val - 32) * 5 : s_temp_val * 9;
            band = c9 < 0 ? 0 : c9 < 90 ? 1 : c9 < 162 ? 2 : c9 < 225 ? 3 : c9 < 288 ? 4 : 5;
        }
        return band >= 0 ? s_theme.temp[band] : s_theme.acc;
    }
    case ACC_NONE: return s_theme.fg;
    default: return s_theme.acc;
    }
}
// Apply the theme's colours; redraw everything if any changed.
void theme_refresh(void) {
    GColor bg = { s_theme.bg }, fg = { s_theme.fg }, acc = { accent_now() };
    if (s_theme.mode & ACC_ALL_TEXT) fg = acc;   // all text in the accent (readable at 3:1)
#ifdef PBL_BW
    // The Duo shows two colours: a light theme (the Light switch) is black on white, any other
    // white on black, and every text and accent takes the colour opposite the background.
    bg = lum(bg) >= 5000 ? GColorWhite : GColorBlack;
    fg = acc = gcolor_equal(bg, GColorWhite) ? GColorBlack : GColorWhite;
#endif
    if (gcolor_equal(bg, s_bg) && gcolor_equal(fg, s_fg) && gcolor_equal(acc, s_acc)) return;
    s_bg = bg; s_fg = fg; s_acc = acc;
    if (s_window) {
        window_set_background_color(s_window, s_bg);
        layer_mark_dirty(window_get_root_layer(s_window));
    }
}
// COLORS bytes: [1, bg, fg, acc, mode, n, list[n], day[4], temp[6]]; false if malformed.
bool theme_parse(const uint8_t *b, int len, Theme *out) {
    if (len < 6 || b[0] != 1) return false;
    int n = b[5];
    if (n > MAX_ACC || len != 6 + n + 4 + 6 || (b[4] & ~ACC_FLAGS) > ACC_NONE) return false;
    for (int i = 1; i < len; i++) if (i != 4 && i != 5 && (b[i] & 0xC0) != 0xC0) return false;   // opaque colours only
    // Every colour must read on the background (the phone checks this too; a corrupt or
    // foreign message must not blank the face and survive a restart). Custom colours are the
    // user's choice: they only have to differ from the background.
    GColor bg = { b[1] };
    for (int i = 2; i < len; i++) {
        if (i == 4 || i == 5) continue;
        GColor c = { b[i] };
        if ((b[4] & ACC_CUSTOM) ? c.argb == bg.argb : !readable_pair(c, bg)) return false;
    }
    Theme t = { b[1], b[2], b[3], b[4], (uint8_t)n, {0}, {0}, {0} };
    memcpy(t.list, b + 6, n);
    memcpy(t.day, b + 6 + n, 4);
    memcpy(t.temp, b + 6 + n + 4, 6);
    *out = t;
    return true;
}
int temp_w(int temp) {          // width of "NN°C" as draw_temp draws it (0 without data)
    if (temp <= NO_TEMP) return 0;
    char nd[16];
    snprintf(nd, sizeof(nd), "%d°", temp);
    return text_w(s_font_wx, nd) + text_w(s_font_wx, (s_opts & OPT_FAHRENHEIT) ? "F" : "C");
}
// Right-aligned "NN°C" at the layer's right edge: NN° red, C white.
void draw_temp_col(GContext *ctx, GRect lb, int temp, GColor acc, GColor fg) {
    if (temp <= NO_TEMP) return;   // no data yet -> draw nothing
    GFont f = s_font_wx;
    char nd[16];
    snprintf(nd, sizeof(nd), "%d°", temp);
    const char *u = (s_opts & OPT_FAHRENHEIT) ? "F" : "C";
    int wnd = text_w(f, nd), wu = text_w(f, u);
    int x = lb.size.w - wnd - wu;
    draw_vcn(ctx, lb, nd, f, SZ_WX, acc, x, wnd + 6, GTextAlignmentLeft);
    draw_vcn(ctx, lb, u, f, SZ_WX, fg, x + wnd, wu + 6, GTextAlignmentLeft);
}
void draw_temp(GContext *ctx, GRect lb, int temp) { draw_temp_col(ctx, lb, temp, s_acc, s_fg); }
int mono_w(const char *str, int dw, int sw, int gap) {
    int w = 0, n = 0;
    for (const char *p = str; *p; p++) { w += (*p == ':' || *p == '/') ? sw : dw; n++; }
    return w + (n > 1 ? (n - 1) * gap : 0);
}
// The colon of every time on the face: the text colour or the accent; while the seconds show
// and blinking is on, gone on odd seconds.
bool s_colon_off = false;          // blinking: the second half of each second
GColor colon_col(void) {
    if ((s_opts & OPT_COLON_BLINK) && secs_shown() && s_pzone != PZ_QUIET && s_colon_off) return s_bg;
    return (s_opts & OPT_COLON_ACC) ? s_acc : s_fg;
}
// A meeting's "HH:MM": with the accent colon on, its colon takes the other colour (the time
// itself is in the accent); it never blinks.
int draw_hm(GContext *ctx, GRect lb, const char *hm, GFont f, int fsz, GColor col, GColor other, int x) {
    const char *c = strchr(hm, ':');
    if (!(s_opts & OPT_COLON_ACC) || !c || c - hm > 2) return draw_vc(ctx, lb, hm, f, fsz, col, x, text_w(f, hm) + 6, GTextAlignmentLeft);
    char hh[4]; memcpy(hh, hm, c - hm); hh[c - hm] = 0;
    int w = draw_vc(ctx, lb, hh, f, fsz, col, x, text_w(f, hh) + 6, GTextAlignmentLeft);
    w += draw_vc(ctx, lb, ":", f, fsz, other, x + w, text_w(f, ":") + 6, GTextAlignmentLeft);
    return w + draw_vc(ctx, lb, c + 1, f, fsz, col, x + w, text_w(f, c + 1) + 6, GTextAlignmentLeft);
}
void draw_mono(GContext *ctx, const char *str, GFont font, int x, int y, int h,
                      int dw, int sw, int gap, GColor digit_col, GColor sep_col) {
    for (const char *p = str; *p; p++) {
        bool sep = (*p == ':' || *p == '/');
        int cell = sep ? sw : dw;
        char c[2] = { *p, 0 };
        graphics_context_set_text_color(ctx, sep ? sep_col : digit_col);
        graphics_draw_text(ctx, c, font, GRect(x, y, cell, h),
                           GTextOverflowModeFill, GTextAlignmentLeft, NULL);
        x += cell + gap;
    }
}
