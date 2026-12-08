// Kojipu Watch: Power zones, low power mode, the seconds window and the tick.

#include "face.h"

// Mark the exact instant of :00 while the seconds window is up — the moment you press
// the crown on the analog watch. The COUNT says which crossing it is: 1 buzz on the
// first, 2 on the second, so the glance doubles as a short timer you can follow
// without looking, and the two-buzz means no more are coming.
// Deliberately lighter than vibes_short_pulse(), which is a notification and feels
// like one. Silent in Quiet Time, like every other buzz on this face.
#define TT_TICK_VIBE_MS   60    // one pulse
#define TT_TICK_VIBE_GAP  140   // gap between pulses, wide enough to count them

static void tick_handler(struct tm *tick_time, TimeUnits units_changed);

static int  s_applied_tick = -1;      // configured tick: -1 none, 0 minute, 1 second
static bool s_applied_sensors = false;// shake/touch currently subscribed?
bool s_show_hr = true;                // hidden in QUIET
// Seconds-on-demand: a Glance (wrist shake) shows seconds, counting until the Nth :00 then
// stopping. Glance length + 1 crossings: a one-minute Glance gives a 1-2 min window, enough
// to catch a clean minute boundary twice while keeping the per-second tick short.
bool s_secs_active = false;
int  s_secs_zeros = 0;                // :00 crossings seen since the shake
bool s_secs_stopping = false;         // last :00 shown — blank on the next tick
int  secs_mode(void) {
#if defined(PBL_PLATFORM_FLINT)
    return SECS_OFF;   // the Duo's large clock has no room for seconds: no per-second redraws or :00 buzz
#else
    int m = (s_opts & OPT_SECS_MASK) >> OPT_SECS_SHIFT; return m > SECS_ALWAYS ? SECS_GLANCE : m;
#endif
}
int  s_health_every = 0;              // health items refresh: 0 auto, 10 or 60 s
// LOW POWER: below s_low_pct battery (not charging) the face slows down like quiet mode but
// keeps the Glance: no seconds, no live heart rate, each long text scrolls once, health once a
// minute, and the phone updates as at night.
int  s_low_pct = 20;                  // 0: off
bool s_low = false;                   // in low power mode now
int  health_every(void) { return s_low ? 60 : s_health_every; }
static time_t s_secs_end = 0;         // a Glance under a minute: when its seconds stop
bool secs_shown(void) { return !s_low && strchr(s_layout, 'T') && (s_secs_active || secs_mode() == SECS_ALWAYS); }          // the small Main Clock has none
// QUIET while Do-Not-Disturb is on, else NORMAL.
int compute_pzone(void) {
    if (TT_DEV_PZONE == 2) return PZ_QUIET;   // dev: force DND for screenshots
    if (quiet_time_is_active()) return PZ_QUIET;
    return PZ_NORMAL;
}
// Low power mode: below the set battery level and not charging.
static bool low_power(void) {
    if (!s_low_pct) return false;
    BatteryChargeState b = battery_state_service_peek();
    return !b.is_charging && !b.is_plugged && b.charge_percent < s_low_pct;
}
int s_phone_pz = -1;          // the power zone the phone was last told (DND or low power: quiet)
// Set the tick rate (second only while showing seconds, else minute), HR visibility,
// shake/touch sensors (off in QUIET), and the phone sync rate. Idempotent — only acts on
// real changes, so it's safe to call every tick.
void reconfigure(void) {
    int z = compute_pzone();
    bool dnd = (z == PZ_QUIET);
    bool changed = false;
    bool low = low_power();
    if (low != s_low) {
        s_low = low; changed = true;
        if (low) { hr_live_set(false); s_secs_active = false; s_secs_stopping = false; s_secs_zeros = 0;
                   s_scroll_deadline = 0; }   // a scroll under way ends with its pass
        health_timer_set();
    }
    bool want_secs = (!dnd && secs_shown());

    int want_tick = want_secs ? 1 : 0;
    if (want_tick != s_applied_tick) {
        tick_timer_service_unsubscribe();
        tick_timer_service_subscribe(want_secs ? SECOND_UNIT : MINUTE_UNIT, tick_handler);
        s_applied_tick = want_tick;
        changed = true;
    }
    // A shake only matters with Glance on and something for it to bring.
    bool brings = secs_mode() == SECS_GLANCE ||
        (s_opts & (OPT_G_NO_SCROLL | OPT_G_NO_BATT | OPT_G_NO_HR)) != (OPT_G_NO_SCROLL | OPT_G_NO_BATT | OPT_G_NO_HR);
    bool want_sensors = !dnd && !(s_opts & OPT_NO_GLANCE) && brings;
    if (want_sensors != s_applied_sensors) {
        if (want_sensors) {
            accel_tap_service_subscribe(tap_handler);
            if (touch_service_is_enabled()) touch_service_subscribe(touch_handler, NULL);
        } else {
            accel_tap_service_unsubscribe();
            touch_service_unsubscribe();
        }
        s_applied_sensors = want_sensors;
        changed = true;
    }
    s_show_hr = !dnd;
    if (dnd) {
        hr_live_set(false);            // never leave 1s sampling on in DND
        // Cancel the countdown outright rather than just hiding it. s_secs_active is
        // only ever cleared by the SECOND tick, which DND has just switched off — so
        // leaving it set strands the window: when DND lifts (possibly hours later) the
        // second tick comes back, the counter resumes mid-flight and buzzes at the next
        // :00. A glance is a thing you asked for now; it does not survive the night.
        s_secs_active = false; s_secs_stopping = false; s_secs_zeros = 0;
    }
    if (z != s_pzone) { s_pzone = z; changed = true; }
    int pz = s_low ? PZ_QUIET : z;
    if (pz != s_phone_pz) {                    // the phone's sync rate: quiet in DND and low power
        DictionaryIterator *it;
        if (app_message_outbox_begin(&it) == APP_MSG_OK) {
            dict_write_uint8(it, MESSAGE_KEY_POWER_ZONE, (uint8_t)pz);
            if (s_tzname[0]) dict_write_cstring(it, MESSAGE_KEY_WATCH_TZ, s_tzname);
            if (app_message_outbox_send() == APP_MSG_OK) s_phone_pz = pz;   // else told on the next check
        }
    }
    if (changed) {
        if (s_time_layer) layer_mark_dirty(s_time_layer);
        if (s_small_layer) layer_mark_dirty(s_small_layer);
        rows_dirty();
    }
}
// Glance (wrist shake): start the seconds window — show seconds and count to
// the last :00. No-op in DND.
void wake_seconds(void) {
    if (secs_mode() != SECS_GLANCE) return;       // off, or always on anyway
    if (!strchr(s_layout, 'T')) return;          // the small Main Clock shows no seconds
    if (compute_pzone() == PZ_QUIET) return;   // no seconds, and so no buzzes, in DND
    // A re-trigger while the window is already counting must NOT restart it. Resetting
    // the count here meant a knock every few seconds (walking, driving) kept the window
    // alive indefinitely — it would never reach its last :00, never stop, and buzz at
    // every minute boundary in between. Ignoring the re-trigger bounds the whole thing:
    // however many stray shakes arrive, the window still ends on its last :00.
    if (s_secs_active) return;
    s_secs_zeros = 0; s_secs_stopping = false;
    s_secs_active = true; s_secs_end = time(NULL) + s_glance_s;
    reconfigure();                // switch to the second tick
    update_time(false);           // refresh :SS so the first value shown is current
}
// Re-subscribing the tick service from INSIDE its own handler mutates a subscription
// while it is dispatching. Defer it to the next event-loop turn instead.
static bool s_reconf_pending = false;
static void reconfigure_deferred(void *data) { s_reconf_pending = false; reconfigure(); }
void reconfigure_soon(void) {
    if (s_reconf_pending) return;
    s_reconf_pending = true;
    app_timer_register(0, reconfigure_deferred, NULL);
}
static void tick_vibe(int n) {   // 1 buzz, or 2 at the last :00 of the window
    if (quiet_time_is_active() || n < 1 || (s_opts & OPT_NO_TICK_BUZZ)) return;
    if (n > 2) n = 2;
    static uint32_t seg[3];   // ON,(OFF,ON)* — outlives this call
    uint32_t k = 0;
    for (int i = 0; i < n; i++) {
        if (i) seg[k++] = TT_TICK_VIBE_GAP;
        seg[k++] = TT_TICK_VIBE_MS;
    }
    VibePattern pat = { .durations = seg, .num_segments = k };
    vibes_enqueue_custom_pattern(pat);
}
// The watch's battery figures ("With seconds" in the Pebble app's store) come from a flag the
// firmware sets when a face subscribes to the second tick, and clears every hour. Subscribing
// once would count only the first hour, so while seconds run the subscription is renewed about
// every 10 minutes: subscribing again only sets the flag (the firmware ignores a repeat
// registration), from a timer rather than inside the tick handler. Counted in ticks, not by the
// clock, so a clock set back does not hold it off.
static int s_secs_ticks = 0;          // second ticks since the last renewal
static void renew_secs(void *data) {
    if (s_applied_tick == 1) tick_timer_service_subscribe(SECOND_UNIT, tick_handler);   // seconds may have stopped meanwhile
}
static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
    bool secs = (s_applied_tick == 1);              // showing seconds this tick?
    // mid-minute only: the renewal's own immediate tick then never lands on a :00 the Glance counts
    if (!secs) s_secs_ticks = 0;
    else if (++s_secs_ticks >= 600 && tick_time->tm_sec >= 15 && tick_time->tm_sec <= 45) {
        s_secs_ticks = 0; app_timer_register(0, renew_secs, NULL);
    }
    update_time(!secs || tick_time->tm_sec == 0);   // per-second: only the time redraws
    if (s_show_hr && (!secs || tick_time->tm_sec == 0)) update_hr();   // HR ~once/min
    if ((!secs || tick_time->tm_sec == 0) && health_every() != 10) update_health_from(false); // once a minute, redrawn only on a change (no-op when none shown)
    bool was_active = s_secs_active, was_stopping = s_secs_stopping;

    if (secs && s_secs_active) {                    // count down to the last :00
        if (s_glance_s < 60) {                      // a short Glance: its seconds end with it, no buzz
            if (time(NULL) >= s_secs_end) s_secs_active = false;
        } else if (s_secs_stopping) {               // last :00 shown -> stop now
            s_secs_active = false; s_secs_stopping = false;
        } else if (tick_time->tm_sec == 0) {
            bool last = ++s_secs_zeros >= s_glance_s / 60 + 1;
            tick_vibe(last ? 2 : 1);                // 1 buzz, 2 at the last :00
            if (last)
                s_secs_stopping = true;             // show this :00, blank on the next tick
        }
    }
    // DND on/off and the seconds tick switch: checked each minute and when the seconds stop
    if (!secs || tick_time->tm_sec == 0 || s_secs_active != was_active || s_secs_stopping != was_stopping ||
        compute_pzone() != s_pzone) reconfigure_soon();
}
