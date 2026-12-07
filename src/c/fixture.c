// Kojipu Watch: the fixture build (dev.h TT_FIXTURE 1) for the golden screenshots
// (tools/golden.py). The clock stands still and every reading is made up, so the same face
// draws the same pixels on every run: the phone's weather, time zone offsets and countdown,
// and the watch's own health readings and battery, are all replaced here. Only the face's
// settings (layout, rows, colours, options, texts) come from the phone. Normal builds
// compile none of it.

#include "face.h"

#if TT_FIXTURE
#undef time
#undef time_ms
// 2026-01-15 01:08:30 UTC: 10:08:30 in Tokyo (the capture's zone), winter in the north, so
// no daylight saving change can move a baseline.
#define FIX_EPOCH 1768439310

time_t fixture_time(time_t *t) { if (t) *t = FIX_EPOCH; return FIX_EPOCH; }
uint16_t fixture_time_ms(time_t *t, uint16_t *ms) { if (t) *t = FIX_EPOCH; if (ms) *ms = 0; return 0; }

// Offsets on the fixture's day for the codes the test faces use; any other code keeps what
// the phone sent (tools/golden.py lists such codes, as they can move a baseline).
static const struct { char code[4]; int32_t off; } FIX_OFF[] = {
    { "TYO", 32400 }, { "LON", 0 }, { "NYC", -18000 }, { "SFO", -28800 }, { "LAX", -28800 },
    { "SYD", 39600 }, { "DXB", 14400 }, { "RIO", -10800 }, { "SGP", 28800 }, { "HKG", 28800 },
    { "BER", 3600 }, { "PRG", 3600 }, { "PAR", 3600 }, { "CHI", -21600 }, { "DEL", 19800 },
    { "BKK", 25200 }, { "REK", 0 }, { "MEX", -21600 }, { "CPT", 7200 }, { "CAI", 7200 }, { "UTC", 0 },
};
static bool fix_off(const char *code, int32_t *off) {
    for (unsigned i = 0; i < ARRAY_LENGTH(FIX_OFF); i++)
        if (!strncmp(code, FIX_OFF[i].code, 3)) { *off = FIX_OFF[i].off; return true; }
    return false;
}
static const char *const FIX_COND[] = { "Clear", "Cloudy", "Rain", "Snow" };
static const uint8_t FIX_ICON[] = { 1, 3, 6, 9 };

void fixture_apply(void) {
    int now = FIX_EPOCH;
    // the weather here
    s_wx_at = s_pl_at = now;
    s_temp_val = 18; s_wx_icon_i = 3; strcpy(s_cond_buf, "Cloudy");
    s_wx_day = local_day(now);
    s_whi[0] = 21; s_wlo[0] = 12; s_whi[1] = 19; s_wlo[1] = 11;
    s_wsun[0] = now - 3 * 3600; s_wsun[1] = now + 7 * 3600;          // risen at 07:08, sets 17:08
    s_wsun[2] = now + 21 * 3600; s_wsun[3] = now + 31 * 3600;
    s_rain = 40; s_rain_at = 0; s_rain_until = 0; s_aqi = 42;
    // time rows, compact zones and place weather: fixed offsets and made-up weather by index
    for (int i = 0; i < s_nz; i++) {
        fix_off(s_z[i].code, &s_z[i].off);
        s_z[i].temp = 10 + 3 * i; s_z[i].icon = FIX_ICON[i % 4];
    }
    if (s_has_home) { s_home.off = 32400; s_home.temp = 18; s_home.icon = 3; }
    for (int k = 0; k < MAX_SZ; k++) if (s_sz_code[k][0]) fix_off(s_sz_code[k], &s_sz_off[k]);
    for (int i = 0; i < s_nw; i++) {
        s_w[i].temp = 8 + 4 * i; s_w[i].icon = FIX_ICON[(i + 1) % 4];
        strncpy(s_w[i].cond, FIX_COND[(i + 1) % 4], sizeof(s_w[i].cond) - 1);
    }
    if (s_cd_at) s_cd_at = now + 12 * 86400;   // the countdown: 12 days
    // the phone's notifications
    s_notif_n = 3; strcpy(s_notif_app, "MAIL"); strcpy(s_notif_t, "DINNER AT 8?");
    // the watch's own readings
    s_battery_level = 80;
    fixture_health();
    if (s_cal_layer) layer_mark_dirty(s_cal_layer);
    zw_dirty();
    rows_dirty();
}
void fixture_health(void) {
    s_steps = 6420; s_dist_m = 4870; s_kcal = 312; s_sleep_s = 7 * 3600 + 25 * 60; s_deep_s = 95 * 60;
    s_active_s = 48 * 60; s_hr_avg = 66; s_hr_min = 52; s_hr_max = 118; s_steps_typ = 5200;
    s_steps_day_typ = 8100; s_dist_imperial = false; s_hr_bpm = 68;
}
#endif
