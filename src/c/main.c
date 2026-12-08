/**
 * Kojipu Watch — Pebble Time 2 (emery) watchface  ·  v2.3.1
 *
 * Inverted vintage-Casio "module" look: black bg, white text, red accents,
 * rounded 1px border + white 1px section dividers. All text is the TT pixel font
 * (sources in fonts/, compiled by tools/fontc.py); icons come from src/c/icons.h.
 *
 * 7 sections (200x228):
 *   2..26   header  : DOW (white) + DD/MM (white, red '/')
 *   26..85  time    : big monospace HH:MM (white) + red :SS in a Glance / DND
 *   85..113 weather : main-tz (red) + condition (white) + NN° (red) C (white)
 *   time rows      : code (accent) + HH:MM + icon + temperature (any slots, see the layout)
 *   169..197 calend : next meeting (placeholder)
 *   197..225 info   : HR (red) + battery (white)
 *
 * EVERY text element is custom-drawn and vertically centered with one shared
 * rule: y = (sectionH - textH)/2 - fontSize/8   (the /8 corrects LECO's top
 * leading, which the TT font keeps). This keeps all sections aligned identically.
 *
 * Modules (shared declarations in face.h, dev switches in dev.h):
 *   main.c      start-up: saved settings, services, the window
 *   layout.c    layout queries, applying a layout, the window's layers
 *   text.c      text measuring and drawing helpers, the colour theme
 *   draw.c      frame, Main Clock, weather here, time rows, place weather, calendar
 *   slots.c     slot rows and their items, the notification and text rows
 *   glance.c    scrolling text, live heart rate, the Glance, dev states
 *   data.c      buzzes, time zone, colons, weather age, time, health, heart rate
 *   power.c     power zones, low power mode, the seconds window, the tick
 *   messages.c  phone messages and saving them
 */

#include "face.h"

Window *s_window;
static void load_persist(void) {
    if (persist_exists(PK_TEMP)) s_temp_val = persist_read_int(PK_TEMP);
    if (persist_exists(PK_CLOCK_IT)) s_clock_item = persist_read_int(PK_CLOCK_IT);
    s_wx_at = persist_exists(PK_WX_AT) ? persist_read_int(PK_WX_AT) : 0;   // unknown: old, until the phone sends it again
    s_pl_at = persist_exists(PK_PL_AT) ? persist_read_int(PK_PL_AT) : 0;
    if (persist_exists(PK_COND)) persist_read_string(PK_COND, s_cond_buf, sizeof(s_cond_buf));
    if (persist_exists(PK_BADGE_I)) persist_read_string(PK_BADGE_I, s_badge_icon, sizeof(s_badge_icon));
    if (persist_exists(PK_BADGE_T)) persist_read_string(PK_BADGE_T, s_badge_txt, sizeof(s_badge_txt));
    if (persist_exists(PK_OPTS)) s_opts = persist_read_int(PK_OPTS);
    if (persist_exists(PK_ZROWS)) {
        uint8_t b[8 + (1 + MAX_Z) * ZROW_LEN];
        int len = persist_read_data(PK_ZROWS, b, sizeof(b));
        if (len > 0) zrows_parse(b, len);
    }
    if (persist_exists(PK_WROWS)) {
        uint8_t b[1 + MAX_W * WROW_LEN];
        int len = persist_read_data(PK_WROWS, b, sizeof(b));
        if (len > 0) wrows_parse(b, len);
    }
    if (persist_exists(PK_WXI)) s_wx_icon_i = persist_read_int(PK_WXI);
    if (persist_exists(PK_WXX)) { uint8_t b[32]; int len = persist_read_data(PK_WXX, b, sizeof(b)); if (len > 0) wxx_parse(b, len); }
    if (persist_exists(PK_SZONES)) { uint8_t b[1 + 7 * MAX_SZ]; int len = persist_read_data(PK_SZONES, b, sizeof(b)); if (len > 0) szones_parse(b, len); }
    if (persist_exists(PK_RAIN_AT)) s_rain_at = persist_read_int(PK_RAIN_AT);
    if (persist_exists(PK_RAIN_ID)) s_rain_id = persist_read_int(PK_RAIN_ID);
    if (persist_exists(PK_AQI)) s_aqi = persist_read_int(PK_AQI);
    if (persist_exists(PK_CD_AT)) s_cd_at = persist_read_int(PK_CD_AT);
    if (persist_exists(PK_CD_LBL)) persist_read_string(PK_CD_LBL, s_cd_lbl, sizeof(s_cd_lbl));
    if (persist_exists(PK_SGOAL)) s_steps_goal = persist_read_int(PK_SGOAL);
    bool rows_read = false;
    if (persist_exists(PK_ROWS)) {
        uint8_t b[1 + MAX_ROWS * 3];
        int len = persist_read_data(PK_ROWS, b, sizeof(b));
        rows_read = len > 0 && rows_parse(b, len);
    }
    if (persist_exists(PK_COLORS)) {
        uint8_t b[6 + MAX_ACC + 10];
        int len = persist_read_data(PK_COLORS, b, sizeof(b));
        Theme t;
        if (len > 0 && theme_parse(b, len, &t)) s_theme = t;
    }
    if (persist_exists(PK_LAYOUT)) {
        char l[SLOTS + 4] = "";   // room past this watch's rows: a longer stored layout is seen as one, never cut to fit
        persist_read_string(PK_LAYOUT, l, sizeof(l));
        if (strchr(l, 'D') && !rows_read) {   // an old layout keeps the slot rows it had then
            static const uint8_t OLD_ROWS[MAX_ROWS][3] = { { IT_HR, IT_STATUS, IT_BATT }, { IT_STEPS, 0, IT_DIST }, { IT_SLEEP, 0, IT_KCAL } };
            memcpy(s_rows, OLD_ROWS, sizeof(s_rows));
        }
        layout_upgrade(l);
        if (layout_ok(l)) strcpy(s_layout, l);
    }
    // last calendar state, so the row shows immediately instead of a placeholder
    if (persist_exists(PK_CUR_S)) s_cur_s = persist_read_int(PK_CUR_S);
    if (persist_exists(PK_CUR_E)) s_cur_e = persist_read_int(PK_CUR_E);
    if (persist_exists(PK_CUR_T)) persist_read_string(PK_CUR_T, s_cur_t, sizeof(s_cur_t));
    if (persist_exists(PK_TEXT)) persist_read_string(PK_TEXT, s_text, sizeof(s_text));
    if (persist_exists(PK_GLANCE_S)) s_glance_s = persist_read_int(PK_GLANCE_S);
    if (persist_exists(PK_HEALTH_EVERY)) s_health_every = persist_read_int(PK_HEALTH_EVERY);
    if (persist_exists(PK_LOW_PCT)) s_low_pct = persist_read_int(PK_LOW_PCT);
    if (persist_exists(PK_HR_PERIOD)) s_hr_period = persist_read_int(PK_HR_PERIOD);
    if (persist_exists(PK_MEET_LEAD)) s_meet_lead = persist_read_int(PK_MEET_LEAD);
#if defined(PBL_HEALTH)
    if (HAS_HR && s_hr_period > 0) health_service_set_heart_rate_sample_period(s_hr_period);
#endif
    if (persist_exists(PK_NXT_S)) s_nxt_s = persist_read_int(PK_NXT_S);
    if (persist_exists(PK_NXT_E)) s_nxt_e = persist_read_int(PK_NXT_E);
    if (persist_exists(PK_NXT_T)) persist_read_string(PK_NXT_T, s_nxt_t, sizeof(s_nxt_t));
    if (persist_exists(PK_TMR_S)) s_tmr_s = persist_read_int(PK_TMR_S);
    if (persist_exists(PK_TMR_T)) persist_read_string(PK_TMR_T, s_tmr_t, sizeof(s_tmr_t));
#if TT_FIXTURE
    fixture_apply();
#endif
    dev_inject_cal();   // no-op unless TT_DEV_STATE > 0
    vibe_baseline();    // don't buzz retroactively for the cached next event
}
// Quick View slides in or out: the visible area changes, the rows follow.
static void ua_change(AnimationProgress progress, void *ctx) {
    if (!s_window) return;
    GRect ub = layer_get_unobstructed_bounds(window_get_root_layer(s_window));
    int vb = ub.origin.y + ub.size.h;
    if (vb == s_vis_bottom) return;
    s_vis_bottom = vb;
    int was = s_cut;
    compute_cut();
    if (s_cut != was) apply_layout();
}
#if TT_DEV_STATE || TT_FIXTURE
// Dev builds: the least free heap seen, logged when it drops (the Duo has 64 KB in all).
static size_t s_heap_low = (size_t)-1;
static void heap_watch(void *d) {
    (void)d;
    size_t f = heap_bytes_free();
    if (f < s_heap_low) { s_heap_low = f; APP_LOG(APP_LOG_LEVEL_INFO, "heap low %u free, %u used", (unsigned)f, (unsigned)heap_bytes_used()); }
    app_timer_register(250, heap_watch, NULL);
}
#endif
static void init(void) {
    load_persist();
    theme_refresh();   // colours before the first draw
    s_window = window_create();
    window_set_background_color(s_window, s_bg);
    window_set_window_handlers(s_window, (WindowHandlers) {
        .load = window_load, .unload = window_unload });
    window_stack_push(s_window, true);
#if TT_DEV_STATE || TT_FIXTURE
    heap_watch(NULL);
#endif
#if PBL_API_EXISTS(unobstructed_area_service_subscribe)
    unobstructed_area_service_subscribe((UnobstructedAreaHandlers){ .change = ua_change }, NULL);
    ua_change(0, NULL);   // already showing when the face opens
#endif

    battery_state_service_subscribe(battery_callback);
    connection_service_subscribe((ConnectionHandlers) { .pebble_app_connection_handler = connection_callback });
#if defined(PBL_HEALTH)
    health_service_events_subscribe(health_handler, NULL);   // live HR readings
#endif
    health_timer_set();
    app_message_register_inbox_received(inbox_received_callback);
    app_message_register_outbox_failed(outbox_failed_callback);
    app_message_open(768, 64);   // the largest face message is about 520 bytes (test/settings.test.js)
    app_timer_register(2000, hello_phone, (void *)(intptr_t)0);
    reconfigure();   // minute tick by default + shake/touch sensors + notifies pkjs
#if TT_DEV_STATE == 9
    app_timer_register(9000, dev_cycle_tick, NULL);    // rotate through all modes
#endif
#if TT_DEV_STATE > 0 && !TT_STORE && !TT_FIXTURE   // store and fixture builds: the title moves only in a Glance
    app_timer_register(3000, dev_scroll_tick, NULL);   // auto-demo the title scroll
#endif
}
static void deinit(void) {
    if (s_glance_timer) { app_timer_cancel(s_glance_timer); s_glance_timer = NULL; }
    if (s_scroll_timer) { app_timer_cancel(s_scroll_timer); s_scroll_timer = NULL; }
    if (s_hr_live_timer) { app_timer_cancel(s_hr_live_timer); s_hr_live_timer = NULL; }
#if defined(PBL_HEALTH)
    // Documented: an uncancelled request outlives the app for a while. Always cancel.
    if (HAS_HR) health_service_set_heart_rate_sample_period(0);
    health_service_events_unsubscribe();
#endif
    tick_timer_service_unsubscribe();
    battery_state_service_unsubscribe();
    connection_service_unsubscribe();
    accel_tap_service_unsubscribe();
    touch_service_unsubscribe();
    window_destroy(s_window);
}
int main(void) {
    init();
    app_event_loop();
    deinit();
    return 0;
}
