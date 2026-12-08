// Kojipu Watch: Phone messages: settings, weather, calendar and notifications, and saving them.

#include "face.h"

static void zrows_save(void);
static void wrows_save(void);
static void persist_store(uint32_t key, const uint8_t *data, int len);

int s_whi[2] = { -1000, -1000 };
int s_wlo[2] = { -1000, -1000 };
int s_rain_id = 0;
ZRow s_z[MAX_Z] = { { "TYO", 0, 32400, NO_TEMP, 255 }, { "NYC", 0, -18000, NO_TEMP, 255 } };
int s_nz = 2;
ZRow s_home;
bool s_has_home = false;
WRow s_w[MAX_W];
int s_nw = 0;
// pkjs re-sends the same offsets/temps/calendar on EVERY sync. Rewriting an unchanged
// value burns flash endurance and power for nothing, so write only on a real change.
// Returns true when the stored value moved.
static bool pset_int(uint32_t key, int *dst, int val) {
    if (*dst == val && persist_exists(key)) return false;
    *dst = val;
    if (persist_write_int(key, val) < 0) persist_delete(key);   // never leave an older value
    return true;
}
static bool pset_str(uint32_t key, char *dst, size_t sz, const char *val) {
    if (strncmp(dst, val, sz - 1) == 0 && persist_exists(key)) return false;
    strncpy(dst, val, sz - 1);
    dst[sz - 1] = 0;
    if (persist_write_string(key, dst) < 0) persist_delete(key);   // retried on the next message
    return true;
}
// A message that did not reach the phone: if it was the time zone, it goes again next minute.
void outbox_failed_callback(DictionaryIterator *iter, AppMessageResult reason, void *context) {
    if (dict_find(iter, MESSAGE_KEY_WATCH_TZ)) s_tz_unsent = true;
    if (dict_find(iter, MESSAGE_KEY_POWER_ZONE)) s_phone_pz = -1;   // told again on the next check
}
void inbox_received_callback(DictionaryIterator *iter, void *context) {
#if TT_DEV_STATE == 10
    return;   // the made-up data stays
#endif
    Tuple *tp;
    // The meeting warning before anything that redraws the time (which checks the buzzes): a lead
    // switched off never buzzes once more on the old one. A lead whose moment has passed counts
    // as warned (no buzz for it now); a meeting already warned stays warned (never twice).
    if ((tp = dict_find(iter, MESSAGE_KEY_MEET_LEAD)) && pset_int(PK_MEET_LEAD, &s_meet_lead, (int)tp->value->int32 * 60)) {
        if (s_nxt_s > 0 && s_nxt_s - (int)time(NULL) <= s_meet_lead) s_vibed_pre = s_nxt_s;
        if (s_cal_layer) layer_mark_dirty(s_cal_layer);
    }
    // OPTIONS first: pkjs sends them with every temperature, so a unit change clears the
    // old-unit numbers before this message's own (new-unit) numbers land.
    if ((tp = dict_find(iter, MESSAGE_KEY_OPTIONS))) {
        int was = s_opts;
        if (pset_int(PK_OPTS, &s_opts, (int)tp->value->int32)) {
            if ((was ^ s_opts) & OPT_FAHRENHEIT) {   // old numbers are in the other unit: clear them
                pset_int(PK_TEMP, &s_temp_val, NO_TEMP);
                // the rows' numbers come again in the new unit with the next ZROWS / WROWS
                for (int i = 0; i < s_nz; i++) s_z[i].temp = NO_TEMP;
                for (int i = 0; i < s_nw; i++) s_w[i].temp = NO_TEMP;
                s_home.temp = NO_TEMP;
                s_whi[0] = s_whi[1] = s_wlo[0] = s_wlo[1] = NO_TEMP;   // high and low too
                persist_delete(PK_WXX);
                zrows_save(); wrows_save();          // stored too: a restart must not bring them back
            }
            if (secs_mode() != SECS_GLANCE || (s_opts & OPT_NO_GLANCE)) { s_secs_active = false; s_secs_stopping = false; s_secs_zeros = 0; }
            if (s_opts & (OPT_NO_GLANCE | OPT_G_NO_HR)) hr_live_set(false);
            if ((s_opts & (OPT_NO_GLANCE | OPT_G_NO_BATT)) && s_glance) {   // end the battery level now
                if (s_glance_timer) app_timer_cancel(s_glance_timer);
                glance_end(NULL);
            }
            if (s_opts & (OPT_NO_GLANCE | OPT_G_NO_SCROLL)) {            // stop any scroll in flight
                if (s_scroll_timer) { app_timer_cancel(s_scroll_timer); s_scroll_timer = NULL; }
                s_scroll_repeats = 0; s_scrolling = false; s_ct_scroll_px = 0;
                stop_mq_scroll();
                if (s_cal_layer) layer_mark_dirty(s_cal_layer);
            }
            reconfigure();                           // tick rate and shake sensor follow
            zw_dirty();
            rows_dirty();
            if (s_time_layer) layer_mark_dirty(s_time_layer);
        }
    }
    if ((tp = dict_find(iter, MESSAGE_KEY_ROWS)) && tp->type == TUPLE_BYTE_ARRAY &&
        rows_parse(tp->value->data, tp->length)) {
        // Sent with every zone sync: stored only when it differs, retried until it is stored.
        uint8_t old[1 + MAX_ROWS * 3];
        int ol = persist_exists(PK_ROWS) ? persist_read_data(PK_ROWS, old, sizeof(old)) : -1;
        if (ol != (int)tp->length || memcmp(old, tp->value->data, tp->length) != 0)
            if (persist_write_data(PK_ROWS, tp->value->data, tp->length) < 0) persist_delete(PK_ROWS);
        if (!item_shown(IT_HR) && s_hr_live) hr_live_set(false);
        s_mq[MQ_BADGE].w = 0;   // measured again where it shows now
        rows_dirty();
        update_health();
        update_hr();            // a heart rate just added shows a fresh reading
    }
    if ((tp = dict_find(iter, MESSAGE_KEY_CLOCK_ITEM)) && tp->value->int32 >= 0 && tp->value->int32 <= IT_MAX &&
        pset_int(PK_CLOCK_IT, &s_clock_item, (int)tp->value->int32)) {
        s_mq[MQ_BADGE].w = 0;
        if (!item_shown(IT_HR) && s_hr_live) hr_live_set(false);
        if (s_small_layer) layer_mark_dirty(s_small_layer);
        update_health();
        update_hr();
    }
    if ((tp = dict_find(iter, MESSAGE_KEY_COLORS)) && tp->type == TUPLE_BYTE_ARRAY) {
        Theme t;
        if (theme_parse(tp->value->data, tp->length, &t) &&
            (memcmp(&t, &s_theme, sizeof(t)) != 0 || !persist_exists(PK_COLORS))) {   // retried until stored
            s_theme = t;
            if (persist_write_data(PK_COLORS, tp->value->data, tp->length) < 0) persist_delete(PK_COLORS);
        }
    }
    Tuple *temp = dict_find(iter, MESSAGE_KEY_TEMPERATURE);
    Tuple *cond = dict_find(iter, MESSAGE_KEY_CONDITIONS);
    if (temp) { pset_int(PK_TEMP, &s_temp_val, (int)temp->value->int32); wx_stamp(PK_WX_AT, &s_wx_at); }
#if !TT_STORE   // store screenshots keep the made-up rain
    if (cond) pset_str(PK_COND, s_cond_buf, sizeof(s_cond_buf), cond->value->cstring);
    if ((tp = dict_find(iter, MESSAGE_KEY_WX_ICON))) pset_int(PK_WXI, &s_wx_icon_i, (int)tp->value->uint8);
    if ((tp = dict_find(iter, MESSAGE_KEY_RAIN_AT))) pset_int(PK_RAIN_AT, &s_rain_at, (int)tp->value->int32);
    // a new warning buzzes three times, once (0: no buzz; in Quiet Time it passes silently)
    if ((tp = dict_find(iter, MESSAGE_KEY_RAIN_ID)) && tp->value->int32 && pset_int(PK_RAIN_ID, &s_rain_id, (int)tp->value->int32) && !quiet_time_is_active()) {
        static const uint32_t SEG[] = { 150, 150, 150, 150, 150 };
        vibes_enqueue_custom_pattern((VibePattern) { .durations = SEG, .num_segments = ARRAY_LENGTH(SEG) });
    }
#endif
    if ((tp = dict_find(iter, MESSAGE_KEY_WX_EXTRA)) && tp->type == TUPLE_BYTE_ARRAY && wxx_parse(tp->value->data, tp->length))
        persist_store(PK_WXX, tp->value->data, tp->length);
    if ((tp = dict_find(iter, MESSAGE_KEY_SZONES)) && tp->type == TUPLE_BYTE_ARRAY && szones_parse(tp->value->data, tp->length))
        persist_store(PK_SZONES, tp->value->data, tp->length);
    if ((tp = dict_find(iter, MESSAGE_KEY_AQI))) pset_int(PK_AQI, &s_aqi, (int)tp->value->int32);
    if ((tp = dict_find(iter, MESSAGE_KEY_COUNTDOWN))) pset_int(PK_CD_AT, &s_cd_at, (int)tp->value->int32);
    if ((tp = dict_find(iter, MESSAGE_KEY_COUNT_LABEL))) pset_str(PK_CD_LBL, s_cd_lbl, sizeof(s_cd_lbl), tp->value->cstring);
    if ((tp = dict_find(iter, MESSAGE_KEY_GLANCE_LEN)) && tp->value->int32 >= 15 && tp->value->int32 <= 180) pset_int(PK_GLANCE_S, &s_glance_s, (int)tp->value->int32);
    if ((tp = dict_find(iter, MESSAGE_KEY_STEPS_GOAL)) && pset_int(PK_SGOAL, &s_steps_goal, (int)tp->value->int32)) update_health();
    if ((tp = dict_find(iter, MESSAGE_KEY_LOW_POWER)) && (tp->value->int32 == 0 || tp->value->int32 == 10 ||
        tp->value->int32 == 20 || tp->value->int32 == 30)) pset_int(PK_LOW_PCT, &s_low_pct, (int)tp->value->int32);   // reconfigure below applies it
    if ((tp = dict_find(iter, MESSAGE_KEY_HEALTH_EVERY)) && (tp->value->int32 == 0 || tp->value->int32 == 10 || tp->value->int32 == 60) &&
        pset_int(PK_HEALTH_EVERY, &s_health_every, (int)tp->value->int32)) update_health();
    if ((tp = dict_find(iter, MESSAGE_KEY_ZROWS)) && tp->type == TUPLE_BYTE_ARRAY && zrows_parse(tp->value->data, tp->length)) {
        persist_store(PK_ZROWS, tp->value->data, tp->length);
        wx_stamp(PK_PL_AT, &s_pl_at);   // the phone leaves old weather out itself
        update_time(true);   // a fixed Main Clock may have moved
    }
    if ((tp = dict_find(iter, MESSAGE_KEY_WROWS)) && tp->type == TUPLE_BYTE_ARRAY && wrows_parse(tp->value->data, tp->length)) {
        persist_store(PK_WROWS, tp->value->data, tp->length);
        zw_dirty();
    }

    if ((tp = dict_find(iter, MESSAGE_KEY_BADGE_ICON))) pset_str(PK_BADGE_I, s_badge_icon, sizeof(s_badge_icon), tp->value->cstring);
    // The phone resends the badge on every zone sync: only new text stops a scroll.
    if ((tp = dict_find(iter, MESSAGE_KEY_BADGE_TEXT)) &&
        pset_str(PK_BADGE_T, s_badge_txt, sizeof(s_badge_txt), tp->value->cstring)) {
        s_mq[MQ_BADGE].off = 0;
    }
    const char *lv;
    if ((tp = dict_find(iter, MESSAGE_KEY_LAYOUT)) && tp->type == TUPLE_CSTRING &&
        (tp->length == BASE_SLOTS + 1 || tp->length == SLOTS + 1) && (lv = (const char *)tp->value) && lv[tp->length - 1] == '\0' && layout_ok(lv) &&
        pset_str(PK_LAYOUT, s_layout, sizeof(s_layout), lv) && s_time_layer)
        apply_layout();
    health_timer_set();   // after the rows and the layout: the health items on the face now
    reconfigure_soon();   // the seconds and sensors follow the layout (a Glance's seconds end with the large clock)
#if TT_DEV_STATE == 0    // dev mode keeps injected calendar state; ignore phone updates
    bool cal_changed = false;
    if ((tp = dict_find(iter, MESSAGE_KEY_CUR_START))) cal_changed |= pset_int(PK_CUR_S, &s_cur_s, (int)tp->value->int32);
    if ((tp = dict_find(iter, MESSAGE_KEY_CUR_END)))   cal_changed |= pset_int(PK_CUR_E, &s_cur_e, (int)tp->value->int32);
    if ((tp = dict_find(iter, MESSAGE_KEY_CUR_TITLE))) cal_changed |= pset_str(PK_CUR_T, s_cur_t, sizeof(s_cur_t), tp->value->cstring);
    if ((tp = dict_find(iter, MESSAGE_KEY_NXT_START))) cal_changed |= pset_int(PK_NXT_S, &s_nxt_s, (int)tp->value->int32);
    if ((tp = dict_find(iter, MESSAGE_KEY_NXT_END)))   cal_changed |= pset_int(PK_NXT_E, &s_nxt_e, (int)tp->value->int32);
    if ((tp = dict_find(iter, MESSAGE_KEY_NXT_TITLE))) cal_changed |= pset_str(PK_NXT_T, s_nxt_t, sizeof(s_nxt_t), tp->value->cstring);
    if ((tp = dict_find(iter, MESSAGE_KEY_TMR_START))) cal_changed |= pset_int(PK_TMR_S, &s_tmr_s, (int)tp->value->int32);
    if ((tp = dict_find(iter, MESSAGE_KEY_TMR_TITLE))) cal_changed |= pset_str(PK_TMR_T, s_tmr_t, sizeof(s_tmr_t), tp->value->cstring);
    {   // notifications: count, newest app and title (not kept over a restart)
        // the phone resends the same snapshot with each sync: only a real change counts
        bool nchg = false;
#if !TT_STORE   // store screenshots keep the made-up notification
        if ((tp = dict_find(iter, MESSAGE_KEY_NOTIF_COUNT)) && (int)tp->value->int32 != s_notif_n) { s_notif_n = (int)tp->value->int32; nchg = true; }
        if ((tp = dict_find(iter, MESSAGE_KEY_NOTIF_APP)) && tp->type == TUPLE_CSTRING && strncmp(s_notif_app, tp->value->cstring, sizeof(s_notif_app) - 1)) { strncpy(s_notif_app, tp->value->cstring, sizeof(s_notif_app) - 1); nchg = true; }
        if ((tp = dict_find(iter, MESSAGE_KEY_NOTIF_TITLE)) && tp->type == TUPLE_CSTRING && strncmp(s_notif_t, tp->value->cstring, sizeof(s_notif_t) - 1)) { strncpy(s_notif_t, tp->value->cstring, sizeof(s_notif_t) - 1); nchg = true; }
#endif
        if (nchg) { s_mq[MQ_NOTIF].off = 0; if (s_notif_layer) layer_mark_dirty(s_notif_layer); rows_dirty(); }   // a new title starts at rest
        if ((tp = dict_find(iter, MESSAGE_KEY_HR_PERIOD)) && tp->value->int32 >= 0 && tp->value->int32 <= 600 &&   // 0 (the watch's own) to 10 min
            pset_int(PK_HR_PERIOD, &s_hr_period, (int)tp->value->int32)) {
#if defined(PBL_HEALTH)
            if (HAS_HR && !s_hr_live) health_service_set_heart_rate_sample_period(s_hr_period);
#endif
        }
        if ((tp = dict_find(iter, MESSAGE_KEY_TEXT)) && tp->type == TUPLE_CSTRING &&
            pset_str(PK_TEXT, s_text, sizeof(s_text), tp->value->cstring)) { if (s_text_layer) layer_mark_dirty(s_text_layer); rows_dirty(); }
    }
    if (cal_changed) {
        vibe_baseline();   // re-baseline buzzes for the (possibly new) next event
        if (s_cal_layer) layer_mark_dirty(s_cal_layer);
    }
#endif

    {   // settings, codes and labels set the rows' widths; readings only grow a row's budget (slots.c)
        const uint32_t SHAPE[] = { MESSAGE_KEY_OPTIONS, MESSAGE_KEY_LAYOUT, MESSAGE_KEY_ROWS, MESSAGE_KEY_TEXT,
            MESSAGE_KEY_SZONES, MESSAGE_KEY_WROWS, MESSAGE_KEY_COUNT_LABEL, MESSAGE_KEY_BADGE_ICON,
            MESSAGE_KEY_BADGE_TEXT, MESSAGE_KEY_CLOCK_ITEM };
        for (unsigned i = 0; i < ARRAY_LENGTH(SHAPE); i++) if (dict_find(iter, SHAPE[i])) { fit_dirty(); break; }
    }
#if TT_FIXTURE
    // the text is the face's own setting (dev builds skip the block above, which holds it)
    if ((tp = dict_find(iter, MESSAGE_KEY_TEXT)) && tp->type == TUPLE_CSTRING)
        pset_str(PK_TEXT, s_text, sizeof(s_text), tp->value->cstring);
    fixture_apply();   // the phone's readings give way to the made-up ones
#endif
    if (s_wx_layer) layer_mark_dirty(s_wx_layer);       // main label / weather may have changed
    rows_dirty();                                       // the badge from the config
    update_time(true);  // refresh zones (labels/temps) and re-render
}
// A layout is 8 known letters, each complication at most once (E may repeat), with the
// big time on exactly 2 adjacent slots.
// ROWS bytes: row count, then per row its left, middle and right item ids (0 = empty, not
// all three). Applied only when all of it is well formed; rows past the count keep theirs.
bool rows_parse(const uint8_t *b, int len) {
    if (len < 1 || b[0] < 1 || b[0] > MAX_ROWS || len != 1 + 3 * b[0]) return false;
    for (int r = 0; r < b[0]; r++) {
        const uint8_t *q = b + 1 + 3 * r;
        if (q[0] > IT_MAX || q[1] > IT_MAX || q[2] > IT_MAX || !(q[0] | q[1] | q[2])) return false;
    }
    for (int r = 0; r < b[0]; r++) memcpy(s_rows[r], b + 1 + 3 * r, 3);
    return true;
}
// WX_EXTRA bytes (little-endian): version 3; sunrise, sunset, tomorrow's sunrise and sunset
// (i32 epoch s, 0 unknown); day 0 (u16 local days since 1970); high and low for day 0 and
// day 1 (i16); the rain chance (u8, 255 unknown) and the end of its 3 hours (i32 epoch s).
bool wxx_parse(const uint8_t *b, int len) {
    if (len != 32 || b[0] != 3) return false;
    #define U16(i) (b[(i)] | b[(i) + 1] << 8)
    #define I32(i) ((int32_t)((uint32_t)b[(i)] | (uint32_t)b[(i) + 1] << 8 | (uint32_t)b[(i) + 2] << 16 | (uint32_t)b[(i) + 3] << 24))
    for (int k = 0; k < 4; k++) s_wsun[k] = I32(1 + 4 * k);
    s_wx_day = U16(17);
    for (int d = 0; d < 2; d++) { s_whi[d] = (int16_t)U16(19 + 4 * d); s_wlo[d] = (int16_t)U16(21 + 4 * d); }
    s_rain = b[27] <= 100 ? b[27] : -1;
    s_rain_until = I32(28);
    #undef U16
    #undef I32
    return true;
}
// SZONES bytes: count (0-6), then per zone its code (3 bytes) and UTC offset (i32, LE).
bool szones_parse(const uint8_t *b, int len) {
    if (len < 1 || b[0] > MAX_SZ || len != 1 + 7 * b[0]) return false;
    for (int k = 0; k < MAX_SZ; k++) {
        if (k < b[0]) {
            const uint8_t *q = b + 1 + 7 * k;
            memcpy(s_sz_code[k], q, 3); s_sz_code[k][3] = 0;
            s_sz_off[k] = (int32_t)((uint32_t)q[3] | (uint32_t)q[4] << 8 | (uint32_t)q[5] << 16 | (uint32_t)q[6] << 24);
        } else { s_sz_code[k][0] = 0; s_sz_off[k] = -0x7fffffff; }
    }
    return true;
}
// Little-endian readers for the row messages.
static int32_t rd32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
static int16_t rd16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }
static void zrow_read(const uint8_t *p, ZRow *r) {
    memcpy(r->code, p, 3); r->code[3] = 0;
    r->tzh = (uint32_t)rd32(p + 3); r->off = rd32(p + 7); r->temp = rd16(p + 11); r->icon = p[13];
}
// ZROWS: [1, main mode, main offset (4), has home, n, home row?, n rows]; a row is code (3),
// zone hash (4), offset (4), temperature (2), icon (1). All or nothing.
bool zrows_parse(const uint8_t *b, int len) {
    if (len < 8 || b[0] != 1 || b[1] > MAIN_FIXED) return false;
    int home = b[6] & 1, n = b[7];
    if (n > MAX_Z || len != 8 + (home + n) * ZROW_LEN) return false;
    const uint8_t *p = b + 8;
    s_main_mode = b[1]; s_main_off = rd32(b + 2);
    s_has_home = home;
    if (home) { zrow_read(p, &s_home); p += ZROW_LEN; }
    for (int i = 0; i < n; i++, p += ZROW_LEN) zrow_read(p, &s_z[i]);
    s_nz = n;
#if TT_STORE   // store screenshots, the Everyday face (exactly LON, SYD): thunder in London, a moon in Sydney
    if (n == 2 && !strcmp(s_z[0].code, "LON") && !strcmp(s_z[1].code, "SYD")) { s_z[0].icon = 8; s_z[1].icon = 2; }
#endif
    zw_dirty();
    return true;
}
// WROWS: [n, n rows]; a row is code (3), icon (1), temperature (2), condition (12, zero-padded).
bool wrows_parse(const uint8_t *b, int len) {
    if (len < 1 || b[0] > MAX_W || len != 1 + b[0] * WROW_LEN) return false;
    for (int i = 0; i < b[0]; i++) {
        const uint8_t *p = b + 1 + i * WROW_LEN;
        memcpy(s_w[i].code, p, 3); s_w[i].code[3] = 0;
        s_w[i].icon = p[3]; s_w[i].temp = rd16(p + 4);
        memcpy(s_w[i].cond, p + 6, 12); s_w[i].cond[12] = 0;
    }
    s_nw = b[0];
    return true;
}
// The rows as they are in RAM, back into their message form (for a migration or a unit change).
static void wr32(uint8_t *p, int32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void zrows_save(void) {
    uint8_t b[8 + (1 + MAX_Z) * ZROW_LEN], *p = b + 8;
    b[0] = 1; b[1] = s_main_mode; wr32(b + 2, s_main_off); b[6] = s_has_home; b[7] = s_nz;
    for (int i = -1; i < s_nz; i++) {
        const ZRow *r = i < 0 ? &s_home : &s_z[i];
        if (i < 0 && !s_has_home) continue;
        memcpy(p, r->code, 3); wr32(p + 3, (int32_t)r->tzh); wr32(p + 7, r->off);
        p[11] = r->temp; p[12] = r->temp >> 8; p[13] = r->icon; p += ZROW_LEN;
    }
    persist_store(PK_ZROWS, b, p - b);
}
static void wrows_save(void) {
    uint8_t b[1 + MAX_W * WROW_LEN];
    b[0] = s_nw;
    for (int i = 0; i < s_nw; i++) {
        uint8_t *p = b + 1 + i * WROW_LEN;
        memcpy(p, s_w[i].code, 3); p[3] = s_w[i].icon; p[4] = s_w[i].temp; p[5] = s_w[i].temp >> 8;
        memcpy(p + 6, s_w[i].cond, 12);
    }
    persist_store(PK_WROWS, b, 1 + s_nw * WROW_LEN);
}
static void persist_store(uint32_t key, const uint8_t *data, int len) {   // only a change; retried with the next sync
    uint8_t old[128];
    int ol = persist_exists(key) ? persist_read_data(key, old, sizeof(old)) : -1;
    if (ol == len && memcmp(old, data, len) == 0) return;
    if (persist_write_data(key, data, len) < 0) persist_delete(key);
}
