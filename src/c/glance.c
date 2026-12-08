// Kojipu Watch: Scrolling text, live heart rate, the Glance and the dev states.

#include "face.h"

// One-shot carousel (~30fps, 2px/frame): A) scroll left until the end of the line
// sits on the right edge; B) pause 1s; C) keep scrolling so the line exits left and
// its wrap-around copy slides in to land exactly at the default start, then stop.
#define CT_FPS_MS 33
#define CT_PX     2
// During a Glance long texts keep scrolling: a new pass starts only when one more pass (as
// long as the last one took) still ends before the deadline, ~8 s before the Glance ends,
// so a pass is never cut off and the text rests at its start when the Glance is over.
#define GLANCE_SCROLL_MARGIN_MS 8000
// Sampling every second keeps the optical sensor lit, so it is strictly on request:
// a glance turns it on and it drops back to the lazy cadence exactly TT_HR_LIVE_HOLD_MS
// later. That is the ONLY timer: live HR lasts the Glance length from the shake and is not
// tied to the seconds countdown, which runs its own length. The red "!" beside the bpm is
// what tells you the number is still live. Never left running (DND and exit also stop it).
#define TT_HR_LIVE_PERIOD_S 1

static void scroll_phaseC(void *data);
static void scroll_phaseA(void *data);
static void hr_live_revert(void *data);

int s_wx_at = 0;
int s_pl_at = 0;          // when the weather here / the places' weather last came
Layer *s_cal_layer;
int s_hr_period = 0;          // heart rate sample period outside a Glance (s; 0: the system's, about 10 min)
int s_notif_n = -1;
char s_notif_app[16] =  "";
char s_notif_t[40] =  "";
char s_text[32] = "";          // the text complication's text
static AppTimer *s_mq_timer = NULL;
static uint64_t s_mq_started = 0;
// Live HR during a glance. The default cadence is deliberately lazy and the filtered
// metric is documented as "at most 15 minutes old", so a glance asks for 1s sampling
// and reads the RAW metric — the most recent sample rather than a smoothed average.
bool s_hr_live = false;                    // MEASURE: HR sensor sampling every second
bool s_glance = false;                     // GLANCE: the minutes after a wrist shake
AppTimer *s_glance_timer = NULL;
AppTimer *s_hr_live_timer = NULL;          // auto-revert to the lazy cadence
int  s_glance_s = 60;                 // Glance length: 15, 30, 60, 120 or 180 s
char s_badge_txt[52] =  "";          // text: up to 50 (it scrolls)  // badge, from pkjs config (none by default)
int s_wx_icon_i = 0;                       // (as stored)
int s_nxt_s = 0;
int s_nxt_e = 0;
char s_nxt_t[40] =  "";
int    s_ct_areaw = 0;                      // visible width of the title area (px)
int    s_ct_textw = 0;                      // full pixel width of the text
bool   s_scrolling = false;
int    s_ct_scroll_px = 0;                  // current scroll offset — shifts text left
AppTimer *s_scroll_timer = NULL;
int s_scroll_repeats = 0;          // remaining carousel passes to run back-to-back
uint64_t s_scroll_deadline = 0;            // ms; 0: one pass only
uint64_t now_ms(void) { time_t t; uint16_t ms; time_ms(&t, &ms); return (uint64_t)t * 1000 + ms; }
static bool another_pass(uint64_t started) {
    uint64_t now = now_ms();
    return s_scroll_deadline && now + (now - started) + 1000 < s_scroll_deadline;
}
static uint64_t s_ct_started = 0;          // when the title's current pass began
static void scroll_finish(void) {
    s_scroll_timer = NULL;
    s_ct_scroll_px = 0;
    if (s_scroll_repeats > 1 || another_pass(s_ct_started)) {   // another pass requested, or the Glance has time
        if (s_scroll_repeats > 1) s_scroll_repeats--;
        if (s_cal_layer) layer_mark_dirty(s_cal_layer);
        s_ct_started = now_ms() + 1000;
        s_scroll_timer = app_timer_register(1000, scroll_phaseA, NULL);   // a second at rest between passes
        return;
    }
    s_scroll_repeats = 0; s_scrolling = false; // copy is now where the original starts
    if (s_cal_layer) layer_mark_dirty(s_cal_layer);
}
static void scroll_to_C(void *data) {          // after the 1s pause
    s_scroll_timer = app_timer_register(CT_FPS_MS, scroll_phaseC, NULL);
}
static void scroll_phaseC(void *data) {
    s_scroll_timer = NULL;
    int endC = s_ct_textw + CT_GAP;            // wrap-around copy reaches x = 0
    s_ct_scroll_px += CT_PX;
    if (s_ct_scroll_px >= endC) { scroll_finish(); return; }
    if (s_cal_layer) layer_mark_dirty(s_cal_layer);
    s_scroll_timer = app_timer_register(CT_FPS_MS, scroll_phaseC, NULL);
}
static void scroll_phaseA(void *data) {
    s_scroll_timer = NULL;
    int endA = s_ct_textw - s_ct_areaw;        // end of line on the right edge
    if (endA < 0) endA = 0;
    s_ct_scroll_px += CT_PX;
    if (s_ct_scroll_px >= endA) {
        s_ct_scroll_px = endA;
        if (s_cal_layer) layer_mark_dirty(s_cal_layer);
        s_scroll_timer = app_timer_register(1000, scroll_to_C, NULL);  // 1s pause
        return;
    }
    if (s_cal_layer) layer_mark_dirty(s_cal_layer);
    s_scroll_timer = app_timer_register(CT_FPS_MS, scroll_phaseA, NULL);
}
void start_title_scroll_n(int repeats) {
    if (!in_layout('K')) return;                       // calendar not on the face
    if (s_ct_textw <= s_ct_areaw) return;             // fits — nothing to scroll
    if (s_scrolling) {                                // already running — just bump the count
        if (repeats > s_scroll_repeats) s_scroll_repeats = repeats;
        return;
    }
    s_scroll_repeats = repeats;
    s_scrolling = true; s_ct_scroll_px = 0;
    if (s_scroll_timer) app_timer_cancel(s_scroll_timer);
    s_ct_started = now_ms() + 300;
    s_scroll_timer = app_timer_register(300, scroll_phaseA, NULL);
}
static void start_title_scroll(void) { start_title_scroll_n(1); }
// One pass of every text that does not fit (mq_draw), each at its own length; the next pass
// starts when the longest is done.
static void mq_step(void *data) {
    s_mq_timer = NULL;
    bool moving = false, any = false;
    for (int k = 0; k < MQ_N; k++) {
        if (s_mq[k].w <= s_mq[k].room || !s_mq[k].w) { s_mq[k].off = 0; continue; }   // fits, or not on the face
        any = true;
        if (s_mq[k].done) continue;
        s_mq[k].off += CT_PX;
        if (s_mq[k].off >= s_mq[k].w + CT_GAP) { s_mq[k].off = 0; s_mq[k].done = true; } else moving = true;
        Layer *l = k == MQ_TEXT ? s_text_layer : k == MQ_HERE ? s_wx_layer : k == MQ_NOTIF ? s_notif_layer : k >= MQ_PLACE ? s_w_layer[k - MQ_PLACE] : NULL;
        if (l) layer_mark_dirty(l); else rows_dirty();   // the badge: its slot row, or beside the small clock
    }
    if (moving) { s_mq_timer = app_timer_register(CT_FPS_MS, mq_step, NULL); return; }
    for (int k = 0; k < MQ_N; k++) s_mq[k].done = false;
    if (any && another_pass(s_mq_started)) { s_mq_started = now_ms() + 1000; s_mq_timer = app_timer_register(1000, mq_step, NULL); return; }
    s_wx_day_text = false;   // done: the weather row rests on its condition
    if (s_wx_layer) layer_mark_dirty(s_wx_layer);
}
static void start_mq_scroll(void) {
    if (s_mq_timer) return;
    s_wx_day_text = true;   // drawn, and so measured, before the first step
    if (s_wx_layer) layer_mark_dirty(s_wx_layer);
    s_mq_started = now_ms() + 300;
    s_mq_timer = app_timer_register(300, mq_step, NULL);
}
void stop_mq_scroll(void) {
    if (s_mq_timer) { app_timer_cancel(s_mq_timer); s_mq_timer = NULL; }
    memset(s_mq, 0, sizeof(s_mq));   // measured again when drawn
    s_wx_day_text = false;
}
// While the heart rate is live with the heart icon, a redraw each second keeps the pulse going
// (heart-rate readings alone come irregularly).
AppTimer *s_pulse_timer = NULL;
static void pulse_tick(void *data) {
    s_pulse_timer = NULL;
    if (!s_hr_live || (s_opts & OPT_HR_LABEL)) return;
#if TT_DEV_STATE == 8
    update_hr();
#endif
    rows_dirty_if(is_hr_item);
    s_pulse_timer = app_timer_register(1000 - (int)(time_ms(NULL, NULL) % 1000), pulse_tick, NULL);
}
void hr_live_set(bool on) {
    if (on && compute_pzone() == PZ_QUIET) return;   // no sensors in DND
    if (on && s_low) return;                         // nor in low power mode
    if (on && battery_state_service_peek().is_charging) return;   // no MEASURE while charging
    if (on && !item_shown(IT_HR)) return;                          // no heart rate on the face, no sensor
    if (!HAS_HR) on = false;      // no sensor to sample
    if (on == s_hr_live) return;
    s_hr_live = on;
#if defined(PBL_HEALTH)
    health_service_set_heart_rate_sample_period(on ? TT_HR_LIVE_PERIOD_S : s_hr_period);   // after a Glance: the chosen period
#endif
    if (s_hr_live_timer) { app_timer_cancel(s_hr_live_timer); s_hr_live_timer = NULL; }
    if (on) s_hr_live_timer = app_timer_register(s_glance_s * 1000, hr_live_revert, NULL);
    if (s_pulse_timer) { app_timer_cancel(s_pulse_timer); s_pulse_timer = NULL; }
    if (on && !(s_opts & OPT_HR_LABEL)) pulse_tick(NULL);
    update_hr();                  // show the freshest value we already have
    rows_dirty_if(is_hr_item);    // and the live mark, on or off
}
static void hr_live_revert(void *data) { s_hr_live_timer = NULL; hr_live_set(false); }
// GLANCE: ONE trigger, every extra. A wrist shake is "I am looking at the watch", and it
// brings up what the settings switch on for the Glance length (1-3 minutes):
//   - the seconds counter (Seconds: during a Glance; counts to the last :00, then stops)
//   - scrolls the long calendar title
//   - the battery level beside the icon
//   - switches HR to LIVE (1s updates, freshest sample)
// It all reverts by itself, so there is nothing to turn off by hand and the sensors never
// idle on. With Glance off the accel sensor is not even subscribed.
void glance_end(void *data) {
    s_glance_timer = NULL;
    s_glance = false;
    rows_dirty();
}
static void on_activity(void) {
    if (s_opts & OPT_NO_GLANCE) return;   // Glance switched off in the settings
    if (!s_low) wake_seconds();           // low power: no seconds
    if (!(s_opts & OPT_G_NO_SCROLL)) {
        s_scroll_deadline = s_low ? 0 : now_ms() + (uint64_t)s_glance_s * 1000 - GLANCE_SCROLL_MARGIN_MS;   // low power: one pass
        start_title_scroll(); start_mq_scroll();
    }
    if (!(s_opts & OPT_G_NO_BATT)) {      // battery level beside the icon, charging or not
        s_glance = true;
        if (s_glance_timer) app_timer_cancel(s_glance_timer);
        s_glance_timer = app_timer_register(s_glance_s * 1000, glance_end, NULL);
        rows_dirty();
    }
    if (!(s_opts & OPT_G_NO_HR)) hr_live_set(true);   // MEASURE unless charging or in DND
}
void tap_handler(AccelAxisType axis, int32_t direction) { on_activity(); }
// Touch is INERT on a watchface and this handler is never called. PebbleOS's
// applib/touch_service.c returns a NULL service state for a watchface task
// ("Touch is reserved for watchapps; watchfaces must not consume it"), so
// touch_service_subscribe() silently no-ops. Note touch_service_is_enabled() does
// NOT reflect that gate — it reports the global setting and still says true — so it
// cannot be used to detect the block. Left wired to the same trigger so the face
// gains touch for free if Core Devices ever opens it to watchfaces.
void touch_handler(const TouchEvent *event, void *context) {
    if (event->type == TouchEvent_Touchdown) on_activity();
}
#if TT_DEV_STATE > 0
static int s_dev_cycle = 1;
static void dev_apply_state(int st) {
    int now = (int)time(NULL);
    s_cur_s = s_cur_e = s_nxt_s = s_nxt_e = s_tmr_s = 0;
    s_cur_t[0] = s_nxt_t[0] = s_tmr_t[0] = 0;
    switch (st) {
    case 1: s_nxt_s=now+2*3600; s_nxt_e=now+3*3600; strcpy(s_nxt_t,"TEAM STANDUP AND PLANNING"); break;
    case 2: s_nxt_s=now+10*60;  s_nxt_e=now+40*60;  strcpy(s_nxt_t,"DESIGN SYNC WITH PLATFORM"); break;
    case 3: s_cur_s=now-10*60;  s_cur_e=now+50*60;  strcpy(s_cur_t,"CALL DAVID ABOUT LAUNCH"); break;
    case 4: s_cur_s=now-10*60;  s_cur_e=now+50*60;  strcpy(s_cur_t,"DEEP WORK BLOCK FOCUS");
            s_nxt_s=now+8*60;   s_nxt_e=now+38*60;  strcpy(s_nxt_t,"INTERVIEW WITH CANDIDATE"); break;
    case 5: s_tmr_s=now+18*3600; strcpy(s_tmr_t,"TOKYO TRIP DEPARTURE DAY"); break;
    case 6: s_cur_s=now-10*60;  s_cur_e=now+50*60;  strcpy(s_cur_t,"QUARTERLY BUSINESS REVIEW"); break;
    case 7: s_nxt_s=now+47*60; s_nxt_e=s_nxt_s+1800; strcpy(s_nxt_t,"TEAM CALL");   // store screenshots (made up, today at any hour)
            s_notif_n=3; strcpy(s_notif_app,"MAIL"); strcpy(s_notif_t,"DINNER AT 8?");
            s_wx_icon_i=6; strcpy(s_cond_buf,"Rain"); break;   // rain here (the temperature stays real)
    case 8: {   // the store Glance GIF: the same, with a long meeting at 23:00 today that scrolls
            time_t tt = now; struct tm *lt = localtime(&tt);
            s_nxt_s = now - (lt->tm_hour * 3600 + lt->tm_min * 60 + lt->tm_sec) + 23 * 3600;
            s_nxt_e = s_nxt_s + 3600; strcpy(s_nxt_t, "PRODUCT DESIGN");
            s_notif_n=3; strcpy(s_notif_app,"MAIL"); strcpy(s_notif_t,"DINNER AT 8?");
            s_wx_icon_i=6; strcpy(s_cond_buf,"Rain"); break; }
    }
    if (s_cal_layer) layer_mark_dirty(s_cal_layer);
}
#endif
#if (TT_DEV_STATE > 0) && (TT_DEV_STATE == 10)
// then the spot beside the large clock: Bluetooth lost, DND, DND as an icon, charging with AM/PM, seconds
static void dev_status(void *data) {
    static int k = 0;
    s_opts = (s_opts & ~(OPT_SECS_MASK | OPT_DND_ICON | OPT_CLOCK_MASK)) | OPT_CLOCK_ST | (k == 2 ? OPT_DND_ICON : 0) | (k == 3 ? 2 : 1);
    s_pzone = k == 1 || k == 2 ? PZ_QUIET : PZ_NORMAL; if (k == 4) { s_glance_s = 15; on_activity(); }   // a short Glance
    s_dev_icon = k == 0 ? ICON_BLUETOOTH : k == 2 ? ICON_DND : k == 3 ? ICON_CHARGING : NULL;
    s_wx_at = (int)time(NULL); s_temp_val = k == 2 ? -12 : 18; s_rain = k == 3 ? 100 : 70;   // with the rain warning
    s_rain_at = k == 1 ? s_wx_at - 600 : k == 4 ? 0 : s_wx_at + 3600;
    update_time(true); layer_mark_dirty(s_time_layer);
    k = (k + 1) % 5;
    app_timer_register(k == 0 ? 20000 : 5000, dev_status, NULL);
}
static void dev_big(void *data) {   // the large clock with seconds and a blinking colon
    app_timer_register(15000, dev_status, NULL);
    snprintf(s_layout, sizeof(s_layout), "%s", PBL_IF_ROUND_ELSE("TTLZNKHE", SLOTS == 6 ? "TTLNKH" : "TTLZNKHE"));   // the Duo: 6 rows s_opts |= OPT_COLON_BLINK | (SECS_ALWAYS << OPT_SECS_SHIFT);
    apply_layout(); reconfigure(); update_time(true);
}
static void dev_phase(void *data) {
    if (!data) { on_activity(); app_timer_register(25000, dev_phase, s_text); return; }
    s_wx_at = s_pl_at = (int)time(NULL) - WX_MAX_AGE - 60;
    s_notif_n = -2; s_notif_app[0] = s_notif_t[0] = 0; s_pzone = PZ_QUIET;
    update_time(true); zw_dirty(); layer_mark_dirty(s_notif_layer);
    app_timer_register(20000, dev_big, NULL);
}
static void dev_long(void) {
    snprintf(s_layout, sizeof(s_layout), "%s", SLOTS == 6 ? "MXLWNK" : "MXLWZNKH"); s_clock_item = IT_BATT;
    strcpy(s_badge_icon, ICON_HEART); strcpy(s_badge_txt, "A LONG BADGE TEXT");
    s_nxt_s = (int)time(NULL) + 7200; s_nxt_e = s_nxt_s + 1800; strcpy(s_nxt_t, "TEAM STANDUP AND PLANNING"); strcpy(s_text, "CALL MUM AT SEVEN TODAY");
    strcpy(s_cond_buf, "Overcast"); s_temp_val = 18; s_wx_icon_i = 3;
    s_notif_n = 3; strcpy(s_notif_app, "MAIL"); strcpy(s_notif_t, "DINNER AT 8?");
    s_nw = 2; s_nz = 1;
    strcpy(s_w[0].code, "LON"); s_w[0].icon = 3;  s_w[0].temp = 18;  strcpy(s_w[0].cond, "Overcast");
    strcpy(s_w[1].code, "PRG"); s_w[1].icon = 11; s_w[1].temp = -12; strcpy(s_w[1].cond, "Icy rain");
    strcpy(s_z[0].code, "SYD"); s_z[0].off = 39600; s_z[0].temp = 24; s_z[0].icon = 6;
    s_wx_at = s_pl_at = (int)time(NULL);
    s_wx_day = local_day(time(NULL)); s_whi[0] = 20; s_wlo[0] = 14; s_rain = 30; s_rain_until = s_wx_at + 7200;
    app_timer_register(20000, dev_phase, NULL);
}
#endif
#if TT_DEV_STATE > 0
void dev_cycle_tick(void *data) {                     // rotate modes (TT_DEV_STATE==9)
    s_dev_cycle = (s_dev_cycle >= 6) ? 1 : s_dev_cycle + 1;
    dev_apply_state(s_dev_cycle);
    app_timer_register(9000, dev_cycle_tick, NULL);
}
void dev_scroll_tick(void *data) {                    // auto-demo the marquee
    start_title_scroll();
    app_timer_register(6000, dev_scroll_tick, NULL);
}
#endif
void dev_inject_cal(void) {
#if TT_DEV_STATE == 9
    s_dev_cycle = 1; dev_apply_state(1);
#elif TT_DEV_STATE == 10
    dev_long();
#elif TT_DEV_STATE > 0
    dev_apply_state(TT_DEV_STATE);
#endif
}
