// Kojipu Watch: The frame, the Main Clock, weather here, time rows, place weather and the calendar row.

#include "face.h"

#define MAIN_LOCAL 0
#define MAIN_HOME  1

static void fmt_hm(char *out, int sz, int epoch);

GColor s_bg = { GColorBlackARGB8 };
GColor s_fg = { GColorWhiteARGB8 };
GColor s_acc = { GColorRedARGB8 };
int s_wx_day = -1;
int s_rain = -1;
int32_t s_rain_until = 0;
// The phone's rain warning for the weather row: the start of the hour it is for (0 none), and the
// last warning that buzzed (each buzzes once).
int s_rain_at = 0;
int s_cal_edge = 0;                      // calendar slot touches the frame: 1 top, 2 bottom
Marquee s_mq[MQ_N];
GFont s_font_wx;
int s_temp_val = NO_TEMP;
int  s_pzone = -1;                    // current power zone; -1 = not yet applied
int  s_opts = OPT_COLON_ACC;          // OPTIONS bits (above); until the phone sends them, the default colon
static bool is_12h(void) {
    int c = s_opts & OPT_CLOCK_MASK;
    return c == 2 || (c == 0 && !clock_is_24h_style());
}
char s_ampm[3] = "AM";
char s_cond_buf[12] = "";
char s_time_buf[6] = "00:00";
char s_secs_buf[4] = ":00";
uint8_t s_main_mode = MAIN_LOCAL;
int32_t s_main_off = 0;
uint32_t s_tzh = 0;                        // hash of the watch's own time zone name (0: not set)
// Calendar: current (ongoing), next (upcoming timed), tmr (all-day advert).
// Epochs are UTC unix seconds; rendered in local time via localtime().
int s_cur_s = 0;
int s_cur_e = 0;
char s_cur_t[40] =  "";
int s_tmr_s = 0;
char s_tmr_t[40] =  "";
// Calendar title rendered in its own clipped sub-layer: the layer bounds hard-cut
// the text (no ellipsis, no wrap) and a Glance scrolls the text's x smoothly.
static char   s_ct_text[40] = "";          // title text shown in the sub-layer
// A row's whole inside filled (rows 1..h-1: row 0 is its top line). In the first or last slot
// (edge 1, 2) the touching corners are rounded to stay inside the frame.
// Round: the inside of the outline on those rows, line by line (oy: the layer's top on screen).
static void row_fill(GContext *ctx, int oy, int y, int w, int h, int edge, GColor c, int lo, int hi) {
#ifdef PBL_ROUND
    (void)w; (void)edge;
    graphics_context_set_stroke_color(ctx, c);
    for (int yy = y + 1; yy < y + h; yy++) {
        if (oy + yy <= lo || oy + yy >= hi) continue;   // only between the row's own lines (a short row's layer reaches past them)
        int hf = rnd_half(oy + yy) - 1;
        if (hf > 0) graphics_draw_line(ctx, GPoint(RND_C - hf, yy), GPoint(RND_C + hf - 1, yy));
    }
    return;
#endif
    (void)oy; (void)lo; (void)hi;
    graphics_context_set_fill_color(ctx, c);
    graphics_fill_rect(ctx, GRect(3, y + 1, w - 6, h - 1), edge ? 7 : 0,
                       edge == 1 ? GCornersTop : edge == 2 ? GCornersBottom : GCornerNone);
}
// The weather row warns of rain: until the hour it is for is over.
static bool rain_warns(void) {
#if TT_DEV_STATE == 8   // the store GIF: rain is likely, and its second face (the small clock) warns of it
    s_rain = 70; s_rain_until = (int)time(NULL) + 3600;
    s_rain_at = in_layout('M') ? (int)time(NULL) / 3600 * 3600 + 3600 : 0;
#endif
    return s_rain_at && time(NULL) < s_rain_at + 3600 && s_rain > 0 && s_cond_buf[0] && s_temp_val > NO_TEMP;
}
#ifdef PBL_ROUND
// The outline's two sides from the top line down to bot, point to point.
static void outline_sides(GContext *ctx, int bot) {
    int py = line_y(0), ph = rnd_half(py);
    for (int y = py + 1; y <= bot; y++) {
        int h = rnd_half(y);
        graphics_draw_line(ctx, GPoint(RND_C - ph, py), GPoint(RND_C - h, y));
        graphics_draw_line(ctx, GPoint(RND_C + ph - 1, py), GPoint(RND_C + h - 1, y));
        py = y; ph = h;
    }
}
// Round: the rows do not clip at their own boxes (layout.c window_load), so whatever runs out of
// room (the seconds, a scrolling text) is cut here, on top of everything: the background past the
// circle, then the outline's sides again. A cut follows the circle, never a straight line.
void edge_update_proc(Layer *layer, GContext *ctx) {
    if (s_cut <= 0) return;
    int w = layer_get_bounds(layer).size.w;
    int bot = line_y(s_cut) < s_vis_bottom - 1 ? line_y(s_cut) : s_vis_bottom - 1;
    graphics_context_set_stroke_width(ctx, 1);
    // Rows where the circle is equally wide share one rectangle each side (about 300 fills, not 500
    // lines); the mask covers some 16,000 px a frame, a quarter of the full-screen clear.
    graphics_context_set_fill_color(ctx, s_bg);
    for (int y = line_y(0); y <= bot; ) {
        int h = rnd_half(y), y1 = y;
        while (y1 < bot && rnd_half(y1 + 1) == h) y1++;
        if (RND_C - h > 0) graphics_fill_rect(ctx, GRect(0, y, RND_C - h, y1 - y + 1), 0, GCornerNone);
        if (RND_C + h < w) graphics_fill_rect(ctx, GRect(RND_C + h, y, w - RND_C - h, y1 - y + 1), 0, GCornerNone);
        y = y1 + 1;
    }
    graphics_context_set_stroke_color(ctx, s_fg);
    outline_sides(ctx, bot);
}
#endif
void frame_update_proc(Layer *layer, GContext *ctx) {
    GRect b = layer_get_bounds(layer);
    graphics_context_set_stroke_color(ctx, s_fg);
    graphics_context_set_stroke_width(ctx, 1);
    if (s_cut <= 0) return;   // Quick View covers it all
    for (int i = 0; i < s_cut; i++)   // filled here: the weather row's own layer is narrower
        if (s_layout[i] == 'L' && rain_warns()) row_fill(ctx, 0, line_y(i), b.size.w, line_y(i + 1) - line_y(i), i == 0 ? 1 : i == s_cut - 1 ? 2 : 0, s_fg, line_y(i), line_y(i + 1));
    int bot = line_y(s_cut) < s_vis_bottom - 1 ? line_y(s_cut) : s_vis_bottom - 1;   // closes above Quick View, on screen
#ifdef PBL_ROUND
    // The outline's two sides from the top line to the bottom one, point to point; the row
    // lines (and the top and bottom) run from side to side.
    // the sides: drawn on top, by the edge layer (once: a second pass would darken their anti-aliased pixels)
    bool full = s_slots == 9;   // the extra row: the first line and a full last one are the circle's ends
    for (int i = full ? 1 : 0; i <= s_cut; i++) {
        if (i > 0 && i < s_cut && s_layout[i - 1] == 'T' && s_layout[i] == 'T') continue;
        if (full && i == 9 && bot >= line_y(9)) continue;
        int y = i == s_cut ? bot : line_y(i), h = rnd_half(y);
        graphics_draw_line(ctx, GPoint(RND_C - h, y), GPoint(RND_C + h - 1, y));
    }
    return;
#endif
    graphics_draw_round_rect(ctx, GRect(2, line_y(0), b.size.w - 4, bot - line_y(0) + 1), 8);
    for (int i = 1; i < s_cut; i++) {
        if (s_layout[i - 1] == 'T' && s_layout[i] == 'T') continue;   // inside the big time
        graphics_draw_line(ctx, GPoint(2, line_y(i)), GPoint(b.size.w - 3, line_y(i)));
    }
}
#if TT_DEV_STATE == 10
const char *s_dev_icon;
#endif
void time_update_proc(Layer *layer, GContext *ctx) {
    GRect lb = layer_get_bounds(layer);
    GFont big = s_font_time, sm = s_font_text24;
    int dw = digit_w(big), cw = colon_w(big), gap = 2;
    int sdw = digit_w(sm), scw = colon_w(sm), sgap = 1;
    int bh = digit_h(big), sh = digit_h(sm);

    int time_w = 4 * dw + cw + 4 * gap;
    int secs_slot = 2 * sdw + scw + 2 * sgap;
    int group_gap = 4;
    int big_y = vy(big, SZ_TIME, lb.size.h);
    int sm_y = big_y + (bh - sh);

    // The face is left-aligned: the time starts at the left edge (no blank before a one-digit
    // hour without its leading zero; AM/PM or seconds right after the minutes). Centred is a setting, honoured only
    // where no seconds slot has to stay put: in 12 h, or in 24 h with seconds off.
    const char *tb = s_time_buf[0] == ' ' ? s_time_buf + 1 : s_time_buf;
    int tw = mono_w(tb, dw, cw, gap);
    int x0 = (lb.size.w - (time_w + group_gap + secs_slot)) / 2;   // the left edge (8)
#if defined(PBL_PLATFORM_FLINT)
    // The Duo's 144 px hold the time alone: centred, no seconds, AM/PM or icon beside it.
    {   // without the digit gaps (the glyphs' own sides keep them apart): clear of the frame
        int nw = mono_w(tb, dw, cw, 0);
        draw_mono(ctx, tb, big, (lb.size.w - nw) / 2, big_y, bh, dw, cw, 0, s_fg, colon_col());
        return;
    }
#endif
    // One icon where the seconds would be, while none show: the first that applies of Bluetooth
    // lost, DND and charging. AM/PM stays below it.
    bool quiet = s_pzone == PZ_QUIET, st = (s_opts & OPT_CLOCK_ST) && (quiet || !secs_shown());
    const char *icon = NULL;
    if (st && !connection_service_peek_pebble_app_connection()) icon = ICON_BLUETOOTH;
    else if (quiet) icon = (s_opts & OPT_DND_ICON) ? ICON_DND : NULL;
    else if (st && battery_state_service_peek().is_charging) icon = ICON_CHARGING;
#if TT_DEV_STATE == 10
    icon = s_dev_icon;
#endif
    if ((s_opts & OPT_CENTER) && (is_12h() || secs_mode() == SECS_OFF)) {
        bool slot = is_12h() || secs_mode() != SECS_OFF || quiet || icon;
        x0 = (lb.size.w - (tw + (slot ? group_gap + secs_slot : 0))) / 2;
    }

    draw_mono(ctx, tb, big, x0, big_y, bh, dw, cw, gap, s_fg, colon_col());
    int sx = x0 + tw + group_gap;
    int rx = lb.size.w - x0 - 60;   // the status icon ends at the right edge, as the seconds do
    graphics_context_set_text_color(ctx, s_acc);
    if (icon) {
        graphics_draw_text(ctx, icon, sm, GRect(rx, is_12h() ? big_y + 7 : sm_y, 60, sh + 6),   // + 7: level with the digits' top
                           GTextOverflowModeFill, GTextAlignmentRight, NULL);
    }
    if (quiet && !icon) {
        // DND text in the small red font.
        GFont tf = s_font_wx;
        int th = digit_h(tf);
        graphics_context_set_text_color(ctx, s_acc);
        graphics_draw_text(ctx, "DND", tf, GRect(sx, big_y + (bh - th), secs_slot + 16, th + 6),
                           GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    } else if (!quiet && secs_shown()) {
        // with the accent colon the seconds invert too (digits in the text colour, colon in the
        // accent): HH:MM:SS alternates
        if (s_opts & OPT_COLON_ACC) draw_mono(ctx, s_secs_buf, sm, sx, sm_y, sh, sdw, scw, sgap, s_fg, colon_col());
        else draw_mono(ctx, s_secs_buf, sm, sx, sm_y, sh, sdw, scw, sgap, s_acc, colon_col().argb == s_bg.argb ? s_bg : s_acc);   // blinks with the others
    } else if (is_12h()) {
        // 12 h: AM/PM in the idle slot, small red like DND (a Glance shows :SS here briefly)
        GFont tf = s_font_wx;
        int th = digit_h(tf);
        graphics_context_set_text_color(ctx, s_acc);
        graphics_draw_text(ctx, s_ampm, tf, GRect(sx, big_y + (bh - th), secs_slot + 16, th + 6),
                           GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    }
    // else: idle — empty slot (saves the per-second tick almost all the time)
}
// Weather icons by index (the phone maps Open-Meteo's codes): 0 none, 255 day/night from the hour.
static const char *const WX_ICONS[] = { NULL, ICON_SUN, ICON_MOON, ICON_CLOUD, ICON_PART_CLOUD,
    ICON_PART_CLOUD_NIGHT, ICON_RAIN, ICON_SNOW, ICON_THUNDER, ICON_FOG };
// Index 10: the happy face, which the phone sends for a clear day where a row asks for it. 11: icy rain.
const char *wx_icon(uint8_t i, int hour24) {
    if (i == 255) return hour24 < 0 ? NULL : (hour24 >= 6 && hour24 < 18) ? ICON_SUN : ICON_MOON;
    if (i == 10) return ICON_FACE_HAPPY_SMALL;
    if (i == 11) return ICON_ICY_RAIN;
    return i < ARRAY_LENGTH(WX_ICONS) ? WX_ICONS[i] : NULL;
}
// The weather here (row or slot items): its icon, the sun swapped for the happy face when asked.
const char *wx_here_icon(int happy_opt) {
    uint8_t i = (uint8_t)s_wx_icon_i;
    return (i == 1 && (s_opts & happy_opt)) ? ICON_FACE_HAPPY_SMALL : wx_icon(i, -1);
}
// Text in `room` px from x, cut at the room's edge and scrolled by a Glance when it is longer.
// Draw it before its neighbours: the cut is background painted over what reaches past the room
// (a layer's own left edge is no use: the firmware draws a letter it cuts 32 px too far left).
void mq_draw(GContext *ctx, GRect lb, int k, const char *s, GFont f, GColor col, int x, int room) {
    if (s_mq[k].mf != f || strncmp(s_mq[k].mt, s, sizeof(s_mq[k].mt))) {   // new text: measure it, and where its label colons sit
        strncpy(s_mq[k].mt, s, sizeof(s_mq[k].mt) - 1); s_mq[k].mt[sizeof(s_mq[k].mt) - 1] = 0;
        s_mq[k].mf = f; s_mq[k].tw = text_w(f, s); s_mq[k].ncx = 0;
        for (const char *c = k == MQ_HERE ? strchr(s, ':') : NULL; c && s_mq[k].ncx < MQ_COLONS; c = strchr(c + 1, ':')) {
            char pre[64];
            snprintf(pre, sizeof(pre), "%.*s", (int)(c - s), s);
            s_mq[k].cx[s_mq[k].ncx++] = (int16_t)text_w(f, pre);
        }
    }
    int w = s_mq[k].tw;
    s_mq[k].w = w; s_mq[k].room = room;
    if (w <= room) s_mq[k].off = 0;
    int off = s_mq[k].off;
    draw_vcn(ctx, lb, s, f, SZ_WX, col, x - off, w + 6, GTextAlignmentLeft);
    if (off) draw_vcn(ctx, lb, s, f, SZ_WX, col, x - off + w + CT_GAP, w + 6, GTextAlignmentLeft);
    for (int i = 0; i < s_mq[k].ncx; i++) {   // the day's labels: accent colons, over the text's own
        int cx = x - off + s_mq[k].cx[i];
        draw_vcn(ctx, lb, ":", f, SZ_WX, s_acc, cx, 12, GTextAlignmentLeft);
        if (off) draw_vcn(ctx, lb, ":", f, SZ_WX, s_acc, cx + w + CT_GAP, 12, GTextAlignmentLeft);
    }
    if (w <= room) return;
    int y = lb.size.h / 2 - 10;   // the text's height only: the row's line stays
    graphics_context_set_fill_color(ctx, s_bg);
#ifdef PBL_ROUND   // the row does not clip at its box: a cut inside it reaches past the box (the circle cuts at its ends)
    if (x > 0) graphics_fill_rect(ctx, GRect(x - RND_C * 2, y, RND_C * 2, 20), 0, GCornerNone);
    if (x + room < lb.size.w) graphics_fill_rect(ctx, GRect(x + room, y, RND_C * 2, 20), 0, GCornerNone);
#else
    if (x > 0) graphics_fill_rect(ctx, GRect(0, y, x, 20), 0, GCornerNone);
    if (x + room < lb.size.w) graphics_fill_rect(ctx, GRect(x + room, y, lb.size.w - x - room, 20), 0, GCornerNone);
#endif
}
// The temperature always shows whole at the right; the condition takes the room before it.
static void wx_line(GContext *ctx, GRect lb, int k, int x, const char *cond, int temp) {
    int room = lb.size.w - temp_w(temp) - text_w(s_font_wx, " ") - x;
    if (cond[0] && room >= 24) mq_draw(ctx, lb, k, cond, s_font_wx, s_fg, x, room);
    else s_mq[k].w = 0;
    draw_temp(ctx, lb, temp);
}
static void rain_draw(GContext *ctx, GRect lb) {
    GColor acc = readable(s_acc, s_fg) ? s_acc : s_bg;
    char pc[8], at[8];
    snprintf(pc, sizeof(pc), "%d%%", s_rain);
    if (s_rain_at <= (int)time(NULL)) strcpy(at, "SOON"); else fmt_hm(at, sizeof(at), s_rain_at);
    int x = draw_vc(ctx, lb, ICON_UMBRELLA, s_font_text24, SZ_24, acc, 0, text_w(s_font_text24, ICON_UMBRELLA) + 4, GTextAlignmentLeft) + 4;
    x += draw_vc(ctx, lb, pc, s_font_wx, SZ_WX, s_bg, x, text_w(s_font_wx, pc) + 6, GTextAlignmentLeft) + 8;
    if (x + text_w(s_font_wx, at) + 4 <= lb.size.w - temp_w(s_temp_val)) draw_hm(ctx, lb, at, s_font_wx, SZ_WX, acc, s_bg, x);
    draw_temp_col(ctx, lb, s_temp_val, acc, s_bg);
}
// Weather here: icon, condition, temperature (no code: it is always where the phone is).
// While a Glance scrolls texts, the day takes the condition's place: "HIGH: 20° LOW: 14°
// RAIN: 30%", what is known of it (the condition when nothing is).
bool s_wx_day_text = false;
static const char *wx_day_text(void) {
    static char s[64];
    int n = 0, d = s_wx_day < 0 ? -1 : local_day(time(NULL)) - s_wx_day;
    s[0] = 0;
    if (d >= 0 && d <= 1 && s_whi[d] > NO_TEMP && s_wlo[d] > NO_TEMP) n = snprintf(s, sizeof(s), "HIGH: %d° LOW: %d°", s_whi[d], s_wlo[d]);
    if (s_rain >= 0 && time(NULL) < s_rain_until) snprintf(s + n, sizeof(s) - n, "%sRAIN: %d%%", n ? " " : "", s_rain);
    return s[0] ? s : s_cond_buf;
}
void wx_update_proc(Layer *layer, GContext *ctx) {
    GRect lb = layer_get_bounds(layer);
    s_mq[MQ_HERE].w = 0;
    if (s_cond_buf[0] == 0) return;   // nothing until the first weather
    if (s_temp_val <= NO_TEMP) { put(ctx, lb, "--", s_fg, 0); return; }   // too old
    if (rain_warns()) { rain_draw(ctx, lb); return; }
    const char *ic = wx_here_icon(OPT_HAPPY_HERE);   // icons differ in width (the face is wider)
    int iw = ic ? text_w(s_font_text24, ic) : 0;
    wx_line(ctx, lb, MQ_HERE, ic ? iw + 4 : 0, s_wx_day_text ? wx_day_text() : s_cond_buf, s_temp_val);
    if (ic) draw_vcn(ctx, lb, ic, s_font_text24, SZ_24, s_acc, 0, iw + 4, GTextAlignmentLeft);
}
// Place weather: code, icon, condition, temperature (no time).
static void wrow_draw(Layer *layer, GContext *ctx, int k) {
    if (k >= s_nw) return;
    GRect lb = layer_get_bounds(layer);
    const WRow *r = &s_w[k];
    const char *ic = wx_icon(r->icon, -1);
    int x = 48, iw = ic ? text_w(s_font_text24, ic) : 0;
    s_mq[MQ_PLACE + k].w = 0;
    if (r->temp > NO_TEMP) {
        wx_line(ctx, lb, MQ_PLACE + k, ic ? x + iw + 4 : x, r->cond, r->temp);
        if (ic) draw_vcn(ctx, lb, ic, s_font_text24, SZ_24, s_fg, x, iw + 4, GTextAlignmentLeft);
    } else put(ctx, lb, "--", s_fg, x);   // not known yet, or too old
    draw_vcn(ctx, lb, r->code, s_font_text24, SZ_24, s_acc, 0, 46, GTextAlignmentLeft);
}
void w0_proc(Layer *l, GContext *c) { wrow_draw(l, c, 0); }
void w1_proc(Layer *l, GContext *c) { wrow_draw(l, c, 1); }
void w2_proc(Layer *l, GContext *c) { wrow_draw(l, c, 2); }
void w3_proc(Layer *l, GContext *c) { wrow_draw(l, c, 3); }
// The row a time-row slot shows: its own, or home when the watch is in that row's zone
// (Main Clock "home": the first such row swaps 1:1, so no time shows twice).
static const ZRow *zrow_shown(int k) {
    if (k >= s_nz) return NULL;
    if (s_main_mode == MAIN_HOME && s_has_home && s_tzh) {
        for (int i = 0; i < s_nz; i++) {
            if (s_z[i].tzh != s_tzh) continue;
            if (i == k) return &s_home;
            break;                                // only the first row in this zone swaps
        }
    }
    return &s_z[k];
}
static void zrow_draw(Layer *layer, GContext *ctx, int k) {
    const ZRow *r = zrow_shown(k);
    if (!r) return;
    GRect lb = layer_get_bounds(layer);
    GFont f = s_font_text24;
    draw_vcn(ctx, lb, r->code, f, SZ_24, s_acc, 0, 46, GTextAlignmentLeft);
    char val[8] = "--:--";
    int hour24 = -1;
    if (r->off != OFF_UNKNOWN) {
        long sec = ((long)time(NULL) + r->off) % 86400;
        if (sec < 0) sec += 86400;
        hour24 = (int)(sec / 3600);
        hm_text(val, sizeof(val), hour24, (int)((sec % 3600) / 60), true);
    }
    // Monospace HH:MM at a fixed x: the colons and icons line up down the rows.
    int dw = digit_w(f), cw = colon_w(f), gap = 1;
    int ty = vy(f, SZ_24, lb.size.h), th = digit_h(f);
    draw_mono(ctx, val, f, 48, ty, th, dw, cw, gap, s_fg, colon_col());
    int ix = 48 + 4 * dw + cw + 4 * gap + 2;   // just past the time, clear of the right-aligned temp
    // The Duo's narrow row keeps only what fits past the time; the others draw as always.
    int room = PBL_PLATFORM_TYPE_CURRENT == PlatformTypeFlint ? lb.size.w : 10000;
    // Day offset (icon 254): +1 / -1 in the accent when the row's date is not the Main Clock's.
    if (r->icon == 254) {
        if (r->off == OFF_UNKNOWN) return;
        time_t now = time(NULL);
        struct tm *mt = main_tm(now);
        long main_off = (s_main_mode == MAIN_FIXED && s_main_off != OFF_UNKNOWN) ? 0 : (mt ? mt->tm_gmtoff : 0);
        long mday = s_main_mode == MAIN_FIXED && s_main_off != OFF_UNKNOWN ? ((long)now + s_main_off) / 86400 : ((long)now + main_off) / 86400;
        long rday = ((long)now + r->off) / 86400;
        int d = (int)(rday - mday);
        if (d) {
            char ds[6]; snprintf(ds, sizeof(ds), d > 0 ? "+%d" : "%d", d);
            if (ix + 4 + text_w(f, ds) <= room)
                draw_vcn(ctx, lb, ds, f, SZ_24, s_acc, ix + 4, 40, GTextAlignmentLeft);
        }
        return;
    }
    // 12 h with the AM/PM option: AM/PM takes the place of the icon and the temperature.
    if (is_12h() && (s_opts & OPT_CITY_AMPM)) {
        if (hour24 >= 0 && ix + text_w(s_font_wx, "PM") <= room) draw_vcn(ctx, lb, hour24 >= 12 ? "PM" : "AM", s_font_wx, SZ_WX, s_acc, ix, 40, GTextAlignmentLeft);
        return;
    }
    // A long temperature (100°F, -10°F) would reach the icon: the temperature wins.
    const char *ic = wx_icon(r->icon, hour24);
    int iw = ic ? text_w(f, ic) : 0;
    if (ic && ix + iw + 2 <= lb.size.w - temp_w(r->temp))
        draw_vcn(ctx, lb, ic, f, SZ_24, s_fg, ix, iw + 4, GTextAlignmentLeft);
    if (ix + temp_w(r->temp) <= room) draw_temp(ctx, lb, r->temp);
}
void z0_proc(Layer *l, GContext *c) { zrow_draw(l, c, 0); }
void z1_proc(Layer *l, GContext *c) { zrow_draw(l, c, 1); }
void z2_proc(Layer *l, GContext *c) { zrow_draw(l, c, 2); }
void z3_proc(Layer *l, GContext *c) { zrow_draw(l, c, 3); }
void z4_proc(Layer *l, GContext *c) { zrow_draw(l, c, 4); }
void z5_proc(Layer *l, GContext *c) { zrow_draw(l, c, 5); }
void z6_proc(Layer *l, GContext *c) { zrow_draw(l, c, 6); }
void zw_dirty(void) {
    for (int i = 0; i < MAX_Z; i++) if (s_z_layer[i]) layer_mark_dirty(s_z_layer[i]);
    for (int i = 0; i < MAX_W; i++) if (s_w_layer[i]) layer_mark_dirty(s_w_layer[i]);
}
// The Main Clock's time: local, or a fixed zone's.
struct tm *main_tm(time_t now) {
    if (s_main_mode == MAIN_FIXED && s_main_off != OFF_UNKNOWN) { time_t t = now + s_main_off; return gmtime(&t); }   // unknown yet: --:-- (update_time)
    return localtime(&now);
}
void small_update_proc(Layer *layer, GContext *ctx) {
    GRect lb = layer_get_bounds(layer);
    GFont f = s_font_text24;
    const char *tb = s_time_buf[0] == ' ' ? s_time_buf + 1 : s_time_buf;
    int dw = digit_w(f), cw = colon_w(f), gap = 1;
    int ty = vy(f, SZ_24, lb.size.h), th = digit_h(f);
    bool dicon = s_pzone == PZ_QUIET && (s_opts & OPT_DND_ICON);
    const char *tag = dicon ? ICON_DND : s_pzone == PZ_QUIET ? "DND" : is_12h() ? s_ampm : NULL;   // as on the large one
    GFont tf = dicon ? f : s_font_wx;
    int id = s_clock_item;
    if (id) {   // its item at the right edge, shortened or left out when it does not fit (the badge clips); first, as the badge paints beside itself
        int room = lb.size.w - mono_w(tb, dw, cw, gap) - (tag ? 4 + text_w(tf, tag) : 0) - 4, w = item_draw(NULL, lb, id, 0);
        bool glance = s_glance;
        if (id == IT_BATT && w > room) { s_glance = false; w = item_draw(NULL, lb, id, 0); }   // no room for a Glance's level: as at rest
        if (id == IT_BADGE) badge_draw(ctx, lb, lb.size.w - (w < room ? w : room), w < room ? w : room);
        else {   // its longest form that fits (as a slot row shortens), else left out
            int n = item_forms(id), f = 0;
            while (w > room && ++f < n) w = item_draw_f(NULL, lb, id, 0, f);
            if (w <= room) item_draw_f(ctx, lb, id, lb.size.w - w, f < n ? f : 0);
        }
        s_glance = glance;
    }
    draw_mono(ctx, tb, f, 0, ty, th, dw, cw, gap, s_fg, colon_col());
    if (tag) draw_vcn(ctx, lb, tag, tf, dicon ? SZ_24 : SZ_WX, s_acc, mono_w(tb, dw, cw, gap) + 4, 44, GTextAlignmentLeft);
}
// "HH:MM" for an hour 0-23 and minute; in 12 h the hour is 1-12. A one-digit hour keeps its
// leading zero (the default, in both clocks); with OPT_NO_LEAD_ZERO the zero becomes a space
// when `pad` (monospace rows keep their columns) and is dropped otherwise.
void hm_text(char *out, int sz, int h, int m, bool pad) {
    int hh = is_12h() ? (h % 12 ? h % 12 : 12) : h;
    if (hh < 10 && (s_opts & OPT_NO_LEAD_ZERO)) snprintf(out, sz, pad ? " %d:%02d" : "%d:%02d", hh, m);
    else snprintf(out, sz, "%02d:%02d", hh, m);
}
static void fmt_hm(char *out, int sz, int epoch) {
    out[0] = 0;
    if (epoch <= 0) return;
    time_t e = (time_t)epoch;
    struct tm *t = localtime(&e);
    if (t) hm_text(out, sz, t->tm_hour, t->tm_min, false);
}
// The title sub-layer (overflow:hidden): draws the full text on one line at the
// current scroll offset; the layer bounds clip it at the exact pixel edge — no
// ellipsis, no wrap, every pixel of the area used. Box is wider than the text so
// Fill never truncates (that's the only thing that makes Fill add a "…").
static void clear_caltitle(void) { s_ct_text[0] = 0; s_ct_textw = 0; }
// The title in [x, x + areaw], cut there (as mq_draw does it) on the row's own background. Text
// that changed starts at rest. Draw the time after it.
static void draw_caltitle(GContext *ctx, GRect lb, const char *title, GColor col, GColor bg, int x, int areaw) {
    if (strncmp(s_ct_text, title, sizeof(s_ct_text) - 1) != 0) {
        strncpy(s_ct_text, title, sizeof(s_ct_text) - 1);
        s_ct_text[sizeof(s_ct_text) - 1] = 0;
        s_scrolling = false; s_ct_scroll_px = 0;
    }
    s_ct_areaw = areaw; s_ct_textw = text_w(s_font_wx, s_ct_text);
    int w = lb.size.w;
    draw_vcn(ctx, lb, s_ct_text, s_font_wx, SZ_WX, col, x - s_ct_scroll_px, s_ct_textw + 6, GTextAlignmentLeft);
    if (s_scrolling) draw_vcn(ctx, lb, s_ct_text, s_font_wx, SZ_WX, col, x - s_ct_scroll_px + s_ct_textw + CT_GAP, s_ct_textw + 6, GTextAlignmentLeft);
    if (s_ct_textw <= areaw) return;
    int y = lb.size.h / 2 - 8, h = 16;   // the text's height only: the row's lines and round corners stay
#ifdef PBL_ROUND
    // Line by line: the row's own colour inside the outline but outside the title's area,
    // the background past the outline, and the outline itself again.
    GColor in = gcolor_equal(bg, GColorClear) ? s_bg : bg;
    for (int yy = y; yy < y + h; yy++) {
        int hf = rnd_half(s_cal_oy + yy), l = RND_C - hf, r = RND_C + hf - 1;
        graphics_context_set_stroke_color(ctx, s_bg);
        if (l > 0) graphics_draw_line(ctx, GPoint(0, yy), GPoint(l - 1, yy));
        if (r < w - 1) graphics_draw_line(ctx, GPoint(r + 1, yy), GPoint(w - 1, yy));
        graphics_context_set_stroke_color(ctx, in);
        if (x - 1 > l) graphics_draw_line(ctx, GPoint(l + 1, yy), GPoint(x - 1, yy));
        if (x + areaw < r) graphics_draw_line(ctx, GPoint(x + areaw, yy), GPoint(r - 1, yy));
        graphics_context_set_stroke_color(ctx, s_fg);
        graphics_draw_pixel(ctx, GPoint(l, yy));
        graphics_draw_pixel(ctx, GPoint(r, yy));
    }
    return;
#endif
    graphics_context_set_fill_color(ctx, gcolor_equal(bg, GColorClear) ? s_bg : bg);
    graphics_fill_rect(ctx, GRect(3, y, x - 3, h), 0, GCornerNone);
    if (x + areaw < w - 3) graphics_fill_rect(ctx, GRect(x + areaw, y, w - 3 - x - areaw, h), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, s_bg);   // past the frame
    graphics_fill_rect(ctx, GRect(0, y, 2, h), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(w - 2, y, 2, h), 0, GCornerNone);
    graphics_context_set_fill_color(ctx, s_fg);   // and the frame's own lines
    graphics_fill_rect(ctx, GRect(2, y, 1, h), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(w - 3, y, 1, h), 0, GCornerNone);
}
void cal_update_proc(Layer *layer, GContext *ctx) {
    GRect lb = layer_get_bounds(layer);
    GFont f = s_font_wx;
    int now = (int)time(NULL);
    const int XI = PBL_IF_ROUND_ELSE(s_cal_l, 0) + 8;   // text inset (matches the other rows)
    // The right end of a title that runs to the frame: its line (round: the outline mid-row).
    int tr = PBL_IF_ROUND_ELSE(RND_C + rnd_half(s_cal_oy + lb.size.h / 2) - 1, lb.size.w - 3);

#if TT_DEV_STATE == 7   // store pictures: the made-up meeting stays 47 min ahead, also after the capture moves the clock
    if (s_nxt_s <= now || s_nxt_s > now + 3 * 3600) { s_nxt_s = now / 60 * 60 + 47 * 60; s_nxt_e = s_nxt_s + 1800; }
#endif
    bool next_upcoming = (s_nxt_s > 0 && s_nxt_s > now);
    bool next_ongoing  = (s_nxt_s > 0 && s_nxt_s <= now && now < s_nxt_e); // just started
    bool cur_ongoing   = (s_cur_s > 0 && s_cur_s <= now && now < s_cur_e);
    bool next_pre  = next_upcoming && (s_nxt_s - now) <= s_meet_lead;
    bool have_tmr  = (s_tmr_s > 0 && s_tmr_s > now && (s_tmr_s - now) <= 24 * 60 * 60);

    // The normal upcoming event only appears from 00:00 the day BEFORE it (i.e. today
    // or tomorrow), so a far-off event doesn't squat in the row all weekend.
    time_t now_t = now;
    struct tm *lt = localtime(&now_t);
    int into_day = lt ? lt->tm_hour * 3600 + lt->tm_min * 60 + lt->tm_sec : 0;
    int show_cutoff = now - into_day + 2 * 24 * 3600;   // local midnight + 2 days
    bool next_soon = next_upcoming && (s_nxt_s < show_cutoff);

    GColor bg = GColorClear, tcol = s_acc, ncol = s_fg;
    const char *title = NULL;
    int  time_epoch = 0;        // HH:MM to render (start, or end while in-event)
    bool time_right = false;    // in-event: end time, right-aligned
    bool is_tmr = false;

    if (next_pre) {                       // 15-min warning — overrides an active event
        // text-colour fill: accent time if it reads there, else the background colour
        bg = s_fg; ncol = s_bg; tcol = readable(s_acc, s_fg) ? s_acc : s_bg;
        title = s_nxt_t;  time_epoch = s_nxt_s;
    } else if (next_ongoing) {            // next has started — show it as the current event
        bg = s_acc; tcol = ncol = on_color(s_acc);
        title = s_nxt_t;  time_epoch = s_nxt_e; time_right = true;
    } else if (cur_ongoing) {             // in the event — red, end time on the right
        bg = s_acc; tcol = ncol = on_color(s_acc);
        title = s_cur_t;  time_epoch = s_cur_e; time_right = true;
    } else if (next_soon && (!have_tmr || s_nxt_s <= s_tmr_s)) {
        title = s_nxt_t;  time_epoch = s_nxt_s;          // normal upcoming (today/tomorrow)
    } else if (have_tmr) {
        title = s_tmr_t;  is_tmr = true;                 // all-day advert: "TMR <name>"
    }
    if (!title || title[0] == 0) { clear_caltitle(); return; }  // blank row

    if (!gcolor_equal(bg, GColorClear)) {
        row_fill(ctx, PBL_IF_ROUND_ELSE(s_cal_oy, 0), 0, lb.size.w, lb.size.h, s_cal_edge, bg, PBL_IF_ROUND_ELSE(s_cal_y0, 0), PBL_IF_ROUND_ELSE(s_cal_y1, 0));
    }

    char hm[8];
    if (is_tmr) strcpy(hm, "TMR"); else fmt_hm(hm, sizeof(hm), time_epoch);

    if (time_right) {
        // in-event: title (white) left, end time (black) right-aligned
        int wt = text_w(f, hm);
        int rx = lb.size.w - XI - wt;   // round: the box is centred, so its right inset is XI too
        draw_caltitle(ctx, lb, title, ncol, bg, XI, rx - XI - 6);
        draw_hm(ctx, lb, hm, f, SZ_WX, tcol, ncol, rx);
    } else {
        int w = draw_hm(ctx, lb, hm, f, SZ_WX, tcol, ncol, XI);   // its width; drawn again over the title's cut
        int tx = XI + w + text_w(f, " ");
        // Title clips at the fill's right edge (col w-4), not XI inset — otherwise the
        // text vanishes into a gap before the visible (white-fill) edge.
        draw_caltitle(ctx, lb, title, ncol, bg, tx, tr - tx);
        draw_hm(ctx, lb, hm, f, SZ_WX, tcol, ncol, XI);
    }
}
