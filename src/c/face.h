// Shared by the watchface modules: keys, options, items, layout, and what one module
// uses from another. Each module keeps the rest of its own state static.
#pragma once
#include <pebble.h>
#include "icons.h"
#include "dev.h"

#if TT_FIXTURE   // the golden screenshot build: a still clock, made-up readings (fixture.c)
time_t fixture_time(time_t *t);
uint16_t fixture_time_ms(time_t *t, uint16_t *ms);
void fixture_apply(void);
void fixture_health(void);
#define time(t) fixture_time(t)
#define time_ms(t, ms) fixture_time_ms(t, ms)
#endif

// 1-4, 9-11, 18-20: retired per-city keys (PRG/TYO/CHI), never reuse
#define PK_CUR_S     5
#define PK_CUR_E     6
#define PK_TEMP      7
#define PK_COND      8
#define PK_CUR_T     12
#define PK_NXT_S     13
#define PK_NXT_E     14
#define PK_NXT_T     15
#define PK_TMR_S     16
#define PK_TMR_T     17
// 21-29 held the two fixed zone rows and the main label before time rows (deleted on load).
#define PK_BADGE_I   30
#define PK_BADGE_T   31
#define PK_LAYOUT    32
#define PK_OPTS      33
// OPTIONS from pkjs (one int, 0 = the original face). pkjs resolves the phone's units
// and locale; "clock from the watch" is resolved here with clock_is_24h_style().
#define OPT_CLOCK_MASK   0x003   // 0 the watch's own setting, 1 24 h, 2 12 h
#define OPT_FAHRENHEIT   0x004   // temperatures arrive in °F (pkjs asks Open-Meteo for them)
#define OPT_MONTH_FIRST  0x008   // MM/DD instead of DD/MM
#define OPT_SECS_MASK    0x030   // seconds: 0 during a Glance, 1 off, 2 always
#define OPT_SECS_SHIFT   4
#define OPT_DND_ICON     0x040   // the Main Clock shows DND as its icon, not the letters
#define OPT_NO_GLANCE    0x40000 // Glance off: a wrist shake does nothing (accel sensor unsubscribed)
#define OPT_NO_TICK_BUZZ 0x080   // Glance: no 1/2 buzz at :00 in the seconds window
#define OPT_NO_CAL_BUZZ  0x100   // no 15-minute / start buzz for meetings
#define OPT_CITY_AMPM    0x200   // 12 h: zone rows show AM/PM instead of day/night + temperature
#define OPT_CENTER       0x400   // big time centred (only in 12 h, or 24 h without seconds)
#define OPT_BATT_NUMBER  0x800   // battery as a number instead of the icon
#define OPT_NO_LEAD_ZERO 0x1000  // no leading zero on a one-digit hour (09:05 -> 9:05)
#define OPT_G_NO_SCROLL  0x2000  // Glance: the long calendar title does not scroll
#define OPT_G_NO_BATT    0x4000  // Glance: no battery level
#define OPT_G_NO_HR      0x8000  // Glance: no live heart rate
// 0x30000 is free (the Glance length before GLANCE_LEN)
#define OPT_HAPPY_HERE   0x80000  // the weather row: a happy face for a clear day (not the sun)
#define OPT_HAPPY_ITEMS  0x100000 // the weather slot items: the same
#define OPT_COLON_ACC    0x200000 // every time's colon in the accent
#define OPT_COLON_BLINK  0x400000 // every time's colon blinks while the seconds show
// Items show their icon; these switch one kind to its letters instead.
#define OPT_HR_LABEL     0x800000 // heart rate: HR
#define OPT_ST_LABEL     0x1000000 // steps: ST
#define OPT_RN_LABEL     0x2000000 // rain chance: RN
#define OPT_SUN_LABEL    0x4000000 // sunrise / sunset: SR / SS
#define OPT_NOTIF_NO_N   0x8000000 // notifications row: no count (the app and title swap colours)
#define OPT_ST_NO_BT     0x10000000 // status icons: not Bluetooth lost
#define OPT_ST_NO_DND    0x20000000 // status icons: not Do Not Disturb
#define OPT_ST_NO_CHG    0x40000000 // status icons: not charging
#define OPT_CLOCK_ST     0x80000000u // Bluetooth lost and charging icons beside the large time while no seconds show
#define SECS_GLANCE 0
#define SECS_OFF 1
#define SECS_ALWAYS 2
// Colour theme (COLORS bytes from pkjs, see src/pkjs/colors.js): background, text colour,
// accent, and how the accent changes. The phone only ever sends readable combinations.
#define PK_COLORS    34
#define PK_ROWS      35
#define PK_ZROWS     36   // time rows + Main Clock (ZROWS bytes)
#define PK_WROWS     37   // place-weather rows (WROWS bytes)
#define PK_WXI       38   // local weather icon
#define PK_WXX       39   // local day: sunrise, sunset, high, low, rain chance (WX_EXTRA bytes)
#define PK_AQI       40   // local air quality index
#define PK_SZONES    41   // compact time zones (SZONES bytes)
#define PK_CD_AT     42   // countdown target (epoch s)
#define PK_CD_LBL    43   // countdown label
#define PK_SGOAL     44   // steps goal (0: a typical day)
#define PK_TEXT      45   // the text complication's text
#define PK_HR_PERIOD 46   // heart rate sample period outside a Glance (s, 0: the system's)
#define PK_CLOCK_IT  50   // the item beside the small Main Clock
#define PK_RAIN_AT   51   // the rain warning: the start of the hour it is for (epoch s, 0 none)
#define PK_RAIN_ID   52   // the last rain warning that buzzed
#define PK_GLANCE_S  53   // Glance length (s)
#define PK_HEALTH_EVERY 54 // health items refresh: 0 auto (as the watch reports), 10 or 60 s
#define PK_LOW_PCT   55   // low power mode below this battery level (%), 0 off
#define PK_WX_AT     48   // when the weather here last came (epoch s)
#define PK_PL_AT     49   // when the places' weather last came (epoch s)
#define PK_MEET_LEAD 47   // the meeting warning: seconds before it starts (0: none)
#define ACC_FIXED    0
#define ACC_HOURLY   1   // a new accent from the readable list every hour, never twice in a row
#define ACC_DAYTIME  2   // dawn 5-9, day 9-17, evening 17-21, night 21-5
#define ACC_TEMP     3   // from the local outside temperature (keeps the last without data)
#define ACC_NONE     4   // no accent: everything in the text colour
#define ACC_ALL_TEXT 0x80   // with a mode: all text in the accent too
#define ACC_CUSTOM   0x40   // colours the user picked: only checked to differ from the background
#define ACC_FLAGS    (ACC_ALL_TEXT | ACC_CUSTOM)
#define MAX_ACC      40
typedef struct {
    uint8_t bg, fg, acc, mode, n;
    uint8_t list[MAX_ACC], day[4], temp[6];
} Theme;
// Power model (battery): the watch runs on a MINUTE tick almost always (seconds slot
// empty). A Glance (wrist shake) switches to a SECOND tick + shows :SS, counting until the last
// :00 then stopping (so it always ends on a minute boundary). QUIET = Do-Not-Disturb:
// minute tick, "DND" in the slot, HR + sensors off. TT_DEV_PZONE=2 forces DND for shots.
#define PZ_NORMAL 0
#define PZ_QUIET  2
// Battery on the info row: the battery icon (fill in 7 steps, full at 95%+), or with the
// OPT_BATT_NUMBER setting the number + "%". Either turns to the accent at 30% and below.

#define NO_TEMP (-1000)   // sentinel: temperature not known yet
#define SZ_TIME  48
#define SZ_24    24
#define SZ_WX    19
#define SZ_BADGE 14
#define CT_GAP   30   // gap between the title and its wrap-around copy while scrolling
// All non-time sections are a uniform 28px tall (header included).
// Complication grid: 8 slots between 1 px lines, inside the frame (top edge y=2, bottom
// edge y=225). That is 223 rows for 8 slots of 28 (line + 27 inside), one too few, so one
// slot gives up a pixel: Big Time when present (54 px inside, as always), otherwise the
// first slot (26 px). Each slot holds one complication, named by one letter in the layout:
//   T Main Clock, large (2 adjacent slots)  M Main Clock, small  L weather here
//   Z time row (up to 7)  W place weather (up to 4)  K next meeting
//   H slot row (1-3 items, up to 3 rows; the day, badge and date are slot items)
//   E empty. Exactly one Main Clock (T or M).
//   Older layouts: 1 and 2 (the two city rows) are read as Z; D (the day-and-date row)
//   becomes a slot row with the day, badge and date (a 4th slot row empties).
// Round: 8 rows centred on the circle, or (the extra row, a 9-letter layout) 9: the top and bottom
// ones the short pieces of the circle above and below 7 full rows.
// Pebble 2 Duo (144 x 168, black and white): 6 rows at the same pitch, without the time rows by default.
#if defined(PBL_PLATFORM_FLINT)
#define SLOTS      6
#define BASE_SLOTS 6
#define LAYOUT_DEFAULT "HTTLKH"
#else
#define SLOTS      PBL_IF_ROUND_ELSE(9, 8)   // the most there can be (buffers)
#define BASE_SLOTS 8                         // a face without the round's extra row
#define LAYOUT_DEFAULT PBL_IF_ROUND_ELSE("HTTLZZKHH", "HTTLZZKH")   // round: the extra row, the battery in it
#endif
#define SLOT_PITCH 28
// Only the Time 2 has a heart rate sensor (not the Round 2 or the Pebble 2 Duo).
#if defined(PBL_PLATFORM_EMERY)
#define HAS_HR 1
#else
#define HAS_HR 0
#endif
#define MAX_Z 7      // time rows
#define MAX_W 4      // place-weather rows
// Slot rows ('H' in the layout, up to MAX_ROWS): each has a left, middle and right
// position, any of them empty (0) but not all, from ROWS (pkjs).
#define MAX_ROWS 7   // every row can be a slot row (8 rows, at least one for the Main Clock)
enum { IT_HR = 1, IT_STEPS, IT_DIST, IT_KCAL, IT_SLEEP, IT_BATT, IT_STATUS,
       IT_ACTIVE, IT_HR_AVG, IT_HR_RANGE, IT_DEEP, IT_STEPS_TYP, IT_DAY, IT_BADGE, IT_DATE,
       IT_DAY_LONG, IT_MONTH, IT_MONTH_LONG, IT_DAY_NUM, IT_WEEK, IT_YEAR, IT_FULL_DATE, IT_ISO_DATE,
       IT_WX_ICON, IT_WX_COND, IT_WX_TEMP,
       IT_SUN, IT_RAIN, IT_HILO, IT_AQI, IT_ZONE1, IT_ZONE2, IT_COUNTDOWN, IT_STEPS_GOAL, IT_STEPS_LEFT,
       // compact forms of full-width complications: time rows 3-6 (1 and 2 above), place
       // weather (an index into the WROWS rows), the next meeting's time
       IT_ZONE3, IT_ZONE4, IT_ZONE5, IT_ZONE6, IT_PLACE1, IT_PLACE2, IT_PLACE3, IT_PLACE4, IT_MEETING,
       IT_WX_HERE,   // weather here's compact form: icon and temperature
       IT_NOTIF, IT_TEXT,   // the phone's notifications (bell + count), the text complication
       IT_MAX = IT_TEXT };
#define MAX_SZ 6   // compact time zones (SZONES)
// Weather older than this shows as "--", never as if it were current.
#define WX_MAX_AGE (3 * 3600)
// Texts a Glance scrolls when they do not fit: the text row, the weather labels, the notification's
// title and the badge (the meeting's title has its own carousel). Their width
// and room are measured when they are drawn (0: not on the face).
enum { MQ_TEXT, MQ_HERE, MQ_NOTIF, MQ_BADGE, MQ_PLACE, MQ_N = MQ_PLACE + MAX_W };
// w, room, off: this draw; mt, mf, tw, cx: the measured text, kept until it changes (a scroll
// redraws ~30 times a second, and every measurement is a full text layout pass)
#define MQ_COLONS 8
typedef struct { int w, room, off; bool done; char mt[64]; GFont mf; int tw; int8_t ncx; int16_t cx[MQ_COLONS]; } Marquee;
// Time rows ('Z') and place-weather rows ('W'), from the phone (ZROWS / WROWS bytes); the
// k-th Z or W in the layout shows row k. A time row: code, the hash of its time zone's name
// (for the swap), UTC offset (s), temperature, icon. The Main Clock: local, home (local, and
// a time row in the watch's own zone swaps 1:1 with home), or a fixed offset.
#define OFF_UNKNOWN (-0x7fffffff)          // offset not known yet: the row shows --:--
#define MAIN_FIXED 2
typedef struct { char code[4]; uint32_t tzh; int32_t off; int16_t temp; uint8_t icon; } ZRow;
typedef struct { char code[4]; uint8_t icon; int16_t temp; char cond[13]; } WRow;
#define ZROW_LEN 14
#define WROW_LEN 18

// ---- text.c ----------------------------------------------------------------
extern Theme s_theme;
int text_w(GFont f, const char *s);
extern int s_fm_n;
void fm_register(GFont f);
int digit_h(GFont f);
int digit_w(GFont f);
int colon_w(GFont f);
int digit_slash_w(GFont f);
int vy(GFont f, int fsz, int lb_h);
void draw_vcn(GContext *ctx, GRect lb, const char *s, GFont f, int fsz, GColor col, int x, int wd, GTextAlignment a);
int draw_vc(GContext *ctx, GRect lb, const char *s, GFont f, int fsz, GColor col, int x, int wd, GTextAlignment a);
bool readable(GColor a, GColor b);
GColor on_color(GColor c);
void theme_refresh(void);
bool theme_parse(const uint8_t *b, int len, Theme *out);
int temp_w(int temp);
void draw_temp_col(GContext *ctx, GRect lb, int temp, GColor acc, GColor fg);
void draw_temp(GContext *ctx, GRect lb, int temp);
int mono_w(const char *str, int dw, int sw, int gap);
extern bool s_colon_off;
GColor colon_col(void);
int draw_hm(GContext *ctx, GRect lb, const char *hm, GFont f, int fsz, GColor col, GColor other, int x);
void draw_mono(GContext *ctx, const char *str, GFont font, int x, int y, int h, int dw, int sw, int gap, GColor digit_col, GColor sep_col);

// ---- draw.c ----------------------------------------------------------------
extern GColor s_bg;
extern GColor s_fg;
extern GColor s_acc;
extern int s_wx_day;
extern int s_rain;
extern int32_t s_rain_until;
extern int s_rain_at;
extern int s_cal_edge;
extern Marquee s_mq[MQ_N];
extern GFont s_font_wx;
extern int s_temp_val;
extern int s_pzone;
extern int s_opts;
extern char s_ampm[3];
extern char s_cond_buf[12];
extern char s_time_buf[6];
extern char s_secs_buf[4];
extern uint8_t s_main_mode;
extern int32_t s_main_off;
extern uint32_t s_tzh;
extern int s_cur_s;
extern int s_cur_e;
extern char s_cur_t[40];
extern int s_tmr_s;
extern char s_tmr_t[40];
void frame_update_proc(Layer *layer, GContext *ctx);
void edge_update_proc(Layer *layer, GContext *ctx);   // round only: the cut along the circle, on top
#if TT_DEV_STATE == 10
extern const char *s_dev_icon;
#endif
void time_update_proc(Layer *layer, GContext *ctx);
const char *wx_icon(uint8_t i, int hour24);
const char *wx_here_icon(int happy_opt);
void mq_draw(GContext *ctx, GRect lb, int k, const char *s, GFont f, GColor col, int x, int room);
extern bool s_wx_day_text;
void wx_update_proc(Layer *layer, GContext *ctx);
void w0_proc(Layer *l, GContext *c);
void w1_proc(Layer *l, GContext *c);
void w2_proc(Layer *l, GContext *c);
void w3_proc(Layer *l, GContext *c);
void z0_proc(Layer *l, GContext *c);
void z1_proc(Layer *l, GContext *c);
void z2_proc(Layer *l, GContext *c);
void z3_proc(Layer *l, GContext *c);
void z4_proc(Layer *l, GContext *c);
void z5_proc(Layer *l, GContext *c);
void z6_proc(Layer *l, GContext *c);
void zw_dirty(void);
struct tm *main_tm(time_t now);
void small_update_proc(Layer *layer, GContext *ctx);
void hm_text(char *out, int sz, int h, int m, bool pad);
void cal_update_proc(Layer *layer, GContext *ctx);

// ---- glance.c --------------------------------------------------------------
extern int s_wx_at;
extern int s_pl_at;
extern Layer *s_cal_layer;
extern int s_hr_period;
extern int s_notif_n;
extern char s_notif_app[16];
extern char s_notif_t[40];
extern char s_text[32];
extern bool s_hr_live;
extern bool s_glance;
extern AppTimer *s_glance_timer;
extern AppTimer *s_hr_live_timer;
extern int s_glance_s;
extern char s_badge_txt[52];
extern int s_wx_icon_i;
extern int s_nxt_s;
extern int s_nxt_e;
extern char s_nxt_t[40];
extern int s_ct_areaw;
extern int s_ct_textw;
extern bool s_scrolling;
extern int s_ct_scroll_px;
extern AppTimer *s_scroll_timer;
extern int s_scroll_repeats;
extern uint64_t s_scroll_deadline;
uint64_t now_ms(void);
void start_title_scroll_n(int repeats);
void stop_mq_scroll(void);
extern AppTimer *s_pulse_timer;
void hr_live_set(bool on);
void glance_end(void *data);
void tap_handler(AccelAxisType axis, int32_t direction);
void touch_handler(const TouchEvent *event, void *context);
#if TT_DEV_STATE > 0
void dev_cycle_tick(void *data);
void dev_scroll_tick(void *data);
#endif
void dev_inject_cal(void);

// ---- slots.c ---------------------------------------------------------------
extern int s_steps;
extern int s_dist_m;
extern int s_kcal;
extern int s_sleep_s;
extern int s_active_s;
extern int s_deep_s;
extern int s_hr_avg;
extern int s_hr_min;
extern int s_hr_max;
extern int s_steps_typ;
extern bool s_dist_imperial;
extern int s_steps_day_typ;
extern int32_t s_wsun[4];
extern int s_aqi;
extern char s_sz_code[MAX_SZ][4];
extern int32_t s_sz_off[MAX_SZ];
extern int s_cd_at;
extern char s_cd_lbl[4];
extern int s_steps_goal;
extern GFont s_font_text24;
extern GFont s_font_badge;
extern int s_battery_level;
extern int s_hr_bpm;
extern char s_badge_icon[8];
extern char s_date_buf[8];
extern char s_dow_buf[8];
extern char s_dayl_buf[12];
extern char s_mon_buf[8];
extern char s_monl_buf[12];
extern char s_dnum_buf[4];
extern char s_week_buf[4];
extern char s_year_buf[6];
extern char s_fdate_buf[20];
extern char s_iso_buf[12];
int put(GContext *ctx, GRect lb, const char *t, GColor col, int x);
int badge_draw(GContext *ctx, GRect lb, int x, int w);
int local_day(time_t t);
int item_draw(GContext *ctx, GRect lb, int id, int x);
int item_draw_f(GContext *ctx, GRect lb, int id, int x, int form);
int item_forms(int id);
int item_wmax(int id, int form);
void fit_dirty(void);   // something that sets an item's widest content changed: refit the rows
void row_draw(Layer *layer, GContext *ctx, int r);
void notif_update_proc(Layer *layer, GContext *ctx);
void text_update_proc(Layer *layer, GContext *ctx);
void row0_proc(Layer *l, GContext *c);
void row1_proc(Layer *l, GContext *c);
void row2_proc(Layer *l, GContext *c);
void row3_proc(Layer *l, GContext *c);

// ---- data.c ----------------------------------------------------------------
extern Layer *s_time_layer;
extern int s_meet_lead;
extern AppTimer *s_health_timer;
extern char s_tzname[TIMEZONE_NAME_LENGTH];
extern AppTimer *s_colon_timer;
void row4_proc(Layer *l, GContext *c);
void row5_proc(Layer *l, GContext *c);
void row6_proc(Layer *l, GContext *c);
extern int s_vibed_pre;
void vibe_baseline(void);
extern bool s_tz_unsent;
void wx_stamp(uint32_t key, int *at);
void update_time(bool full);
void update_health_from(bool force);
void update_health(void);
void health_timer_set(void);
void hello_phone(void *data);
void update_hr(void);
void health_handler(HealthEventType event, void *context);
void battery_callback(BatteryChargeState state);
void connection_callback(bool connected);

// ---- power.c ---------------------------------------------------------------
extern bool s_show_hr;
extern bool s_secs_active;
extern int s_secs_zeros;
extern bool s_secs_stopping;
int secs_mode(void);
extern int s_health_every;
extern int s_low_pct;
extern bool s_low;
int health_every(void);
bool secs_shown(void);
int compute_pzone(void);
extern int s_phone_pz;
void reconfigure(void);
void wake_seconds(void);
void reconfigure_soon(void);

// ---- messages.c ------------------------------------------------------------
extern int s_whi[2];
extern int s_wlo[2];
extern int s_rain_id;
extern ZRow s_z[MAX_Z];
extern int s_nz;
extern ZRow s_home;
extern bool s_has_home;
extern WRow s_w[MAX_W];
extern int s_nw;
void outbox_failed_callback(DictionaryIterator *iter, AppMessageResult reason, void *context);
void inbox_received_callback(DictionaryIterator *iter, void *context);
bool rows_parse(const uint8_t *b, int len);
bool wxx_parse(const uint8_t *b, int len);
bool szones_parse(const uint8_t *b, int len);
bool zrows_parse(const uint8_t *b, int len);
bool wrows_parse(const uint8_t *b, int len);

// ---- layout.c --------------------------------------------------------------
extern char s_layout[SLOTS + 1];
int zone_k(int id);
extern uint8_t s_rows[MAX_ROWS][3];
extern Layer *s_small_layer;
extern int s_clock_item;
void rows_dirty(void);
void rows_dirty_if(bool (*has)(int id));
bool is_hr_item(int id);
int line_y(int i);
extern int s_slots;
extern uint8_t s_row_short[MAX_ROWS];   // round: 1 the 9 rows' caps (always centred), 2 the first or last of 8 (a lone item centred)
// The box a row's content sits in, between the frame's sides: x and width as the Time 2's full
// width (0, 200) with its frame lines at x + 2 and x + w - 3. Round: the circle's width at the
// row's narrower edge, so content keeps clear of the outline.
void row_box(int y0, int y1, int *x, int *w);
#ifdef PBL_ROUND
#define RND_C (PBL_DISPLAY_WIDTH / 2)        // the circle's centre (x and y)
#define RND_R (PBL_DISPLAY_WIDTH / 2 - 2)    // the outline, 2 px in from the edge as on the Time 2
int rnd_half(int y);
#define CAP_IN 28                            // a short row's layer: from this far above its inner line
#define CAP_D  121                           // its text's far edge (the letters' tops in the top row), from the centre                         // half the outline's width at y (left x = RND_C - it)
extern int s_cal_l, s_cal_oy, s_cal_y0, s_cal_y1;   // ...and the screen lines above and below it                // the calendar row: its box's left, its layer's top
#endif
extern int s_vis_bottom;
extern int s_cut;
void compute_cut(void);
bool in_layout(char c);
bool item_shown(int id);
extern Layer *s_wx_layer;
extern Layer *s_z_layer[MAX_Z];
extern Layer *s_w_layer[MAX_W];
extern Layer *s_notif_layer;
extern Layer *s_text_layer;
extern GFont s_font_time;
bool layout_ok(const char *l);
void layout_upgrade(char *l);
void apply_layout(void);
void window_load(Window *window);
void window_unload(Window *window);

// ---- main.c ----------------------------------------------------------------
extern Window *s_window;
