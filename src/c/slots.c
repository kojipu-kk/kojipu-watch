// Kojipu Watch: Slot rows (H in the layout) and their items, the notification and text rows.

#include "face.h"
#include "fit.h"

#define BD_MARGIN 1                       // clear space either side of the badge, past the 4 px item gap

int s_steps = -1;
int s_dist_m = -1;
int s_kcal = -1;
int s_sleep_s = -1;          // -1: not known
int s_active_s = -1;
int s_deep_s = -1;
int s_hr_avg = -1;
int s_hr_min = -1;
int s_hr_max = -1;
int s_steps_typ = -1;
bool s_dist_imperial = false;
int s_steps_day_typ = -1;                 // steps on a typical whole day (the goal when none is set)
// Where the phone is, for the day: sunrise, sunset and tomorrow's sunrise (minutes after
// local midnight, -1 unknown), today's high and low, the highest rain chance in the next
// 3 hours (-1 unknown), air quality (-1 unknown). From WX_EXTRA and AQI.
// From WX_EXTRA: sunrise and sunset for two days (epoch s, 0 unknown); high and low for two
// local days (day 0 is s_wx_day), so today's are the ones whose day is the watch's date;
// the rain chance until s_rain_until (epoch s).
int32_t s_wsun[4] = { 0, 0, 0, 0 };          // sunrise 0, sunset 0, sunrise 1, sunset 1
int s_aqi = -1;
// Compact time zones (one slot each): code and UTC offset (s), from SZONES.
char s_sz_code[MAX_SZ][4];
int32_t s_sz_off[MAX_SZ] = { -0x7fffffff, -0x7fffffff, -0x7fffffff, -0x7fffffff, -0x7fffffff, -0x7fffffff };
int s_cd_at = 0;                           // countdown target (epoch s), 0 none
char s_cd_lbl[4] = "";
int s_steps_goal = 0;                      // 0: a typical day
GFont s_font_text24;
GFont s_font_badge;
int s_battery_level = 100;
int s_hr_bpm = 0;
char s_badge_icon[8] =  "";
char s_date_buf[8] = "00/00";
char s_dow_buf[8] = "---";
// More date items (upper case, the watch's language): weekday and month in full and short,
// day of the month, ISO week, year, the full date (its order from the date setting), ISO date.
char s_dayl_buf[12] =  "";
char s_mon_buf[8] =  "";
char s_monl_buf[12] =  "";
char s_dnum_buf[4] =  "";
char s_week_buf[4] =  "";
char s_year_buf[6] =  "";
char s_fdate_buf[20] =  "";
char s_iso_buf[12] =  "";
// ---- slot rows ('H' in the layout) ---------------------------------------------
// A slot row has a left, middle and right position, each empty or holding an item chosen in
// the settings. Widths follow the content: left and right items sit at the edges, a middle
// one is centred in the space between them (pushed left if it would touch the right one).
// put(): draws a run of text at x, or with ctx NULL only measures it.
int put(GContext *ctx, GRect lb, const char *t, GColor col, int x) {
    if (!ctx) return text_w(s_font_text24, t);
    return draw_vc(ctx, lb, t, s_font_text24, SZ_24, col, x, text_w(s_font_text24, t) + 6, GTextAlignmentLeft);
}
// Accent label + value, like "HR 64". A value below 0 is not known yet: "--". Labels are two
// letters so two items with times ("SL 7:12", "AT 0:42") fit one row side by side.
static int label_value(GContext *ctx, GRect lb, const char *label, const char *val, int x) {
    int w = put(ctx, lb, label, s_acc, x) + 4;
    return w + put(ctx, lb, val, s_fg, x + w);
}
// A time as an item's value: the digits in the text colour, the colon in the colon colour
// (the accent when asked, blinking with the others).
static int put_hm(GContext *ctx, GRect lb, const char *t, int x) {
    const char *c = strchr(t, ':');
    if (!ctx || !c || c - t > 2) return put(ctx, lb, t, s_fg, x);
    char hh[4]; memcpy(hh, t, c - t); hh[c - t] = 0;
    int w = put(ctx, lb, hh, s_fg, x);
    w += put(ctx, lb, ":", colon_col(), x + w);
    return w + put(ctx, lb, c + 1, s_fg, x + w);
}
// An item's icon (1 px lower, like the steps icon) and its value: the icon in the accent.
static int icon_value(GContext *ctx, GRect lb, const char *ic, const char *val, int x) {
    GRect li = lb; li.size.h += 2;
    int w = (ctx ? draw_vc(ctx, li, ic, s_font_text24, SZ_24, s_acc, x, text_w(s_font_text24, ic) + 4, GTextAlignmentLeft)
                 : text_w(s_font_text24, ic)) + 4;
    return w + put(ctx, lb, val, s_fg, x + w);
}
// Heart rate's label: "HR", or the heart icon (1 px lower, like the steps icon) when asked.
// The large heart (9 rows); while the heart rate is live (a Glance) it pulses each second with
// the small one, centred in the large one's room so the number stays put.
static int hr_label_value(GContext *ctx, GRect lb, const char *val, int x) {
    if (s_opts & OPT_HR_LABEL) return label_value(ctx, lb, "HR", val, x);
    int big = text_w(s_font_text24, ICON_HEART_BIG);
    if (ctx) {
        bool small = s_hr_live && (time(NULL) & 1);
        int iw = small ? text_w(s_font_text24, ICON_HEART) : big;
        GRect li = lb; if (small) li.size.h += 2;   // the small heart sits 1 px lower, like the steps icon
        draw_vcn(ctx, li, small ? ICON_HEART : ICON_HEART_BIG, s_font_text24, SZ_24, s_acc, x + (big - iw) / 2, iw + 4, GTextAlignmentLeft);
    }
    int w = big + 4;
    return w + put(ctx, lb, val, s_fg, x + w);
}
static void num_text(char *b, int sz, int v) { if (v >= 0) snprintf(b, sz, "%d", v); else strncpy(b, "--", sz); }
static void hm_dur(char *b, int sz, int secs) {   // a duration as h:mm, "--" when not known
    if (secs < 0) strncpy(b, "--", sz);
    else snprintf(b, sz, "%d:%02d", secs / 3600, (secs % 3600) / 60);
}
// The badge: accent icon (1 px lower, so the 12-row heart and the 10-row text share one
// centre line) + small text. Measured at its full width; drawn into `w` px, the text in
// cut at its room and scrolled by a Glance when it does not fit. Draw it before its neighbours (mq_draw).
static int badge_icon_w(void) { return s_badge_icon[0] ? text_w(s_font_text24, s_badge_icon) : 0; }
int badge_draw(GContext *ctx, GRect lb, int x, int w) {
    int hw = badge_icon_w(), igap = hw ? 3 : 0;
    if (!ctx) return hw + igap + text_w(s_font_badge, s_badge_txt);
    s_mq[MQ_BADGE].w = 0;
    if (w < hw) return w;          // no room even for the icon: draw nothing over the neighbours
    if (w > hw + igap) mq_draw(ctx, lb, MQ_BADGE, s_badge_txt, s_font_badge, s_fg, x + hw + igap, w - hw - igap);
    if (hw) {
        GRect lbi = lb;
        lbi.size.h += 2;           // vy() centres on the height: 2 px taller = 1 px lower
        draw_vcn(ctx, lbi, s_badge_icon, s_font_text24, SZ_24, s_acc, x, hw + 4, GTextAlignmentLeft);
    }
    return w;
}
// A day number for the local calendar date of `t` (days since 1970-01-01), so a countdown
// counts dates ("12D" to the 12th from the 30th), not whole 24-hour spans.
int local_day(time_t t) {
    struct tm *m = localtime(&t);
    int y = m->tm_year + 1900, mo = m->tm_mon + 1, d = m->tm_mday;
    y -= mo <= 2;                                     // days_from_civil (H. Hinnant)
    int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
    int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
// An item in one of its forms (0: the full one; item_forms() says how many it has, fit.c picks).
int item_draw_f(GContext *ctx, GRect lb, int id, int x, int form) {
    char b[16];
    switch (id) {
    case IT_DAY: return put(ctx, lb, s_dow_buf, s_fg, x);
    case IT_DATE: {   // digits in the text colour, the slash in the accent
        GFont f = s_font_text24;
        int dw = digit_w(f), sw = digit_slash_w(f), gap = 1;
        int w = mono_w(s_date_buf, dw, sw, gap);
        if (ctx) draw_mono(ctx, s_date_buf, f, x, vy(f, SZ_24, lb.size.h), digit_h(f), dw, sw, gap, s_fg, s_acc);
        return w;
    }
    case IT_BADGE: return badge_draw(ctx, lb, x, badge_draw(NULL, lb, x, 0));
    case IT_DAY_LONG:  return put(ctx, lb, form ? s_dow_buf : s_dayl_buf, s_fg, x);
    case IT_MONTH:     return put(ctx, lb, s_mon_buf, s_fg, x);
    case IT_MONTH_LONG: return put(ctx, lb, form ? s_mon_buf : s_monl_buf, s_fg, x);
    case IT_DAY_NUM:   return put(ctx, lb, s_dnum_buf, s_fg, x);
    case IT_YEAR:      return put(ctx, lb, s_year_buf, s_fg, x);
    case IT_FULL_DATE:
        if (form) {   // 1: the year in two digits, "DEC 6 26"; 2: without it, "DEC 6"
            strncpy(b, s_fdate_buf, sizeof(b)); b[sizeof(b) - 1] = 0;
            char *sp = strrchr(b, ' ');
            if (sp && form == 1 && strlen(sp + 1) == 4) memmove(sp + 1, sp + 3, 3);
            else if (sp) *sp = 0;
            return put(ctx, lb, b, s_fg, x);
        }
        return put(ctx, lb, s_fdate_buf, s_fg, x);
    case IT_WEEK: {    // accent W, then the number
        int w = put(ctx, lb, "W", s_acc, x) + 2;
        return w + put(ctx, lb, s_week_buf, s_fg, x + w);
    }
    case IT_ISO_DATE: {   // the dashes in the accent, like the date's slash
        int w = 0;
        char part[6];
        const char *p = form && strlen(s_iso_buf) > 5 ? s_iso_buf + 5 : s_iso_buf;   // form 1: month and day
        while (*p) {
            int n = 0;
            while (p[n] && p[n] != '-' && n < 5) { part[n] = p[n]; n++; }
            part[n] = 0;
            w += put(ctx, lb, part, s_fg, x + w);
            p += n;
            if (*p == '-') { w += put(ctx, lb, "-", s_acc, x + w); p++; }
        }
        return w;
    }
    // Weather where the phone is, as the weather row shows it: nothing until the first reading.
    case IT_WX_ICON: case IT_WX_COND: {
        const char *ic = wx_here_icon(OPT_HAPPY_ITEMS);
        if (s_cond_buf[0] == 0 || s_temp_val <= NO_TEMP) return 0;
        int w = 0;
        if (ic) w = ctx ? draw_vc(ctx, lb, ic, s_font_text24, SZ_24, s_acc, x, text_w(s_font_text24, ic) + 4, GTextAlignmentLeft)
                        : text_w(s_font_text24, ic);
        if (id == IT_WX_ICON || form) return w;   // form 1 of the condition: the icon only
        if (w) w += 4;
        int cw = text_w(s_font_wx, s_cond_buf);
        if (ctx) draw_vcn(ctx, lb, s_cond_buf, s_font_wx, SZ_WX, s_fg, x + w, cw + 6, GTextAlignmentLeft);
        return w + cw;
    }
    case IT_SUN: {   // the next sunrise (SR) or sunset (SS), in the watch's time
        time_t now = time(NULL);
        int k = 0;
        while (k < 4 && (!s_wsun[k] || s_wsun[k] <= now)) k++;
        if (k == 4) strncpy(b, "--", sizeof(b));
        else { time_t at = s_wsun[k]; struct tm *t = localtime(&at); hm_text(b, sizeof(b), t->tm_hour, t->tm_min, false); }
        {   // the sunrise or sunset icon (or SR / SS), then the time with its colon like the other times
            int w;
            if (s_opts & OPT_SUN_LABEL) w = put(ctx, lb, k % 2 ? "SS" : "SR", s_acc, x) + 4;
            else {
                const char *ic = k % 2 ? ICON_SUNSET : ICON_SUNRISE;
                GRect li = lb; li.size.h += 2;
                w = (ctx ? draw_vc(ctx, li, ic, s_font_text24, SZ_24, s_acc, x, text_w(s_font_text24, ic) + 4, GTextAlignmentLeft)
                         : text_w(s_font_text24, ic)) + 4;
            }
            return w + put_hm(ctx, lb, b, x + w);
        }
    }
    case IT_RAIN: {   // the highest chance in the 3 hours from the last reading; none once they are over
        if (s_rain < 0 || time(NULL) >= s_rain_until) strncpy(b, "--", sizeof(b));
        else snprintf(b, sizeof(b), "%d%%", s_rain);
        return (s_opts & OPT_RN_LABEL) ? label_value(ctx, lb, "RN", b, x) : icon_value(ctx, lb, ICON_RAIN, b, x);
    }
    case IT_AQI:
        num_text(b, sizeof(b), s_aqi);
        return label_value(ctx, lb, "AQ", b, x);
    case IT_HILO: {   // today's high and low: "12°/4°", the slash in the accent
        int d = s_wx_day < 0 ? -1 : local_day(time(NULL)) - s_wx_day;
        if (d < 0 || d > 1 || s_whi[d] <= NO_TEMP || s_wlo[d] <= NO_TEMP) return put(ctx, lb, "--", s_fg, x);
        snprintf(b, sizeof(b), "%d°", s_whi[d]);
        int w = put(ctx, lb, b, s_fg, x);
        if (form) return w;   // form 1: the high only
        w += put(ctx, lb, "/", s_acc, x + w);
        snprintf(b, sizeof(b), "%d°", s_wlo[d]);
        return w + put(ctx, lb, b, s_fg, x + w);
    }
    case IT_ZONE1: case IT_ZONE2: case IT_ZONE3: case IT_ZONE4: case IT_ZONE5: case IT_ZONE6: {
        // a time row's compact form, code + time: "TYO 15:49"
        int k = zone_k(id);
        if (!s_sz_code[k][0]) return 0;
        if (s_sz_off[k] == -0x7fffffff) strncpy(b, "--:--", sizeof(b));
        else {
            long sec = ((long)time(NULL) + s_sz_off[k]) % 86400;
            if (sec < 0) sec += 86400;
            hm_text(b, sizeof(b), (int)(sec / 3600), (int)((sec % 3600) / 60), false);
        }
        // compact: the code in the badge font, the time at 19 px
        int w = text_w(s_font_badge, s_sz_code[k]) + 3;
        if (ctx) {
            draw_vcn(ctx, lb, s_sz_code[k], s_font_badge, SZ_WX, s_acc, x, w + 6, GTextAlignmentLeft);
            // hours, colon (its own colour), minutes
            char *c = strchr(b, ':'), hh[4] = "";
            if (c && c - b < 3) {
                memcpy(hh, b, c - b); hh[c - b] = 0;
                int xx = x + w;
                xx += draw_vc(ctx, lb, hh, s_font_wx, SZ_WX, s_fg, xx, text_w(s_font_wx, hh) + 6, GTextAlignmentLeft);
                xx += draw_vc(ctx, lb, ":", s_font_wx, SZ_WX, colon_col(), xx, text_w(s_font_wx, ":") + 6, GTextAlignmentLeft);
                draw_vcn(ctx, lb, c + 1, s_font_wx, SZ_WX, s_fg, xx, text_w(s_font_wx, c + 1) + 6, GTextAlignmentLeft);
            } else draw_vcn(ctx, lb, b, s_font_wx, SZ_WX, s_fg, x + w, text_w(s_font_wx, b) + 6, GTextAlignmentLeft);
        }
        return w + text_w(s_font_wx, b);
    }
    case IT_PLACE1: case IT_PLACE2: case IT_PLACE3: case IT_PLACE4: {
        // place weather's compact form: code, icon, temperature
        int k = id - IT_PLACE1;
        if (k >= s_nw) return 0;
        const WRow *r = &s_w[k];
        int w = text_w(s_font_badge, r->code) + 3;   // the code in the badge font, like a compact time
        if (ctx) draw_vcn(ctx, lb, r->code, s_font_badge, SZ_WX, s_acc, x, w + 6, GTextAlignmentLeft);
        const char *ic = form ? NULL : wx_icon(r->icon, -1);   // form 1: without the icon
        if (ic) {
            int iw = text_w(s_font_text24, ic);
            if (ctx) draw_vcn(ctx, lb, ic, s_font_text24, SZ_24, s_fg, x + w, iw + 4, GTextAlignmentLeft);
            w += iw + 3;
        }
        if (r->temp <= NO_TEMP) return w + (ctx ? put(ctx, lb, "--", s_fg, x + w) : put(NULL, lb, "--", s_fg, 0));
        int tw = temp_w(r->temp);
        if (ctx) { GRect tr = GRect(0, 0, x + w + tw, lb.size.h); draw_temp(ctx, tr, r->temp); }
        return w + tw;
    }
    case IT_MEETING: {
        // the next meeting's compact form: the time the full row shows, in the same order (the
        // 15-minute warning first): a start in the accent, an end (while it is on) in the text
        // colour, TMR for tomorrow's all-day event, -- for none
        int now = (int)time(NULL), ep = 0; bool on = false;
        time_t nt = now; struct tm *lt = localtime(&nt);
        int cutoff = now - (lt ? lt->tm_hour * 3600 + lt->tm_min * 60 + lt->tm_sec : 0) + 2 * 86400;
        bool have_tmr = s_tmr_s > now && s_tmr_s - now <= 86400 && s_tmr_t[0];
        if (s_nxt_s > now && s_nxt_s - now <= s_meet_lead) ep = s_nxt_s;
        else if (s_nxt_s > 0 && s_nxt_s <= now && now < s_nxt_e) { ep = s_nxt_e; on = true; }
        else if (s_cur_s > 0 && s_cur_s <= now && now < s_cur_e) { ep = s_cur_e; on = true; }
        else if (s_nxt_s > now && s_nxt_s < cutoff && (!have_tmr || s_nxt_s <= s_tmr_s)) ep = s_nxt_s;
        if (!ep) return put(ctx, lb, have_tmr ? "TMR" : "--", have_tmr ? s_acc : s_fg, x);
        time_t te = ep; struct tm *tm = localtime(&te);
        hm_text(b, sizeof(b), tm->tm_hour, tm->tm_min, false);
        if (!ctx) return put(NULL, lb, b, s_fg, x);
        return draw_hm(ctx, lb, b, s_font_text24, SZ_24, on ? s_fg : s_acc, on ? s_acc : s_fg, x);
    }
    case IT_NOTIF: {   // the phone's notifications: bell and count (nothing until known, -- without permission)
        if (s_notif_n == -1) return 0;
        char n[8]; num_text(n, sizeof(n), s_notif_n);
        if (s_notif_n > 99) strncpy(n, "99+", sizeof(n));
        int w = (ctx ? draw_vc(ctx, lb, ICON_BELL, s_font_text24, SZ_24, s_acc, x, ICON_SMALL_W + 4, GTextAlignmentLeft)
                     : text_w(s_font_text24, ICON_BELL)) + 4;
        return w + put(ctx, lb, n, s_fg, x + w);
    }
    case IT_TEXT: return s_text[0] ? put(ctx, lb, s_text, s_fg, x) : 0;   // the text complication, compact
    case IT_WX_HERE: {   // weather here's compact form: icon and temperature, nothing until the first reading
        if (s_temp_val <= NO_TEMP) return s_cond_buf[0] ? put(ctx, lb, "--", s_fg, x) : 0;   // too old, or none yet
        const char *ic = form ? NULL : wx_here_icon(OPT_HAPPY_ITEMS);   // form 1: the temperature only
        int w = 0;
        if (ic) { int iw = text_w(s_font_text24, ic); if (ctx) draw_vcn(ctx, lb, ic, s_font_text24, SZ_24, s_acc, x, iw + 4, GTextAlignmentLeft); w = iw + 3; }
        int tw = temp_w(s_temp_val);
        if (ctx) { GRect tr = GRect(0, 0, x + w + tw, lb.size.h); draw_temp(ctx, tr, s_temp_val); }
        return w + tw;
    }
    case IT_COUNTDOWN: {   // days while a day or more is left, then h:mm, 0 once it is here
        if (!s_cd_at) strncpy(b, "--", sizeof(b));
        else {
            long left = (long)s_cd_at - (long)time(NULL);
            if (left <= 0) strncpy(b, "0", sizeof(b));
            else if (left >= 86400 && local_day((time_t)s_cd_at) > local_day(time(NULL)))   // calendar days
                snprintf(b, sizeof(b), "%dD", local_day((time_t)s_cd_at) - local_day(time(NULL)));
            else snprintf(b, sizeof(b), "%ld:%02ld", left / 3600, (left % 3600) / 60);
        }
        if (!s_cd_lbl[0] || form) return put(ctx, lb, b, s_fg, x);   // form 1: without the label
        return label_value(ctx, lb, s_cd_lbl, b, x);
    }
    case IT_STEPS_GOAL: case IT_STEPS_LEFT: {   // % of the goal, or the steps still to go (+ past it)
        int goal = s_steps_goal ? s_steps_goal : s_steps_day_typ;
        if (s_steps < 0 || goal <= 0) strncpy(b, "--", sizeof(b));
        else if (id == IT_STEPS_GOAL) snprintf(b, sizeof(b), "%d%%", (int)((long)s_steps * 100 / goal));
        else { int d = goal - s_steps; snprintf(b, sizeof(b), "%s%d", d > 0 ? "-" : "+", d > 0 ? d : -d); }
        GRect li = lb;
        li.size.h += 2;
        int w = (ctx ? draw_vc(ctx, li, ICON_STEPS, s_font_text24, SZ_24, s_acc, x, ICON_SMALL_W + 4, GTextAlignmentLeft)
                     : text_w(s_font_text24, ICON_STEPS)) + 4;
        return w + put(ctx, lb, b, s_fg, x + w);
    }
    case IT_WX_TEMP: {   // "6°" in the accent, "C" in the text colour
        if (s_temp_val <= NO_TEMP) return s_cond_buf[0] ? put(ctx, lb, "--", s_fg, x) : 0;   // too old, or none yet
        int tw = temp_w(s_temp_val);
        if (ctx) { GRect r = GRect(0, 0, x + tw, lb.size.h); draw_temp(ctx, r, s_temp_val); }
        return tw;
    }
    case IT_HR: {
        // "HR" + bpm, "--" until a reading lands; hidden in QUIET. During a Glance the number
        // updates every second, with an accent "!" so a live number is never mistaken for
        // the lazy (up to 15 min old) one. `pebble emu-heart-rate` injects readings.
        if (!s_show_hr) return 0;
        num_text(b, sizeof(b), s_hr_bpm > 0 ? s_hr_bpm : -1);
        int w = hr_label_value(ctx, lb, b, x);
        if (s_hr_live) w += 3 + put(ctx, lb, "!", s_acc, x + w + 3);
        return w;
    }
    case IT_STEPS: {   // the steps icon (or ST) + count
        num_text(b, sizeof(b), s_steps);
        return (s_opts & OPT_ST_LABEL) ? label_value(ctx, lb, "ST", b, x) : icon_value(ctx, lb, ICON_STEPS, b, x);
    }
    case IT_KCAL:  num_text(b, sizeof(b), s_kcal);  return label_value(ctx, lb, "KC", b, x);
    case IT_DIST:
        if (s_dist_m < 0) strncpy(b, "--", sizeof(b));
        else {   // one decimal, in the unit the watch's Health shows
            int d = s_dist_imperial ? (int)((long)s_dist_m * 10 / 1609) : s_dist_m / 100;
            snprintf(b, sizeof(b), "%d.%d", d / 10, d % 10);
        }
        return label_value(ctx, lb, s_dist_imperial ? "MI" : "KM", b, x);
    case IT_SLEEP:  hm_dur(b, sizeof(b), s_sleep_s);  return label_value(ctx, lb, "SL", b, x);
    case IT_DEEP:   hm_dur(b, sizeof(b), s_deep_s);   return label_value(ctx, lb, "DS", b, x);
    case IT_ACTIVE: hm_dur(b, sizeof(b), s_active_s); return label_value(ctx, lb, "AT", b, x);
    case IT_HR_AVG:   // average heart rate over the last 2 hours; hidden in QUIET like the live one
        if (!s_show_hr) return 0;
        num_text(b, sizeof(b), s_hr_avg); return label_value(ctx, lb, "AV", b, x);
    case IT_HR_RANGE:   // lowest-highest heart rate over the last 2 hours
        if (!s_show_hr) return 0;
        if (s_hr_min > 0 && s_hr_max > 0) snprintf(b, sizeof(b), "%d-%d", s_hr_min, s_hr_max);
        else strncpy(b, "--", sizeof(b));
        return hr_label_value(ctx, lb, b, x);
    case IT_STEPS_TYP: {   // steps today against a typical day by this time: +ahead / -behind
        if (s_steps < 0 || s_steps_typ < 0) strncpy(b, "--", sizeof(b));
        else { int d = s_steps - s_steps_typ; snprintf(b, sizeof(b), "%s%d", d < 0 ? "-" : "+", d < 0 ? -d : d); }
        GRect li = lb;
        li.size.h += 2;
        int w = (ctx ? draw_vc(ctx, li, ICON_STEPS, s_font_text24, SZ_24, s_acc, x, ICON_SMALL_W + 4, GTextAlignmentLeft)
                     : text_w(s_font_text24, ICON_STEPS)) + 4;
        return w + put(ctx, lb, b, s_fg, x + w);
    }
    case IT_BATT: {
        // The icon (fill in 1-row steps, full at 95%+) or the number + "%"; the accent when
        // low. While charging and during a Glance the icon gets the number before it.
        bool low = s_battery_level <= 30;
        bool icon = !(s_opts & OPT_BATT_NUMBER);
        bool num = !icon || (!form && (s_glance || battery_state_service_peek().is_charging));   // form 1: the icon alone
        int w = 0;
        if (num) {
            snprintf(b, sizeof(b), "%d", s_battery_level);
            w += put(ctx, lb, b, low ? s_acc : s_fg, x);
            w += put(ctx, lb, "%", low ? s_fg : s_acc, x + w);
            if (icon) w += 2;
        }
        if (icon) {
            static const char *const BATT[] = { ICON_BATTERY_0, ICON_BATTERY_1, ICON_BATTERY_2,
                ICON_BATTERY_3, ICON_BATTERY_4, ICON_BATTERY_5, ICON_BATTERY_6 };
            int lvl = (s_battery_level * 6 + 50) / 100;
            if (lvl < 0) lvl = 0;
            if (lvl > 6) lvl = 6;
            const char *bicon = s_battery_level >= 95 ? ICON_BATTERY_FULL : BATT[lvl];
            if (ctx) draw_vcn(ctx, lb, bicon, s_font_text24, SZ_24, low ? s_acc : s_fg, x + w, ICON_BIG_W + 4, GTextAlignmentLeft);
            w += ICON_BIG_W;
        }
        return w;
    }
    case IT_STATUS: {   // Bluetooth lost, DND, charging: only while active
        const char *icons[3]; int n = 0;
        // each can be switched off in the item's settings
        if (!(s_opts & OPT_ST_NO_BT) && !connection_service_peek_pebble_app_connection()) icons[n++] = ICON_BLUETOOTH;
        if (!(s_opts & OPT_ST_NO_DND) && (quiet_time_is_active() || TT_DEV_PZONE == 2)) icons[n++] = ICON_DND;
        if (!(s_opts & OPT_ST_NO_CHG) && battery_state_service_peek().is_charging) icons[n++] = ICON_CHARGING;
        int ig = 4, w = 0;
        for (int i = 0; i < n; i++) {   // icons differ in width (the round DND one is wider)
            int iw = text_w(s_font_text24, icons[i]);
            if (ctx) draw_vcn(ctx, lb, icons[i], s_font_text24, SZ_24, s_acc, x + w, iw + 4, GTextAlignmentLeft);
            w += iw + ig;
        }
        return n ? w - ig : 0;
    }
    default: return 0;
    }
}
int item_draw(GContext *ctx, GRect lb, int id, int x) { return item_draw_f(ctx, lb, id, x, 0); }

// ---- Fitting (docs/fitting.md) ------------------------------------------------------------
// Each item's width at its widest content, per form: what fit.c decides by, so a row's forms
// and drops are set when it is placed and never move with the values (only the badge flexes).
// An item reserves its room before its data is in.

// The widest digit of a font, as a 1-character string (digits differ in width).
static const char *wide_digit(GFont f) {
    static GFont fs[2]; static char ds[2][2];
    for (int i = 0; i < 2; i++) if (fs[i] == f) return ds[i];
    int k = fs[0] ? 1 : 0, best = -1;
    ds[k][0] = '8'; ds[k][1] = 0;
    for (char c = '0'; c <= '9'; c++) {
        char t[2] = { c, 0 };
        int w = text_w(f, t);
        if (w > best) { best = w; ds[k][0] = c; }
    }
    fs[k] = f;
    return ds[k];
}
// `tpl` with every 'D' made the font's widest digit, measured.
static int tpl_w(GFont f, const char *tpl) {
    char t[16], d = wide_digit(f)[0];
    int i = 0;
    for (; tpl[i] && i < 15; i++) t[i] = tpl[i] == 'D' ? d : tpl[i];
    t[i] = 0;
    return text_w(f, t);
}
static int w24(const char *tpl) { return tpl_w(s_font_text24, tpl); }
static int max2(int a, int b) { return a > b ? a : b; }
// The widest of the watch's 7 day or 12 month names (strftime: its language), upper case.
static int names_w(const char *fmt, int n, bool mon) {
    int w = 0;
    for (int i = 0; i < n; i++) {
        struct tm t = { 0 };
        t.tm_mday = 1; t.tm_year = 126;
        if (mon) t.tm_mon = i; else t.tm_wday = i;
        char b[16];
        strftime(b, sizeof(b), fmt, &t);
        for (char *p = b; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
        w = max2(w, text_w(s_font_text24, b));
    }
    return w;
}
static int wx_icon_wmax(void) {
    int w = 0;
    for (int i = 0; i <= 11; i++) { const char *ic = wx_icon((uint8_t)i, 12); if (ic) w = max2(w, text_w(s_font_text24, ic)); }
    const char *moon = wx_icon(255, 0);
    if (moon) w = max2(w, text_w(s_font_text24, moon));
    return w;
}
// Temperatures are budgeted from -9° to 99° (°F: to 1DD°): colder than -9 is rare, and draws
// wider; row_draw still keeps items apart then.
#define TEMP_TPL(f) ((s_opts & OPT_FAHRENHEIT) ? max2(max2(tpl_w(f, "-D°"), tpl_w(f, "DD°")), tpl_w(f, "1DD°")) \
                                              : max2(tpl_w(f, "-D°"), tpl_w(f, "DD°")))
static int temp_wmax(void) { return TEMP_TPL(s_font_wx) + text_w(s_font_wx, (s_opts & OPT_FAHRENHEIT) ? "F" : "C"); }
static int label_wmax(const char *label, const char *tpl) { return w24(label) + 4 + w24(tpl); }
static int icon_wmax(const char *ic, const char *tpl) { return text_w(s_font_text24, ic) + 4 + w24(tpl); }
static int hr_wmax(const char *tpl) {
    if (s_opts & OPT_HR_LABEL) return label_wmax("HR", tpl);
    return text_w(s_font_text24, ICON_HEART_BIG) + 4 + w24(tpl);
}

int item_forms(int id) {
    switch (id) {
    case IT_FULL_DATE: return 3;
    case IT_DAY_LONG: case IT_MONTH_LONG: case IT_ISO_DATE: case IT_WX_COND:
    case IT_WX_HERE: case IT_HILO: case IT_PLACE1: case IT_PLACE2: case IT_PLACE3: case IT_PLACE4:
        return 2;
    case IT_COUNTDOWN: return s_cd_lbl[0] ? 2 : 1;
    case IT_BATT: return (s_opts & OPT_BATT_NUMBER) ? 1 : 2;
    default: return 1;
    }
}
// The width of `id` in `form` at its widest content; 0: it takes no room (nothing to show ever).
int item_wmax(int id, int form) {
    switch (id) {
    case IT_DAY: return names_w("%a", 7, false);
    case IT_DAY_LONG: return form ? names_w("%a", 7, false) : names_w("%A", 7, false);
    case IT_DATE: { GFont f = s_font_text24; return mono_w("88/88", digit_w(f), digit_slash_w(f), 1); }
    case IT_MONTH: return names_w("%b", 12, true);
    case IT_MONTH_LONG: return form ? names_w("%b", 12, true) : names_w("%B", 12, true);
    case IT_DAY_NUM: return w24("DD");
    case IT_YEAR: return w24("DDDD");
    case IT_WEEK: return w24("W") + 2 + w24("DD");
    case IT_FULL_DATE: return names_w("%b", 12, true) + w24(form == 2 ? "DD " : form == 1 ? "DD  DD" : "DD  DDDD");
    case IT_ISO_DATE: return form ? w24("DD-DD") : w24("DDDD-DD-DD");
    case IT_BADGE: return 0;   // takes the room left (row_draw)
    case IT_TEXT: return s_text[0] ? text_w(s_font_text24, s_text) : 0;   // a setting: its own width
    case IT_NOTIF: return text_w(s_font_text24, ICON_BELL) + 4 + max2(w24("DD"), w24("99+"));
    case IT_MEETING: return max2(w24("DD:DD"), w24("TMR"));
    case IT_HR: return HAS_HR ? hr_wmax("DDD") + 3 + w24("!") : 0;
    case IT_HR_AVG: return HAS_HR ? label_wmax("AV", "DDD") : 0;
    case IT_HR_RANGE: return HAS_HR ? hr_wmax("DDD-DDD") : 0;
    case IT_STEPS: return (s_opts & OPT_ST_LABEL) ? label_wmax("ST", "DDDDD") : icon_wmax(ICON_STEPS, "DDDDD");
    case IT_STEPS_TYP: case IT_STEPS_LEFT: return icon_wmax(ICON_STEPS, "+DDDDD");
    case IT_STEPS_GOAL: return icon_wmax(ICON_STEPS, "DDD%");
    case IT_DIST: return label_wmax(s_dist_imperial ? "MI" : "KM", "DD.D");
    case IT_KCAL: return label_wmax("KC", "DDDD");
    case IT_SLEEP: return label_wmax("SL", "DD:DD");
    case IT_DEEP: return label_wmax("DS", "DD:DD");
    case IT_ACTIVE: return label_wmax("AT", "DD:DD");
    case IT_AQI: return label_wmax("AQ", "DDD");
    case IT_RAIN: return (s_opts & OPT_RN_LABEL) ? label_wmax("RN", "100%") : icon_wmax(ICON_RAIN, "100%");
    case IT_SUN: return ((s_opts & OPT_SUN_LABEL) ? max2(w24("SR"), w24("SS"))
                         : max2(text_w(s_font_text24, ICON_SUNRISE), text_w(s_font_text24, ICON_SUNSET))) + 4 + w24("DD:DD");
    case IT_HILO: { int t = TEMP_TPL(s_font_text24); return form ? t : 2 * t + w24("/"); }
    case IT_BATT: {
        int num = w24("100%"), icon = ICON_BIG_W;
        if (s_opts & OPT_BATT_NUMBER) return num;
        return form ? icon : num + 2 + icon;
    }
    case IT_STATUS: {
        int w = 0, n = 0;
        const char *ic[3] = { (s_opts & OPT_ST_NO_BT) ? NULL : ICON_BLUETOOTH, (s_opts & OPT_ST_NO_DND) ? NULL : ICON_DND,
                              (s_opts & OPT_ST_NO_CHG) ? NULL : ICON_CHARGING };
        for (int i = 0; i < 3; i++) if (ic[i]) { w += text_w(s_font_text24, ic[i]); n++; }
        return n ? w + 4 * (n - 1) : 0;
    }
    case IT_WX_ICON: return wx_icon_wmax();
    case IT_WX_COND: {
        static const char *const COND[] = { "OVERCAST", "ICY RAIN", "DRIZZLE", "SHOWERS", "CLOUDY", "STORM" };
        if (form) return wx_icon_wmax();
        int c = 0;
        for (unsigned i = 0; i < ARRAY_LENGTH(COND); i++) c = max2(c, text_w(s_font_wx, COND[i]));
        return wx_icon_wmax() + 4 + c;
    }
    case IT_WX_TEMP: return temp_wmax();
    case IT_WX_HERE: return form ? temp_wmax() : wx_icon_wmax() + 3 + temp_wmax();
    case IT_ZONE1: case IT_ZONE2: case IT_ZONE3: case IT_ZONE4: case IT_ZONE5: case IT_ZONE6: {
        int k = zone_k(id);
        if (!s_sz_code[k][0]) return 0;   // no such zone set
        return text_w(s_font_badge, s_sz_code[k]) + 3 + tpl_w(s_font_wx, "DD:DD");
    }
    case IT_PLACE1: case IT_PLACE2: case IT_PLACE3: case IT_PLACE4: {
        int k = id - IT_PLACE1;
        int cw = text_w(s_font_badge, k < s_nw && s_w[k].code[0] ? s_w[k].code : "WWW") + 3;
        return cw + (form ? 0 : wx_icon_wmax() + 3) + temp_wmax();
    }
    case IT_COUNTDOWN: {
        int v = max2(w24("DDD") + text_w(s_font_text24, "D"), w24("DD:DD"));   // "999D" or "23:59"
        return s_cd_lbl[0] && !form ? w24(s_cd_lbl) + 4 + v : v;
    }
    default: return 0;
    }
}

// A row's forms are set from its items' widths today (today's words and values), refit at midnight,
// on settings (fit_dirty), and when a value outgrows what its row was fitted for (steps passing
// 9999): forms only step down during a day, never back and forth. An item without data yet
// keeps a realistic room (item_wmax), so nothing moves when it arrives.
static uint16_t s_fit_gen = 1;
static int s_fit_day = -1;
void fit_dirty(void) { s_fit_gen++; if (!s_fit_gen) s_fit_gen = 1; }
static struct { uint16_t gen; int16_t w; uint8_t it[3]; uint8_t form[3]; int16_t bw[3][FIT_FORMS]; } s_fit[MAX_ROWS];

// An item showing "--" (or nothing) for want of its reading: it keeps its room for when one comes.
static bool item_nodata(int id) {
    switch (id) {
    case IT_STEPS: case IT_STEPS_TYP: case IT_STEPS_GOAL: case IT_STEPS_LEFT: return s_steps < 0;
    case IT_DIST: return s_dist_m < 0;
    case IT_KCAL: return s_kcal < 0;
    case IT_SLEEP: return s_sleep_s < 0;
    case IT_DEEP: return s_deep_s < 0;
    case IT_ACTIVE: return s_active_s < 0;
    case IT_HR: return s_hr_bpm <= 0;
    case IT_HR_AVG: return s_hr_avg < 0;
    case IT_HR_RANGE: return s_hr_min <= 0 || s_hr_max <= 0;
    case IT_AQI: return s_aqi < 0;
    case IT_RAIN: return s_rain < 0;
    case IT_SUN: return !s_wsun[0] && !s_wsun[2];
    case IT_HILO: return s_wx_day < 0;
    case IT_WX_ICON: case IT_WX_COND: case IT_WX_TEMP: case IT_WX_HERE: return s_temp_val <= NO_TEMP;
    case IT_NOTIF: return s_notif_n < 0;
    case IT_COUNTDOWN: return !s_cd_at;
    default: return false;
    }
}
static int item_now_w(int id, int form, GRect lb) {
    int w = item_draw_f(NULL, lb, id, 0, form);
    if (item_nodata(id)) { int m = item_wmax(id, form); if (m > w) w = m; }   // "--" until its reading
    // Live ones widen during a Glance, while charging or in Do Not Disturb: their widest state.
    if (id == IT_BATT || id == IT_HR || id == IT_STATUS) { int m = item_wmax(id, form); if (m > w) w = m; }
    return w > 0 ? w : item_wmax(id, form);   // no data yet: its room
}
static void row_forms(int r, GRect lb, const uint8_t *it, uint8_t form[3]) {
    int W = lb.size.w;
    if (r < 0 || r >= MAX_ROWS) { form[0] = form[1] = form[2] = 0; return; }
    int today = local_day(time(NULL));
    if (today != s_fit_day) { s_fit_day = today; fit_dirty(); }
    bool fresh = !(s_fit[r].gen == s_fit_gen && s_fit[r].w == W && !memcmp(s_fit[r].it, it, 3));
    bool grew = false;
    if (!fresh)   // the forms shown: still within what the row was fitted for?
        for (int j = 0; j < 3; j++) {
            uint8_t f = s_fit[r].form[j];
            if (!it[j] || it[j] == IT_BADGE || f == FIT_DROP) continue;
            int w = item_now_w(it[j], f, lb);
            if (w > s_fit[r].bw[j][f]) { grew = true; break; }
        }
    if (!fresh && !grew) { memcpy(form, s_fit[r].form, 3); return; }
    FitItem fi[3];
    int bi = -1;
    for (int j = 0; j < 3; j++) {
        fi[j].n = 0;
        if (!it[j] || it[j] == IT_BADGE) { if (it[j] == IT_BADGE) bi = j; continue; }
        int n = item_forms(it[j]);
        if (n > FIT_FORMS) n = FIT_FORMS;
        for (int f = 0; f < n; f++) {
            int w = item_now_w(it[j], f, lb);
            if (!fresh && s_fit[r].bw[j][f] > w) w = s_fit[r].bw[j][f];   // never narrower within the day
            fi[j].w[f] = (int16_t)w;
        }
        // a full date beside a year item: no "26" step (it would repeat the year), straight to without it
        if (it[j] == IT_FULL_DATE && n > 2 && (it[0] == IT_YEAR || it[1] == IT_YEAR || it[2] == IT_YEAR)) fi[j].w[1] = fi[j].w[0];
        if (fi[j].w[0] > 0) fi[j].n = (uint8_t)n;
    }
    // the badge needs at least its icon and a little text
    if (bi >= 0 && (badge_icon_w() || s_badge_txt[0])) { fi[bi].n = 1; fi[bi].w[0] = (int16_t)(badge_icon_w() + 3 + 2 * BD_MARGIN + 12); }   // an empty one takes no room
    fit_row(fi, W, 4, form);
    s_fit[r].gen = s_fit_gen; s_fit[r].w = (int16_t)W; memcpy(s_fit[r].it, it, 3); memcpy(s_fit[r].form, form, 3);
    for (int j = 0; j < 3; j++) for (int f = 0; f < FIT_FORMS; f++) s_fit[r].bw[j][f] = f < fi[j].n ? fi[j].w[f] : 0;
}

void row_draw(Layer *layer, GContext *ctx, int r) {
    GRect lb = layer_get_bounds(layer);
    const uint8_t *it = s_rows[r];
    int W = lb.size.w, wd[3], bi = -1;
    uint8_t form[3];
    row_forms(r, lb, it, form);   // which items show, in which form (refit daily)
    for (int j = 0; j < 3; j++) {
        wd[j] = it[j] && form[j] != FIT_DROP ? item_draw_f(NULL, lb, it[j], 0, form[j]) : 0;
        if (it[j] == IT_BADGE && form[j] != FIT_DROP) bi = j;
    }
    if (bi >= 0) {
        // The badge takes the room the others leave (in the middle with a margin either
        // side); longer text is clipped and scrolls during a Glance.
        int others = 0, n = 0;
        for (int j = 0; j < 3; j++) if (j != bi && wd[j]) { others += wd[j]; n++; }
        int room = bi == 1 ? W - others - (wd[0] ? 4 : 0) - (wd[2] ? 4 : 0) - 2 * BD_MARGIN : W - others - n * 4;
        if (room < 0) room = 0;
        if (wd[bi] > room) wd[bi] = room;
    }
    int wl = wd[0], wm = wd[1], wr = wd[2];
    if (wl && wl + (wr ? wr + 4 : 0) > W) wr = 0;   // a value past its budget (-12°): never overlap
    int xr = W - wr;
    // The middle one is centred in the space between.
    int gl = wl ? wl + 4 : 0, gr = wr ? xr - 4 : W;
    if (wm > gr - gl) wm = 0;   // never over a neighbour (a value wider than its widest content)
    // +1 for the badge: widths are advances, so its ink would sit 1 px left of centre
    int xs[3] = { 0, gl + (gr - gl - wm) / 2 + (bi == 1 ? 1 : 0), xr }, ws[3] = { wl, wm, wr };
    int shown = (ws[0] > 0) + (ws[1] > 0) + (ws[2] > 0);
    if (s_row_short[r] == 1 || (s_row_short[r] == 2 && shown == 1)) {   // the 9 rows' caps, or a lone item in the first or last of 8: centred
        int tot = 0;
        for (int j = 0; j < 3; j++) if (ws[j]) tot += (tot ? 4 : 0) + ws[j];
        int x = (W - tot) / 2;
        for (int j = 0; j < 3; j++) if (ws[j]) { xs[j] = x; x += ws[j] + 4; }
    }
    if (bi >= 0 && ws[bi] > 0) badge_draw(ctx, lb, xs[bi], ws[bi]);   // first: it paints the background beside itself
    for (int j = 0; j < 3; j++) if (j != bi && it[j] && ws[j] > 0) item_draw_f(ctx, lb, it[j], xs[j], form[j]);
}
// The notifications row: the bell and the count, then the newest one's app (accent) and title,
// cut at the row's end. Nothing until the phone has said how many there are; "--" when it may
// not read them (-2).
void notif_update_proc(Layer *layer, GContext *ctx) {
    if (s_notif_n == -1) return;
    GRect lb = layer_get_bounds(layer);
    char n[8]; num_text(n, sizeof(n), s_notif_n);
    bool cnt = !(s_opts & OPT_NOTIF_NO_N);   // the count, or (without it) the colours swap
    int xn = text_w(s_font_text24, ICON_BELL) + 4;
    int xa = xn + (cnt || s_notif_n < 0 ? put(NULL, lb, n, s_fg, 0) + 6 : 0);
    bool app = s_notif_n > 0 && s_notif_app[0];
    int xt = xa + (app ? text_w(s_font_wx, s_notif_app) + text_w(s_font_wx, " ") : 0);
    s_mq[MQ_NOTIF].w = 0;
    if (s_notif_n > 0 && s_notif_t[0] && xt < lb.size.w)   // the title takes the rest of the row
        mq_draw(ctx, lb, MQ_NOTIF, s_notif_t, s_font_wx, cnt ? s_fg : s_acc, xt, lb.size.w - xt);
    if (app) draw_vcn(ctx, lb, s_notif_app, s_font_wx, SZ_WX, cnt ? s_acc : s_fg, xa, text_w(s_font_wx, s_notif_app) + 6, GTextAlignmentLeft);
    draw_vcn(ctx, lb, ICON_BELL, s_font_text24, SZ_24, s_acc, 0, ICON_SMALL_W + 4, GTextAlignmentLeft);
    if (cnt || s_notif_n < 0) put(ctx, lb, n, s_fg, xn);
}
// The text row: the 24 px font when it fits, else the 19 px one (scrolled by a Glance when longer still).
void text_update_proc(Layer *layer, GContext *ctx) {
    s_mq[MQ_TEXT].w = 0;
    if (!s_text[0]) return;
    GRect lb = layer_get_bounds(layer);
    if (text_w(s_font_text24, s_text) <= lb.size.w) put(ctx, lb, s_text, s_fg, 0);
    else mq_draw(ctx, lb, MQ_TEXT, s_text, s_font_wx, s_fg, 0, lb.size.w);
}
void row0_proc(Layer *l, GContext *c) { row_draw(l, c, 0); }
void row1_proc(Layer *l, GContext *c) { row_draw(l, c, 1); }
void row2_proc(Layer *l, GContext *c) { row_draw(l, c, 2); }
void row3_proc(Layer *l, GContext *c) { row_draw(l, c, 3); }
