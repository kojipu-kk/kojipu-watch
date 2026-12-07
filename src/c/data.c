// Kojipu Watch: Buzzes, the time zone, colons, weather age, the time update, health and heart rate.

#include "face.h"

Layer *s_time_layer;
// The phone's notifications (Android): how many are in its shade (-1: not known), the newest
// one's app and title. Not kept over a restart: the phone sends them again.
int s_meet_lead = 15 * 60;          // the meeting warning (buzz and highlight), seconds before it starts; 0 none
AppTimer *s_health_timer = NULL;         // the 10 s health read
char s_tzname[TIMEZONE_NAME_LENGTH];
AppTimer *s_colon_timer = NULL;
void row4_proc(Layer *l, GContext *c) { row_draw(l, c, 4); }
void row5_proc(Layer *l, GContext *c) { row_draw(l, c, 5); }
void row6_proc(Layer *l, GContext *c) { row_draw(l, c, 6); }
// Vibration: one short pulse at the 15-min warning, one double pulse at event
// start. s_vibed_* remember the next-event start already buzzed so each fires once.
int s_vibed_pre = 0;
static int s_vibed_start = 0;
// When the next event is set/changed, mark thresholds already in the past as done,
// so we only buzz on a genuine forward crossing (no retroactive buzz on launch/fetch).
void vibe_baseline(void) {
    int now = (int)time(NULL);
    if (s_nxt_s <= 0) { s_vibed_pre = s_vibed_start = 0; return; }
    int diff = s_nxt_s - now;
    s_vibed_pre   = (diff <= s_meet_lead) ? s_nxt_s : 0;
    s_vibed_start = (diff <= 0)       ? s_nxt_s : 0;
}
static void check_vibes(int now) {
    if (s_nxt_s <= 0 || (!in_layout('K') && !item_shown(IT_MEETING))) return;   // no meeting on the face, no buzzes
    int diff = s_nxt_s - now;
    // no beep during Quiet Time or with meeting buzzes off (the scroll still runs)
    bool quiet = quiet_time_is_active() || (s_opts & OPT_NO_CAL_BUZZ);
    if (diff > 0 && diff <= s_meet_lead && s_vibed_pre != s_nxt_s) {
        s_vibed_pre = s_nxt_s;
        if (!quiet) vibes_short_pulse();    // the warning, s_meet_lead before
        start_title_scroll_n(2);            // scroll twice (silent)
    }
    if (diff <= 0 && s_vibed_start != s_nxt_s) {
        s_vibed_start = s_nxt_s;
        if (!quiet) vibes_double_pulse();   // event start
        start_title_scroll_n(2);
    }
}
// The watch's own time zone (set by the phone): its name's hash decides the swap, and the
// phone gets the name (for the weather row's fallback city). Checked every minute.
static uint32_t fnv1a(const char *str) { uint32_t h = 2166136261u; while (*str) { h ^= (uint8_t)*str++; h *= 16777619u; } return h; }
bool s_tz_unsent = false;                  // the phone has not got the current name yet: retried each minute
static void send_tz(void) {
    if (!s_tzname[0]) return;
    DictionaryIterator *it;
    s_tz_unsent = !(app_message_outbox_begin(&it) == APP_MSG_OK &&
                    dict_write_cstring(it, MESSAGE_KEY_WATCH_TZ, s_tzname) == DICT_OK &&
                    app_message_outbox_send() == APP_MSG_OK);
}
// Older names some phones still report, read as the current ones (the rows carry current names).
static void tz_canonical(char *name, size_t sz) {
    static const char *const ALIAS[][2] = {
        { "Asia/Calcutta", "Asia/Kolkata" }, { "Asia/Saigon", "Asia/Ho_Chi_Minh" }, { "Asia/Katmandu", "Asia/Kathmandu" },
        { "America/Buenos_Aires", "America/Argentina/Buenos_Aires" }, { "Europe/Kiev", "Europe/Kyiv" },
        { "Asia/Rangoon", "Asia/Yangon" }, { "Pacific/Enderbury", "Pacific/Kanton" } };
    for (unsigned i = 0; i < ARRAY_LENGTH(ALIAS); i++)
        if (strcmp(name, ALIAS[i][0]) == 0) { strncpy(name, ALIAS[i][1], sz - 1); name[sz - 1] = 0; return; }
}
static void tz_check(void) {
    char name[TIMEZONE_NAME_LENGTH] = "";
    if (clock_is_timezone_set()) clock_get_timezone(name, sizeof(name));
    if (TT_DEV_TZ[0]) strncpy(name, TT_DEV_TZ, sizeof(name) - 1);   // the emulator says "UTC+9": test the swap
    tz_canonical(name, sizeof(name));
    if (strcmp(name, s_tzname) == 0) { if (s_tz_unsent) send_tz(); return; }
    strncpy(s_tzname, name, sizeof(s_tzname) - 1);
    s_tzh = name[0] ? fnv1a(name) : 0;
    zw_dirty();
    send_tz();
}
// full=false (per-second, NORMAL only) redraws just the time layer. full=true
// (every minute, or any non-NORMAL tick) also refreshes date/zones/calendar + vibes.
static void upper(char *p) { for (; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32; }
// ISO 8601 week number (weeks start on Monday; week 1 holds the year's first Thursday).
static int iso_week(const struct tm *t) {
    int wd = (t->tm_wday + 6) % 7;                    // Monday 0 ... Sunday 6
    int w = (t->tm_yday - wd + 10) / 7;
    if (w < 1) {                                      // the last week of the year before
        int py = t->tm_year + 1900 - 1;
        int pdays = (py % 4 == 0 && (py % 100 != 0 || py % 400 == 0)) ? 366 : 365;
        w = (t->tm_yday + pdays - wd + 10) / 7;
    } else if (w == 53) {                             // week 1 of the next year, unless Thursday is still in this one
        int y = t->tm_year + 1900;
        int days = (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365;
        if (t->tm_yday - wd + 3 >= days) w = 1;
    }
    return w;
}
// A blinking colon shows for the first half of each second.
static bool is_colon_item(int id) {   // slot items with a blinking colon: sunrise/sunset and compact times
    return id == IT_SUN || id == IT_ZONE1 || id == IT_ZONE2 || (id >= IT_ZONE3 && id <= IT_ZONE6);
}
static void colon_dirty(void) {   // the time rows and the items with a colon (the large and small clocks: the caller)
    for (int i = 0; i < MAX_Z; i++) if (s_z_layer[i] && !layer_get_hidden(s_z_layer[i])) layer_mark_dirty(s_z_layer[i]);
    rows_dirty_if(is_colon_item);
}
static void colon_half(void *data) {
    s_colon_timer = NULL; s_colon_off = true;
    if (s_time_layer) layer_mark_dirty(s_time_layer);
    if (s_small_layer) layer_mark_dirty(s_small_layer);
    colon_dirty();
}
static void colon_sync(void) {
    if (s_colon_timer) { app_timer_cancel(s_colon_timer); s_colon_timer = NULL; }
    s_colon_off = false;
    if (!(s_opts & OPT_COLON_BLINK) || !secs_shown() || s_pzone == PZ_QUIET) return;
    int ms = (int)(now_ms() % 1000);
    if (ms >= 500) s_colon_off = true; else s_colon_timer = app_timer_register(500 - ms, colon_half, NULL);
}
// When weather came: kept over a restart, written at most every half hour (flash wear).
void wx_stamp(uint32_t key, int *at) {
    *at = (int)time(NULL);
    if (!persist_exists(key) || abs(*at - (int)persist_read_int(key)) >= 1800) persist_write_int(key, *at);
}
// Weather past WX_MAX_AGE is forgotten (in memory only: the next reading brings it back).
static void wx_expire(void) {
    int now = (int)time(NULL);
    if (now - s_wx_at > WX_MAX_AGE && (s_temp_val > NO_TEMP || s_aqi >= 0)) {
        s_temp_val = NO_TEMP; s_aqi = -1;
        if (s_wx_layer) layer_mark_dirty(s_wx_layer);
        rows_dirty();
    }
    if (now - s_pl_at <= WX_MAX_AGE) return;
    ZRow *z[MAX_Z + 1]; int n = 0;
    for (int i = 0; i < s_nz; i++) z[n++] = &s_z[i];
    z[n++] = &s_home;
    for (int i = 0; i < n; i++) {   // the sun and moon follow the hour there; a weather icon goes
        z[i]->temp = NO_TEMP;
        if (z[i]->icon == 1 || z[i]->icon == 2) z[i]->icon = 255;
        else if (z[i]->icon <= 11) z[i]->icon = 0;
    }
    for (int i = 0; i < s_nw; i++) { s_w[i].temp = NO_TEMP; s_w[i].icon = 0; }
}
void update_time(bool full) {
    time_t now = time(NULL);
    struct tm *t = main_tm(now);   // the Main Clock's zone (local unless fixed); date and day too
    if (!t) return;
    hm_text(s_time_buf, sizeof(s_time_buf), t->tm_hour, t->tm_min, true);
    if (s_main_mode == MAIN_FIXED && s_main_off == OFF_UNKNOWN) strcpy(s_time_buf, "--:--");   // its offset is on the way
    strcpy(s_ampm, t->tm_hour >= 12 ? "PM" : "AM");
    strftime(s_secs_buf, sizeof(s_secs_buf), ":%S", t);
    colon_sync();
    if (s_time_layer) layer_mark_dirty(s_time_layer);
    if (s_small_layer) layer_mark_dirty(s_small_layer);
    if (!full && (s_opts & OPT_COLON_BLINK) && secs_shown()) colon_dirty();   // every colon blinks
    if (!full) return;
    wx_expire();
    tz_check();
    strftime(s_dow_buf, sizeof(s_dow_buf), "%a", t);
    for (char *p = s_dow_buf; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
    strftime(s_date_buf, sizeof(s_date_buf), (s_opts & OPT_MONTH_FIRST) ? "%m/%d" : "%d/%m", t);
    strftime(s_dayl_buf, sizeof(s_dayl_buf), "%A", t);
    strftime(s_mon_buf, sizeof(s_mon_buf), "%b", t);
    strftime(s_monl_buf, sizeof(s_monl_buf), "%B", t);
    snprintf(s_dnum_buf, sizeof(s_dnum_buf), "%d", t->tm_mday);
    snprintf(s_week_buf, sizeof(s_week_buf), "%d", iso_week(t));
    snprintf(s_year_buf, sizeof(s_year_buf), "%d", t->tm_year + 1900);
    if (s_opts & OPT_MONTH_FIRST) snprintf(s_fdate_buf, sizeof(s_fdate_buf), "%s %d %d", s_mon_buf, t->tm_mday, t->tm_year + 1900);
    else snprintf(s_fdate_buf, sizeof(s_fdate_buf), "%d %s %d", t->tm_mday, s_mon_buf, t->tm_year + 1900);
    strftime(s_iso_buf, sizeof(s_iso_buf), "%Y-%m-%d", t);
    upper(s_dayl_buf); upper(s_mon_buf); upper(s_monl_buf); upper(s_fdate_buf);
    rows_dirty();                                    // the day and date are slot items
    if (s_cal_layer) layer_mark_dirty(s_cal_layer);  // re-evaluate the imminent/now highlight
    theme_refresh();                                 // hourly / time-of-day / temperature accent
    check_vibes((int)now);                           // 15-min + start buzz
    zw_dirty();                                      // time rows follow the minute
}
#if defined(PBL_HEALTH)
// Average, lowest or highest heart rate since `start`, -1 when Health cannot say. PebbleOS
// answers these only for a start at most 2 hours back, so the items cover the last 2 hours.
static int hr_since(time_t start, time_t now, HealthAggregation a) {
    if (!HAS_HR) return -1;
    if (!(health_service_metric_aggregate_averaged_accessible(HealthMetricHeartRateBPM, start, now, a,
            HealthServiceTimeScopeOnce) & HealthServiceAccessibilityMaskAvailable)) return -1;
    int v = (int)health_service_aggregate_averaged(HealthMetricHeartRateBPM, start, now, a, HealthServiceTimeScopeOnce);
    return v > 0 ? v : -1;
}
#endif
static bool health_shown(void) {   // any health item other than live heart rate
    static const uint8_t HEALTH[] = { IT_STEPS, IT_DIST, IT_KCAL, IT_SLEEP, IT_ACTIVE, IT_HR_AVG, IT_HR_RANGE, IT_DEEP,
                                      IT_STEPS_TYP, IT_STEPS_GOAL, IT_STEPS_LEFT };
    for (unsigned i = 0; i < sizeof(HEALTH); i++) if (item_shown(HEALTH[i])) return true;
    return false;
}
// Read the health items on the face. force: redraw even when no value changed.
void update_health_from(bool force) {
#if defined(PBL_HEALTH)
    if (!health_shown()) return;
    int was[] = { s_steps, s_dist_m, s_kcal, s_sleep_s, s_deep_s, s_active_s, s_hr_avg, s_hr_min, s_hr_max,
                  s_steps_typ, s_steps_day_typ, s_dist_imperial };
    time_t now = time(NULL), start = time_start_of_today();
    // Each metric only while its item is on the face.
    #define HSUM(m, from) (health_service_metric_accessible((m), (from), now) & HealthServiceAccessibilityMaskAvailable \
                           ? (int)health_service_sum((m), (from), now) : -1)
    bool steps_typ = item_shown(IT_STEPS_TYP);
    bool steps_goal = item_shown(IT_STEPS_GOAL) || item_shown(IT_STEPS_LEFT);
    if (item_shown(IT_STEPS) || steps_typ || steps_goal) s_steps = HSUM(HealthMetricStepCount, start);
    if (steps_goal && !s_steps_goal) {   // the goal is a typical whole day: weekdays or weekend days
        time_t end = start + 24 * 3600;
        int typ = (health_service_metric_averaged_accessible(HealthMetricStepCount, start, end,
                       HealthServiceTimeScopeDailyWeekdayOrWeekend) & HealthServiceAccessibilityMaskAvailable)
                  ? (int)health_service_sum_averaged(HealthMetricStepCount, start, end, HealthServiceTimeScopeDailyWeekdayOrWeekend)
                  : -1;
        s_steps_day_typ = typ > 0 ? typ : -1;
    }
    if (item_shown(IT_DIST))   s_dist_m = HSUM(HealthMetricWalkedDistanceMeters, start);
    if (item_shown(IT_KCAL))   s_kcal = HSUM(HealthMetricActiveKCalories, start);
    if (item_shown(IT_SLEEP))  s_sleep_s = HSUM(HealthMetricSleepSeconds, start);   // today's total: last night, as Health counts it
    if (item_shown(IT_DEEP))   s_deep_s = HSUM(HealthMetricSleepRestfulSeconds, start);
    if (item_shown(IT_ACTIVE)) s_active_s = HSUM(HealthMetricActiveSeconds, start);
    #undef HSUM
    time_t two_h = now - 2 * 3600;
    if (item_shown(IT_HR_AVG)) s_hr_avg = hr_since(two_h, now, HealthAggregationAvg);
    if (item_shown(IT_HR_RANGE)) {
        s_hr_min = hr_since(two_h, now, HealthAggregationMin);
        s_hr_max = hr_since(two_h, now, HealthAggregationMax);
    }
    // Typical steps by now: the average over past weekdays (or weekend days) up to this time.
    // No history yet comes back as 0: "--" rather than a lead the size of today's steps.
    if (steps_typ) {
        int typ = (health_service_metric_averaged_accessible(HealthMetricStepCount, start, now,
                       HealthServiceTimeScopeDailyWeekdayOrWeekend) & HealthServiceAccessibilityMaskAvailable)
                  ? (int)health_service_sum_averaged(HealthMetricStepCount, start, now, HealthServiceTimeScopeDailyWeekdayOrWeekend)
                  : -1;
        s_steps_typ = typ > 0 ? typ : -1;
    }
    bool imp = health_service_get_measurement_system_for_display(HealthMetricWalkedDistanceMeters)
                      == MeasurementSystemImperial;
    if (imp != s_dist_imperial) { s_dist_imperial = imp; fit_dirty(); }   // KM or MI: the rows refit
    int now_v[] = { s_steps, s_dist_m, s_kcal, s_sleep_s, s_deep_s, s_active_s, s_hr_avg, s_hr_min, s_hr_max,
                    s_steps_typ, s_steps_day_typ, s_dist_imperial };
    if (!force && memcmp(was, now_v, sizeof(was)) == 0) return;   // nothing new: no redraw
#endif
#if TT_FIXTURE
    fixture_health();
#endif
    rows_dirty();
}
void update_health(void) { update_health_from(true); }
// Health every 10 s: read the items, and redraw only when one has changed.
static void health_poll(void *data) {
    s_health_timer = NULL;
    if (health_every() != 10 || !health_shown()) return;
    update_health_from(false);
    s_health_timer = app_timer_register(10000, health_poll, NULL);
}
void health_timer_set(void) {          // after any settings message (the setting, rows, layout) and at start
    bool want = health_every() == 10 && health_shown();
    if (want && s_health_timer) return;   // already running: keep its pace
    if (s_health_timer) { app_timer_cancel(s_health_timer); s_health_timer = NULL; }
    if (want) s_health_timer = app_timer_register(10000, health_poll, NULL);
}
// At start: tell the phone, which may have kept running and skips what it thinks the watch
// already has (notifications are not kept over a restart). Retried while the outbox is busy.
void hello_phone(void *data) {
    int tries = (int)(intptr_t)data;
    DictionaryIterator *it;
    if (app_message_outbox_begin(&it) == APP_MSG_OK) {
        dict_write_uint8(it, MESSAGE_KEY_REQUEST_WEATHER, 1);
        if (app_message_outbox_send() == APP_MSG_OK) return;
    }
    if (tries < 3) app_timer_register(3000, hello_phone, (void *)(intptr_t)(tries + 1));
}
static int s_hr_drawn = -2;   // the bpm the face last drew (-2: none yet)
void update_hr(void) {
    if (!HAS_HR || !item_shown(IT_HR)) return;   // no sensor, or nothing to show it in
#if defined(PBL_HEALTH)
    // While live, prefer the RAW metric: the filtered one is documented as "at most
    // 15 minutes old", which is useless for a number meant to move as you watch it.
    HealthValue v = 0;
    if (s_hr_live) v = health_service_peek_current_value(HealthMetricHeartRateRawBPM);
    if (v <= 0)    v = health_service_peek_current_value(HealthMetricHeartRateBPM);
    s_hr_bpm = (int)v;
#endif
#if TT_FIXTURE
    s_hr_bpm = 68;
#elif TT_DEV_STATE == 8
    s_hr_bpm = 68 + (int)(time(NULL) / 2 % 4);   // the store GIF: the emulator has no reading in time
#endif
    if (s_hr_bpm != s_hr_drawn) { s_hr_drawn = s_hr_bpm; rows_dirty_if(is_hr_item); }
}
// Every new reading repaints the row — that is what makes the number live.
void health_handler(HealthEventType event, void *context) {
#if defined(PBL_HEALTH)
    if (event == HealthEventHeartRateUpdate) update_hr();
    else if (event == HealthEventSignificantUpdate) update_health();   // a new day, or history changed
    else if ((event == HealthEventMovementUpdate || event == HealthEventSleepUpdate) && !health_every())
        update_health_from(false);   // auto: as the watch reports (10 s and a minute keep their own pace)
#endif
}
void battery_callback(BatteryChargeState state) {
    s_battery_level = state.charge_percent;
#if TT_FIXTURE
    s_battery_level = 80;
#endif
    reconfigure_soon();   // low power mode follows the level and the charger
    if (state.is_charging && s_hr_live) hr_live_set(false);   // plugged in: stop MEASURE
    rows_dirty();
    if (s_time_layer) layer_mark_dirty(s_time_layer);   // its charging icon
}
void connection_callback(bool connected) {          // the Bluetooth icon
    rows_dirty();
    if (s_time_layer) layer_mark_dirty(s_time_layer);
}
