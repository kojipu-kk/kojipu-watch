/**
 * Kojipu Watch — Pebble Time 2 (emery) watchface  ·  v2.0.9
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
 */

#include <pebble.h>
#include "icons.h"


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
static Theme s_theme = { GColorBlackARGB8, GColorWhiteARGB8, GColorRedARGB8, ACC_FIXED, 0, {0}, {0}, {0} };
static GColor s_bg = { GColorBlackARGB8 }, s_fg = { GColorWhiteARGB8 }, s_acc = { GColorRedARGB8 };

// Dev screenshot harness: 0 = real data. tools/dev-screens.sh seds this 1..6 to force
// each calendar state, builds, and screenshots. tools/release.sh forces it back to 0.
#define TT_DEV_STATE 0
// 7 and 8: the store builds (tools/store-assets.sh), made-up data that the phone does not overwrite
#define TT_STORE (TT_DEV_STATE == 7 || TT_DEV_STATE == 8)

// Power model (battery): the watch runs on a MINUTE tick almost always (seconds slot
// empty). A Glance (wrist shake) switches to a SECOND tick + shows :SS, counting until the last
// :00 then stopping (so it always ends on a minute boundary). QUIET = Do-Not-Disturb:
// minute tick, "DND" in the slot, HR + sensors off. TT_DEV_PZONE=2 forces DND for shots.
#define PZ_NORMAL 0
#define PZ_QUIET  2
#define TT_DEV_PZONE 0
// Dev: the watch's time zone name for the swap ("" = the real one). The emulator reports
// "UTC+9" where a phone sets "Asia/Tokyo". tools/release.sh forces it back to "".
#define TT_DEV_TZ ""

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
#define SLOTS      8
#define SLOT_PITCH 28
#define LAYOUT_DEFAULT "HTTLZZKH"
#define MAX_Z 7      // time rows
#define MAX_W 4      // place-weather rows
static char s_layout[SLOTS + 1] = LAYOUT_DEFAULT;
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
// A compact time zone's index (0-5), or -1.
static int zone_k(int id) { return id == IT_ZONE1 ? 0 : id == IT_ZONE2 ? 1 : id >= IT_ZONE3 && id <= IT_ZONE6 ? 2 + id - IT_ZONE3 : -1; }
static uint8_t s_rows[MAX_ROWS][3] = { { IT_DAY, IT_BADGE, IT_DATE }, { IT_HR, IT_STATUS, IT_BATT }, { IT_STEPS, 0, IT_DIST } };
static Layer *s_row_layer[MAX_ROWS];
static int s_steps = -1, s_dist_m = -1, s_kcal = -1, s_sleep_s = -1;   // -1: not known
static int s_active_s = -1, s_deep_s = -1, s_hr_avg = -1, s_hr_min = -1, s_hr_max = -1, s_steps_typ = -1;
static bool s_dist_imperial = false;
static int s_steps_day_typ = -1;          // steps on a typical whole day (the goal when none is set)
// Where the phone is, for the day: sunrise, sunset and tomorrow's sunrise (minutes after
// local midnight, -1 unknown), today's high and low, the highest rain chance in the next
// 3 hours (-1 unknown), air quality (-1 unknown). From WX_EXTRA and AQI.
// From WX_EXTRA: sunrise and sunset for two days (epoch s, 0 unknown); high and low for two
// local days (day 0 is s_wx_day), so today's are the ones whose day is the watch's date;
// the rain chance until s_rain_until (epoch s).
static int32_t s_wsun[4] = { 0, 0, 0, 0 };   // sunrise 0, sunset 0, sunrise 1, sunset 1
static int s_wx_day = -1, s_whi[2] = { -1000, -1000 }, s_wlo[2] = { -1000, -1000 };
static int s_rain = -1;
static int32_t s_rain_until = 0;
static int s_aqi = -1;
// The phone's rain warning for the weather row: the start of the hour it is for (0 none), and the
// last warning that buzzed (each buzzes once).
static int s_rain_at = 0, s_rain_id = 0;
// Weather older than this shows as "--", never as if it were current.
#define WX_MAX_AGE (3 * 3600)
static int s_wx_at = 0, s_pl_at = 0;   // when the weather here / the places' weather last came
// Compact time zones (one slot each): code and UTC offset (s), from SZONES.
static char s_sz_code[MAX_SZ][4];
static int32_t s_sz_off[MAX_SZ] = { -0x7fffffff, -0x7fffffff, -0x7fffffff, -0x7fffffff, -0x7fffffff, -0x7fffffff };
static int s_cd_at = 0;                    // countdown target (epoch s), 0 none
static char s_cd_lbl[4] = "";
static int s_steps_goal = 0;               // 0: a typical day
static Layer *s_small_layer;
static int s_clock_item = 0;   // the item to the right of the small Main Clock (0 none)
static void rows_dirty(void) {
    for (int i = 0; i < MAX_ROWS; i++) if (s_row_layer[i]) layer_mark_dirty(s_row_layer[i]);
    if (s_small_layer && s_clock_item) layer_mark_dirty(s_small_layer);
}
// Only the visible rows (and the item beside the small clock) holding an item `has` picks.
static void rows_dirty_if(bool (*has)(int id)) {
    for (int k = 0; k < MAX_ROWS; k++) {
        if (!s_row_layer[k] || layer_get_hidden(s_row_layer[k])) continue;
        for (int j = 0; j < 3; j++) if (s_rows[k][j] && has(s_rows[k][j])) { layer_mark_dirty(s_row_layer[k]); break; }
    }
    if (s_small_layer && s_clock_item && has(s_clock_item)) layer_mark_dirty(s_small_layer);
}
static bool is_hr_item(int id) { return id == IT_HR; }
static int s_line[SLOTS + 1];            // y of each slot's top line; s_line[SLOTS] = bottom edge
static int line_y(int i) { return s_line[i]; }
static void compute_lines(void) {
    const char *t = strchr(s_layout, 'T');
    int shrink = t ? (int)(t - s_layout) + 1 : 0;   // second half of Big Time, else slot 0
    int y = 2;
    for (int i = 0; i < SLOTS; i++) { s_line[i] = y; y += SLOT_PITCH - (i == shrink ? 1 : 0); }
    s_line[SLOTS] = y;                               // 225
}
// Quick View: the timeline peek covers the bottom of the screen. The rows it would cut are
// hidden and the frame closes above it: s_cut is how many slots still show (all: SLOTS).
static int s_vis_bottom = 10000;   // the visible area's bottom (the screen's when nothing covers it)
static int s_cut = SLOTS;
static void compute_cut(void) {
    int c = SLOTS;
    while (c > 0 && s_line[c] > s_vis_bottom) c--;   // a row stays when its inside fits (its bottom line may sit at the edge)
    if (c > 0 && c < SLOTS && s_layout[c - 1] == 'T' && s_layout[c] == 'T') c--;   // never half the large time
    s_cut = c;
}
static bool layout_ok(const char *l);
static bool rows_parse(const uint8_t *b, int len);
static bool wxx_parse(const uint8_t *b, int len);
static int local_day(time_t t);
static bool szones_parse(const uint8_t *b, int len);
static bool zrows_parse(const uint8_t *b, int len);
static bool wrows_parse(const uint8_t *b, int len);
static void persist_store(uint32_t key, const uint8_t *data, int len);
static void zrows_save(void);
static void wrows_save(void);
static void apply_layout(void);
static bool in_layout(char c) { return strchr(s_layout, c) != NULL; }
// Is this item on a slot row of the face? The k-th 'H' in the layout shows row k.
static bool item_shown(int id) {
    int k = 0;
    if (id == s_clock_item && in_layout('M')) return true;
    for (int i = 0; i < SLOTS && k < MAX_ROWS; i++) {
        if (s_layout[i] != 'H') continue;
        for (int j = 0; j < 3; j++) if (s_rows[k][j] == id) return true;
        k++;
    }
    return false;
}
static int s_cal_edge = 0;               // calendar slot touches the frame: 1 top, 2 bottom

// ============================================================================
// STATE
// ============================================================================

static Window *s_window;
static Layer *s_frame_layer;
static Layer *s_time_layer;
static Layer *s_wx_layer;
static Layer *s_z_layer[MAX_Z], *s_w_layer[MAX_W];
static Layer *s_cal_layer;
static Layer *s_notif_layer, *s_text_layer;   // the notifications row (N), the text row (X)
// The phone's notifications (Android): how many are in its shade (-1: not known), the newest
// one's app and title. Not kept over a restart: the phone sends them again.
static int s_meet_lead = 15 * 60;   // the meeting warning (buzz and highlight), seconds before it starts; 0 none
static int s_hr_period = 0;   // heart rate sample period outside a Glance (s; 0: the system's, about 10 min)
static int s_notif_n = -1;
static char s_notif_app[16] = "", s_notif_t[40] = "";
static char s_text[32] = "";   // the text complication's text
// Texts a Glance scrolls when they do not fit: the text row, the weather labels, the notification's
// title and the badge (the meeting's title has its own carousel). Their width
// and room are measured when they are drawn (0: not on the face).
enum { MQ_TEXT, MQ_HERE, MQ_NOTIF, MQ_BADGE, MQ_PLACE, MQ_N = MQ_PLACE + MAX_W };
// w, room, off: this draw; mt, mf, tw, cx: the measured text, kept until it changes (a scroll
// redraws ~30 times a second, and every measurement is a full text layout pass)
#define MQ_COLONS 8
static struct { int w, room, off; bool done; char mt[64]; GFont mf; int tw; int8_t ncx; int16_t cx[MQ_COLONS]; } s_mq[MQ_N];
static AppTimer *s_mq_timer = NULL;
static uint64_t s_mq_started = 0;

static GFont s_font_time;
static GFont s_font_text24;
static GFont s_font_wx;
static GFont s_font_badge;

static int s_battery_level = 100;
static int s_hr_bpm = 0;
static int s_temp_val = NO_TEMP;
static int  s_pzone = -1;             // current power zone; -1 = not yet applied
static int  s_applied_tick = -1;      // configured tick: -1 none, 0 minute, 1 second
static bool s_applied_sensors = false;// shake/touch currently subscribed?
static bool s_show_hr = true;         // hidden in QUIET
// Live HR during a glance. The default cadence is deliberately lazy and the filtered
// metric is documented as "at most 15 minutes old", so a glance asks for 1s sampling
// and reads the RAW metric — the most recent sample rather than a smoothed average.
static bool s_hr_live = false;             // MEASURE: HR sensor sampling every second
static bool s_glance = false;              // GLANCE: the minutes after a wrist shake
static AppTimer *s_glance_timer = NULL;
static AppTimer *s_hr_live_timer = NULL;   // auto-revert to the lazy cadence
// Seconds-on-demand: a Glance (wrist shake) shows seconds, counting until the Nth :00 then
// stopping. Glance length + 1 crossings: a one-minute Glance gives a 1-2 min window, enough
// to catch a clean minute boundary twice while keeping the per-second tick short.
static bool s_secs_active = false;
static int  s_secs_zeros = 0;         // :00 crossings seen since the shake
static bool s_secs_stopping = false;  // last :00 shown — blank on the next tick
static int  s_opts = OPT_COLON_ACC;   // OPTIONS bits (above); until the phone sends them, the default colon
static int  secs_mode(void) { int m = (s_opts & OPT_SECS_MASK) >> OPT_SECS_SHIFT; return m > SECS_ALWAYS ? SECS_GLANCE : m; }
static int  s_glance_s = 60;          // Glance length: 15, 30, 60, 120 or 180 s
static int  s_health_every = 0;       // health items refresh: 0 auto, 10 or 60 s
// LOW POWER: below s_low_pct battery (not charging) the face slows down like quiet mode but
// keeps the Glance: no seconds, no live heart rate, each long text scrolls once, health once a
// minute, and the phone updates as at night.
static int  s_low_pct = 20;           // 0: off
static bool s_low = false;            // in low power mode now
static int  health_every(void) { return s_low ? 60 : s_health_every; }
static AppTimer *s_health_timer = NULL;  // the 10 s health read
static time_t s_secs_end = 0;         // a Glance under a minute: when its seconds stop
static bool is_12h(void) {
    int c = s_opts & OPT_CLOCK_MASK;
    return c == 2 || (c == 0 && !clock_is_24h_style());
}
static bool secs_shown(void) { return !s_low && strchr(s_layout, 'T') && (s_secs_active || secs_mode() == SECS_ALWAYS); }   // the small Main Clock has none
static char s_ampm[3] = "AM";
static char s_badge_icon[8] = "", s_badge_txt[52] = "";   // text: up to 50 (it scrolls)  // badge, from pkjs config (none by default)
#define BD_MARGIN 1                       // clear space either side of the badge, past the 4 px item gap
static char s_cond_buf[12] = "";
static char s_time_buf[6] = "00:00";
static char s_secs_buf[4] = ":00";
static char s_date_buf[8] = "00/00";
static char s_dow_buf[8] = "---";
// More date items (upper case, the watch's language): weekday and month in full and short,
// day of the month, ISO week, year, the full date (its order from the date setting), ISO date.
static char s_dayl_buf[12] = "", s_mon_buf[8] = "", s_monl_buf[12] = "", s_dnum_buf[4] = "";
static char s_week_buf[4] = "", s_year_buf[6] = "", s_fdate_buf[20] = "", s_iso_buf[12] = "";
// Time rows ('Z') and place-weather rows ('W'), from the phone (ZROWS / WROWS bytes); the
// k-th Z or W in the layout shows row k. A time row: code, the hash of its time zone's name
// (for the swap), UTC offset (s), temperature, icon. The Main Clock: local, home (local, and
// a time row in the watch's own zone swaps 1:1 with home), or a fixed offset.
#define OFF_UNKNOWN (-0x7fffffff)          // offset not known yet: the row shows --:--
#define MAIN_LOCAL 0
#define MAIN_HOME  1
#define MAIN_FIXED 2
typedef struct { char code[4]; uint32_t tzh; int32_t off; int16_t temp; uint8_t icon; } ZRow;
typedef struct { char code[4]; uint8_t icon; int16_t temp; char cond[13]; } WRow;
static ZRow s_z[MAX_Z] = { { "TYO", 0, 32400, NO_TEMP, 255 }, { "NYC", 0, -18000, NO_TEMP, 255 } };
static int s_nz = 2;
static ZRow s_home;
static bool s_has_home = false;
static uint8_t s_main_mode = MAIN_LOCAL;
static int32_t s_main_off = 0;
static WRow s_w[MAX_W];
static int s_nw = 0;
static int s_wx_icon_i = 0;                // (as stored)
static uint32_t s_tzh = 0;                 // hash of the watch's own time zone name (0: not set)
static char s_tzname[TIMEZONE_NAME_LENGTH];
// Calendar: current (ongoing), next (upcoming timed), tmr (all-day advert).
// Epochs are UTC unix seconds; rendered in local time via localtime().
static int  s_cur_s = 0, s_cur_e = 0;  static char s_cur_t[40] = "";
static int  s_nxt_s = 0, s_nxt_e = 0;  static char s_nxt_t[40] = "";
static int  s_tmr_s = 0;               static char s_tmr_t[40] = "";

// Calendar title rendered in its own clipped sub-layer: the layer bounds hard-cut
// the text (no ellipsis, no wrap) and a Glance scrolls the text's x smoothly.
static char   s_ct_text[40] = "";          // title text shown in the sub-layer
static int    s_ct_areaw = 0;               // visible width of the title area (px)
static int    s_ct_textw = 0;               // full pixel width of the text
static bool   s_scrolling = false;
static int    s_ct_scroll_px = 0;           // current scroll offset — shifts text left
static AppTimer *s_scroll_timer = NULL;

// ============================================================================
// TEXT HELPERS
// ============================================================================

// Measure in a very wide box so long titles report their TRUE width. A narrow box
// clamps the result, which makes the overflow-hidden draw box too small and trips
// Fill's ellipsis. Short strings (time, labels) are unaffected.
static int text_w(GFont f, const char *s) {
    return graphics_text_layout_get_content_size(
        s, f, GRect(0, 0, 2000, 90), GTextOverflowModeFill, GTextAlignmentLeft).w;
}
static int text_h(GFont f, const char *s) {
    return graphics_text_layout_get_content_size(
        s, f, GRect(0, 0, 2000, 90), GTextOverflowModeFill, GTextAlignmentLeft).h;
}

// Per-font metric cache. graphics_text_layout_get_content_size() is a full text
// layout pass, and the digit height + digit/colon/slash cell widths are needed by
// EVERY draw — once a second while the seconds window is up. They never change for
// a loaded font, so measure each font once at load and read them back from here.
typedef struct { GFont f; int dh, dw, cw, sw; } FontMetrics;
static FontMetrics s_fm[4];
static int s_fm_n = 0;

static void fm_register(GFont f) {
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
static int digit_h(GFont f)       { const FontMetrics *m = fm(f); return m ? m->dh : text_h(f, "8"); }
static int digit_w(GFont f)       { const FontMetrics *m = fm(f); return m ? m->dw : text_w(f, "8"); }
static int colon_w(GFont f)       { const FontMetrics *m = fm(f); return m ? m->cw : text_w(f, ":"); }
static int digit_slash_w(GFont f) { const FontMetrics *m = fm(f); return m ? m->sw : text_w(f, "/"); }

// The one shared vertical-centering rule. Returns the y to draw text at so it's
// centered in a layer of height `lb_h`, correcting LECO's top leading.
static int vy(GFont f, int fsz, int lb_h) {
    return (lb_h - digit_h(f)) / 2 - fsz / 8;
}

// Draw one vertically-centered text segment.
static void draw_vcn(GContext *ctx, GRect lb, const char *s, GFont f, int fsz,
                     GColor col, int x, int wd, GTextAlignment a) {
    graphics_context_set_text_color(ctx, col);
    // Fill -> hard cut at the edge, no ellipsis (shows as many chars as fit).
    graphics_draw_text(ctx, s, f, GRect(x, vy(f, fsz, lb.size.h), wd, digit_h(f)),
                       GTextOverflowModeFill, a, NULL);
}
// The same, returning its width: a second text layout pass, so only where the width is used.
static int draw_vc(GContext *ctx, GRect lb, const char *s, GFont f, int fsz,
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
static bool readable(GColor a, GColor b) {          // contrast ratio >= 3:1 (what the phone offers)
    int x = lum(a), y = lum(b);
    int hi = x > y ? x : y, lo = x > y ? y : x;
    return hi + 500 >= 3 * (lo + 500);
}
// readable(), plus the pairs the phone offers as exceptions (colors.js EXCEPTIONS: none now).
static bool readable_pair(GColor c, GColor bg) { return readable(c, bg); }
// Text on a fill of colour c: the theme's text or background colour, whichever reads better.
static GColor on_color(GColor c) {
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
static void theme_refresh(void) {
    GColor bg = { s_theme.bg }, fg = { s_theme.fg }, acc = { accent_now() };
    if (s_theme.mode & ACC_ALL_TEXT) fg = acc;   // all text in the accent (readable at 3:1)
    if (gcolor_equal(bg, s_bg) && gcolor_equal(fg, s_fg) && gcolor_equal(acc, s_acc)) return;
    s_bg = bg; s_fg = fg; s_acc = acc;
    if (s_window) {
        window_set_background_color(s_window, s_bg);
        layer_mark_dirty(window_get_root_layer(s_window));
    }
}

// COLORS bytes: [1, bg, fg, acc, mode, n, list[n], day[4], temp[6]]; false if malformed.
static bool theme_parse(const uint8_t *b, int len, Theme *out) {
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

static int temp_w(int temp) {   // width of "NN°C" as draw_temp draws it (0 without data)
    if (temp <= NO_TEMP) return 0;
    char nd[16];
    snprintf(nd, sizeof(nd), "%d°", temp);
    return text_w(s_font_wx, nd) + text_w(s_font_wx, (s_opts & OPT_FAHRENHEIT) ? "F" : "C");
}

// Right-aligned "NN°C" at the layer's right edge: NN° red, C white.
static void draw_temp_col(GContext *ctx, GRect lb, int temp, GColor acc, GColor fg) {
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
static void draw_temp(GContext *ctx, GRect lb, int temp) { draw_temp_col(ctx, lb, temp, s_acc, s_fg); }


static int mono_w(const char *str, int dw, int sw, int gap) {
    int w = 0, n = 0;
    for (const char *p = str; *p; p++) { w += (*p == ':' || *p == '/') ? sw : dw; n++; }
    return w + (n > 1 ? (n - 1) * gap : 0);
}

static bool secs_shown(void);
// The colon of every time on the face: the text colour or the accent; while the seconds show
// and blinking is on, gone on odd seconds.
static bool s_colon_off = false;   // blinking: the second half of each second
static AppTimer *s_colon_timer = NULL;
static GColor colon_col(void) {
    if ((s_opts & OPT_COLON_BLINK) && secs_shown() && s_pzone != PZ_QUIET && s_colon_off) return s_bg;
    return (s_opts & OPT_COLON_ACC) ? s_acc : s_fg;
}
// A meeting's "HH:MM": with the accent colon on, its colon takes the other colour (the time
// itself is in the accent); it never blinks.
static int draw_hm(GContext *ctx, GRect lb, const char *hm, GFont f, int fsz, GColor col, GColor other, int x) {
    const char *c = strchr(hm, ':');
    if (!(s_opts & OPT_COLON_ACC) || !c || c - hm > 2) return draw_vc(ctx, lb, hm, f, fsz, col, x, text_w(f, hm) + 6, GTextAlignmentLeft);
    char hh[4]; memcpy(hh, hm, c - hm); hh[c - hm] = 0;
    int w = draw_vc(ctx, lb, hh, f, fsz, col, x, text_w(f, hh) + 6, GTextAlignmentLeft);
    w += draw_vc(ctx, lb, ":", f, fsz, other, x + w, text_w(f, ":") + 6, GTextAlignmentLeft);
    return w + draw_vc(ctx, lb, c + 1, f, fsz, col, x + w, text_w(f, c + 1) + 6, GTextAlignmentLeft);
}
static void draw_mono(GContext *ctx, const char *str, GFont font, int x, int y, int h,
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

// ============================================================================
// FRAME
// ============================================================================

// A row's whole inside filled (rows 1..h-1: row 0 is its top line). In the first or last slot
// (edge 1, 2) the touching corners are rounded to stay inside the frame.
static void row_fill(GContext *ctx, int y, int w, int h, int edge, GColor c) {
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

static void frame_update_proc(Layer *layer, GContext *ctx) {
    GRect b = layer_get_bounds(layer);
    graphics_context_set_stroke_color(ctx, s_fg);
    graphics_context_set_stroke_width(ctx, 1);
    if (s_cut <= 0) return;   // Quick View covers it all
    for (int i = 0; i < s_cut; i++)   // filled here: the weather row's own layer is narrower
        if (s_layout[i] == 'L' && rain_warns()) row_fill(ctx, line_y(i), b.size.w, line_y(i + 1) - line_y(i), i == 0 ? 1 : i == s_cut - 1 ? 2 : 0, s_fg);
    int bot = line_y(s_cut) < s_vis_bottom - 1 ? line_y(s_cut) : s_vis_bottom - 1;   // closes above Quick View, on screen
    graphics_draw_round_rect(ctx, GRect(2, line_y(0), b.size.w - 4, bot - line_y(0) + 1), 8);
    for (int i = 1; i < s_cut; i++) {
        if (s_layout[i - 1] == 'T' && s_layout[i] == 'T') continue;   // inside the big time
        graphics_draw_line(ctx, GPoint(2, line_y(i)), GPoint(b.size.w - 3, line_y(i)));
    }
}

// ============================================================================
// ROW DRAW PROCS (all use the shared centering)
// ============================================================================

#if TT_DEV_STATE == 10
static const char *s_dev_icon;
#endif
static void time_update_proc(Layer *layer, GContext *ctx) {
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
static const char *wx_icon(uint8_t i, int hour24) {
    if (i == 255) return hour24 < 0 ? NULL : (hour24 >= 6 && hour24 < 18) ? ICON_SUN : ICON_MOON;
    if (i == 10) return ICON_FACE_HAPPY_SMALL;
    if (i == 11) return ICON_ICY_RAIN;
    return i < ARRAY_LENGTH(WX_ICONS) ? WX_ICONS[i] : NULL;
}
// The weather here (row or slot items): its icon, the sun swapped for the happy face when asked.
static const char *wx_here_icon(int happy_opt) {
    uint8_t i = (uint8_t)s_wx_icon_i;
    return (i == 1 && (s_opts & happy_opt)) ? ICON_FACE_HAPPY_SMALL : wx_icon(i, -1);
}

static int put(GContext *ctx, GRect lb, const char *t, GColor col, int x);   // below
// Text in `room` px from x, cut at the room's edge and scrolled by a Glance when it is longer.
// Draw it before its neighbours: the cut is background painted over what reaches past the room
// (a layer's own left edge is no use: the firmware draws a letter it cuts 32 px too far left).
static void mq_draw(GContext *ctx, GRect lb, int k, const char *s, GFont f, GColor col, int x, int room) {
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
    if (x > 0) graphics_fill_rect(ctx, GRect(0, y, x, 20), 0, GCornerNone);
    if (x + room < lb.size.w) graphics_fill_rect(ctx, GRect(x + room, y, lb.size.w - x - room, 20), 0, GCornerNone);
}
// The temperature always shows whole at the right; the condition takes the room before it.
static void wx_line(GContext *ctx, GRect lb, int k, int x, const char *cond, int temp) {
    int room = lb.size.w - temp_w(temp) - text_w(s_font_wx, " ") - x;
    if (cond[0] && room >= 24) mq_draw(ctx, lb, k, cond, s_font_wx, s_fg, x, room);
    else s_mq[k].w = 0;
    draw_temp(ctx, lb, temp);
}

// The weather row's rain warning, on the text colour like a coming meeting: umbrella, chance,
// when it starts (SOON: this hour), temperature.
static void fmt_hm(char *out, int sz, int epoch);   // below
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
// While a Glance scrolls texts, the day takes the condition's place: "LOW: 14° HIGH: 20°
// RAIN: 30%", what is known of it (the condition when nothing is).
static bool s_wx_day_text = false;
static const char *wx_day_text(void) {
    static char s[64];
    int n = 0, d = s_wx_day < 0 ? -1 : local_day(time(NULL)) - s_wx_day;
    s[0] = 0;
    if (d >= 0 && d <= 1 && s_whi[d] > NO_TEMP && s_wlo[d] > NO_TEMP) n = snprintf(s, sizeof(s), "LOW: %d° HIGH: %d°", s_wlo[d], s_whi[d]);
    if (s_rain >= 0 && time(NULL) < s_rain_until) snprintf(s + n, sizeof(s) - n, "%sRAIN: %d%%", n ? " " : "", s_rain);
    return s[0] ? s : s_cond_buf;
}
static void wx_update_proc(Layer *layer, GContext *ctx) {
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
static void w0_proc(Layer *l, GContext *c) { wrow_draw(l, c, 0); }
static void w1_proc(Layer *l, GContext *c) { wrow_draw(l, c, 1); }
static void w2_proc(Layer *l, GContext *c) { wrow_draw(l, c, 2); }
static void w3_proc(Layer *l, GContext *c) { wrow_draw(l, c, 3); }

static void hm_text(char *out, int sz, int h, int m, bool pad);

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

static struct tm *main_tm(time_t now);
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
            draw_vcn(ctx, lb, ds, f, SZ_24, s_acc, ix + 4, 40, GTextAlignmentLeft);
        }
        return;
    }
    // 12 h with the AM/PM option: AM/PM takes the place of the icon and the temperature.
    if (is_12h() && (s_opts & OPT_CITY_AMPM)) {
        if (hour24 >= 0) draw_vcn(ctx, lb, hour24 >= 12 ? "PM" : "AM", s_font_wx, SZ_WX, s_acc, ix, 40, GTextAlignmentLeft);
        return;
    }
    // A long temperature (100°F, -10°F) would reach the icon: the temperature wins.
    const char *ic = wx_icon(r->icon, hour24);
    int iw = ic ? text_w(f, ic) : 0;
    if (ic && ix + iw + 2 <= lb.size.w - temp_w(r->temp))
        draw_vcn(ctx, lb, ic, f, SZ_24, s_fg, ix, iw + 4, GTextAlignmentLeft);
    draw_temp(ctx, lb, r->temp);
}
static void z0_proc(Layer *l, GContext *c) { zrow_draw(l, c, 0); }
static void z1_proc(Layer *l, GContext *c) { zrow_draw(l, c, 1); }
static void z2_proc(Layer *l, GContext *c) { zrow_draw(l, c, 2); }
static void z3_proc(Layer *l, GContext *c) { zrow_draw(l, c, 3); }
static void z4_proc(Layer *l, GContext *c) { zrow_draw(l, c, 4); }
static void z5_proc(Layer *l, GContext *c) { zrow_draw(l, c, 5); }
static void z6_proc(Layer *l, GContext *c) { zrow_draw(l, c, 6); }
static void zw_dirty(void) {
    for (int i = 0; i < MAX_Z; i++) if (s_z_layer[i]) layer_mark_dirty(s_z_layer[i]);
    for (int i = 0; i < MAX_W; i++) if (s_w_layer[i]) layer_mark_dirty(s_w_layer[i]);
}

// The Main Clock's time: local, or a fixed zone's.
static struct tm *main_tm(time_t now) {
    if (s_main_mode == MAIN_FIXED && s_main_off != OFF_UNKNOWN) { time_t t = now + s_main_off; return gmtime(&t); }   // unknown yet: --:-- (update_time)
    return localtime(&now);
}

// The small Main Clock: one row, HH:MM (+ AM/PM in 12 h, or DND), no city prefix.
static int item_draw(GContext *ctx, GRect lb, int id, int x);   // below
static int badge_draw(GContext *ctx, GRect lb, int x, int w);
static void small_update_proc(Layer *layer, GContext *ctx) {
    GRect lb = layer_get_bounds(layer);
    GFont f = s_font_text24;
    const char *tb = s_time_buf[0] == ' ' ? s_time_buf + 1 : s_time_buf;
    int dw = digit_w(f), cw = colon_w(f), gap = 1;
    int ty = vy(f, SZ_24, lb.size.h), th = digit_h(f);
    bool dicon = s_pzone == PZ_QUIET && (s_opts & OPT_DND_ICON);
    const char *tag = dicon ? ICON_DND : s_pzone == PZ_QUIET ? "DND" : is_12h() ? s_ampm : NULL;   // as on the large one
    GFont tf = dicon ? f : s_font_wx;
    int id = s_clock_item;
    if (id) {   // its item at the right edge, left out when it does not fit (the badge clips); first, as the badge paints beside itself
        int room = lb.size.w - mono_w(tb, dw, cw, gap) - (tag ? 4 + text_w(tf, tag) : 0) - 4, w = item_draw(NULL, lb, id, 0);
        bool glance = s_glance;
        if (id == IT_BATT && w > room) { s_glance = false; w = item_draw(NULL, lb, id, 0); }   // no room for a Glance's level: as at rest
        if (id == IT_BADGE) badge_draw(ctx, lb, lb.size.w - (w < room ? w : room), w < room ? w : room);
        else if (w <= room) item_draw(ctx, lb, id, lb.size.w - w);
        s_glance = glance;
    }
    draw_mono(ctx, tb, f, 0, ty, th, dw, cw, gap, s_fg, colon_col());
    if (tag) draw_vcn(ctx, lb, tag, tf, dicon ? SZ_24 : SZ_WX, s_acc, mono_w(tb, dw, cw, gap) + 4, 44, GTextAlignmentLeft);
}

// "HH:MM" for an hour 0-23 and minute; in 12 h the hour is 1-12. A one-digit hour keeps its
// leading zero (the default, in both clocks); with OPT_NO_LEAD_ZERO the zero becomes a space
// when `pad` (monospace rows keep their columns) and is dropped otherwise.
static void hm_text(char *out, int sz, int h, int m, bool pad) {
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

static void cal_update_proc(Layer *layer, GContext *ctx) {
    GRect lb = layer_get_bounds(layer);
    GFont f = s_font_wx;
    int now = (int)time(NULL);
    const int XI = 8;   // text inset (matches the other rows)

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
        row_fill(ctx, 0, lb.size.w, lb.size.h, s_cal_edge, bg);
    }

    char hm[8];
    if (is_tmr) strcpy(hm, "TMR"); else fmt_hm(hm, sizeof(hm), time_epoch);

    if (time_right) {
        // in-event: title (white) left, end time (black) right-aligned
        int wt = text_w(f, hm);
        int rx = lb.size.w - XI - wt;
        draw_caltitle(ctx, lb, title, ncol, bg, XI, rx - XI - 6);
        draw_hm(ctx, lb, hm, f, SZ_WX, tcol, ncol, rx);
    } else {
        int w = draw_hm(ctx, lb, hm, f, SZ_WX, tcol, ncol, XI);   // its width; drawn again over the title's cut
        int tx = XI + w + text_w(f, " ");
        // Title clips at the fill's right edge (col w-4), not XI inset — otherwise the
        // text vanishes into a gap before the visible (white-fill) edge.
        draw_caltitle(ctx, lb, title, ncol, bg, tx, lb.size.w - tx - 3);
        draw_hm(ctx, lb, hm, f, SZ_WX, tcol, ncol, XI);
    }
}

// One-shot carousel (~30fps, 2px/frame): A) scroll left until the end of the line
// sits on the right edge; B) pause 1s; C) keep scrolling so the line exits left and
// its wrap-around copy slides in to land exactly at the default start, then stop.
#define CT_FPS_MS 33
#define CT_PX     2

static int s_scroll_repeats = 0;   // remaining carousel passes to run back-to-back

static void scroll_phaseC(void *data);
static void scroll_phaseA(void *data);

// During a Glance long texts keep scrolling: a new pass starts only when one more pass (as
// long as the last one took) still ends before the deadline, ~8 s before the Glance ends,
// so a pass is never cut off and the text rests at its start when the Glance is over.
#define GLANCE_SCROLL_MARGIN_MS 8000
static uint64_t s_scroll_deadline = 0;     // ms; 0: one pass only
static uint64_t now_ms(void) { time_t t; uint16_t ms; time_ms(&t, &ms); return (uint64_t)t * 1000 + ms; }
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

static void start_title_scroll_n(int repeats) {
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
static void stop_mq_scroll(void) {
    if (s_mq_timer) { app_timer_cancel(s_mq_timer); s_mq_timer = NULL; }
    memset(s_mq, 0, sizeof(s_mq));   // measured again when drawn
    s_wx_day_text = false;
}

static void wake_seconds(void);   // defined with the power-zone code below
static int  compute_pzone(void);  // ditto
static void update_hr(void);      // ditto

// Sampling every second keeps the optical sensor lit, so it is strictly on request:
// a glance turns it on and it drops back to the lazy cadence exactly TT_HR_LIVE_HOLD_MS
// later. That is the ONLY timer: live HR lasts the Glance length from the shake and is not
// tied to the seconds countdown, which runs its own length. The red "!" beside the bpm is
// what tells you the number is still live. Never left running (DND and exit also stop it).
#define TT_HR_LIVE_PERIOD_S 1

static void hr_live_revert(void *data);

// While the heart rate is live with the heart icon, a redraw each second keeps the pulse going
// (heart-rate readings alone come irregularly).
static AppTimer *s_pulse_timer = NULL;
static void pulse_tick(void *data) {
    s_pulse_timer = NULL;
    if (!s_hr_live || (s_opts & OPT_HR_LABEL)) return;
#if TT_DEV_STATE == 8
    update_hr();
#endif
    rows_dirty_if(is_hr_item);
    s_pulse_timer = app_timer_register(1000 - (int)(time_ms(NULL, NULL) % 1000), pulse_tick, NULL);
}
static void hr_live_set(bool on) {
    if (on && compute_pzone() == PZ_QUIET) return;   // no sensors in DND
    if (on && s_low) return;                         // nor in low power mode
    if (on && battery_state_service_peek().is_charging) return;   // no MEASURE while charging
    if (on && !item_shown(IT_HR)) return;                          // no heart rate on the face, no sensor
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
static void glance_end(void *data) {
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
static void tap_handler(AccelAxisType axis, int32_t direction) { on_activity(); }

// Touch is INERT on a watchface and this handler is never called. PebbleOS's
// applib/touch_service.c returns a NULL service state for a watchface task
// ("Touch is reserved for watchapps; watchfaces must not consume it"), so
// touch_service_subscribe() silently no-ops. Note touch_service_is_enabled() does
// NOT reflect that gate — it reports the global setting and still says true — so it
// cannot be used to detect the block. Left wired to the same trigger so the face
// gains touch for free if Core Devices ever opens it to watchfaces.
static void touch_handler(const TouchEvent *event, void *context) {
    if (event->type == TouchEvent_Touchdown) on_activity();
}

// Dev-only synthetic calendar state, so each row style + the title scroll can be
// exercised. Every state uses a long title so the scroll is testable everywhere.
// TT_DEV_STATE 1..6 = one fixed mode; 9 = auto-cycle through them all (one install,
// no reinstall churn). dev_scroll_tick() auto-runs the marquee without a shake.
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
#if TT_DEV_STATE == 10
// Long texts and missing data: a Glance after 20 s, then (25 s later) old weather, no
// notification permission and DND, then the large clock blinking. The phone's messages are ignored.
static void update_time(bool full);
static void apply_layout(void);
static void reconfigure(void);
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
    strcpy(s_layout, "TTLZNKHE"); s_opts |= OPT_COLON_BLINK | (SECS_ALWAYS << OPT_SECS_SHIFT);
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
    strcpy(s_layout, "MXLWZNKH"); s_clock_item = IT_BATT;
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
static void dev_cycle_tick(void *data) {              // rotate modes (TT_DEV_STATE==9)
    s_dev_cycle = (s_dev_cycle >= 6) ? 1 : s_dev_cycle + 1;
    dev_apply_state(s_dev_cycle);
    app_timer_register(9000, dev_cycle_tick, NULL);
}
static void dev_scroll_tick(void *data) {             // auto-demo the marquee
    start_title_scroll();
    app_timer_register(6000, dev_scroll_tick, NULL);
}
#endif

static void dev_inject_cal(void) {
#if TT_DEV_STATE == 9
    s_dev_cycle = 1; dev_apply_state(1);
#elif TT_DEV_STATE == 10
    dev_long();
#elif TT_DEV_STATE > 0
    dev_apply_state(TT_DEV_STATE);
#endif
}

// ---- slot rows ('H' in the layout) ---------------------------------------------
// A slot row has a left, middle and right position, each empty or holding an item chosen in
// the settings. Widths follow the content: left and right items sit at the edges, a middle
// one is centred in the space between them (pushed left if it would touch the right one).
// put(): draws a run of text at x, or with ctx NULL only measures it.
static int put(GContext *ctx, GRect lb, const char *t, GColor col, int x) {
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
static int badge_draw(GContext *ctx, GRect lb, int x, int w) {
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
static int local_day(time_t t) {
    struct tm *m = localtime(&t);
    int y = m->tm_year + 1900, mo = m->tm_mon + 1, d = m->tm_mday;
    y -= mo <= 2;                                     // days_from_civil (H. Hinnant)
    int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
    int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int item_draw(GContext *ctx, GRect lb, int id, int x) {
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
    case IT_DAY_LONG:  return put(ctx, lb, s_dayl_buf, s_fg, x);
    case IT_MONTH:     return put(ctx, lb, s_mon_buf, s_fg, x);
    case IT_MONTH_LONG: return put(ctx, lb, s_monl_buf, s_fg, x);
    case IT_DAY_NUM:   return put(ctx, lb, s_dnum_buf, s_fg, x);
    case IT_YEAR:      return put(ctx, lb, s_year_buf, s_fg, x);
    case IT_FULL_DATE: return put(ctx, lb, s_fdate_buf, s_fg, x);
    case IT_WEEK: {    // accent W, then the number
        int w = put(ctx, lb, "W", s_acc, x) + 2;
        return w + put(ctx, lb, s_week_buf, s_fg, x + w);
    }
    case IT_ISO_DATE: {   // the dashes in the accent, like the date's slash
        int w = 0;
        char part[6];
        const char *p = s_iso_buf;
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
        if (id == IT_WX_ICON) return w;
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
        const char *ic = wx_icon(r->icon, -1);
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
        int w = (ctx ? draw_vc(ctx, lb, ICON_BELL, s_font_text24, SZ_24, s_acc, x, ICON_SMALL_W + 4, GTextAlignmentLeft)
                     : text_w(s_font_text24, ICON_BELL)) + 4;
        return w + put(ctx, lb, n, s_fg, x + w);
    }
    case IT_TEXT: return s_text[0] ? put(ctx, lb, s_text, s_fg, x) : 0;   // the text complication, compact
    case IT_WX_HERE: {   // weather here's compact form: icon and temperature, nothing until the first reading
        if (s_temp_val <= NO_TEMP) return s_cond_buf[0] ? put(ctx, lb, "--", s_fg, x) : 0;   // too old, or none yet
        const char *ic = wx_here_icon(OPT_HAPPY_ITEMS);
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
        if (!s_cd_lbl[0]) return put(ctx, lb, b, s_fg, x);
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
        bool num = !icon || s_glance || battery_state_service_peek().is_charging;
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

static void row_draw(Layer *layer, GContext *ctx, int r) {
    GRect lb = layer_get_bounds(layer);
    const uint8_t *it = s_rows[r];
    int W = lb.size.w, wd[3], bi = -1;
    for (int j = 0; j < 3; j++) {
        wd[j] = it[j] ? item_draw(NULL, lb, it[j], 0) : 0;
        if (it[j] == IT_BADGE) bi = j;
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
    int xr = W - wr;
    if (it[0] && wl + (wr ? wr + 4 : 0) > W) wr = 0;   // left and right collide: the left one wins
    // The middle one is centred in the space between, and left out when it does not fit.
    int gl = wl ? wl + 4 : 0, gr = wr ? xr - 4 : W;
    if (wm > gr - gl) wm = 0;
    // +1 for the badge: widths are advances, so its ink would sit 1 px left of centre
    int xs[3] = { 0, gl + (gr - gl - wm) / 2 + (bi == 1 ? 1 : 0), xr }, ws[3] = { wl, wm, wr };
    if (bi >= 0 && ws[bi] > 0) badge_draw(ctx, lb, xs[bi], ws[bi]);   // first: it paints the background beside itself
    for (int j = 0; j < 3; j++) if (j != bi && it[j] && ws[j] > 0) item_draw(ctx, lb, it[j], xs[j]);
}
// The notifications row: the bell and the count, then the newest one's app (accent) and title,
// cut at the row's end. Nothing until the phone has said how many there are; "--" when it may
// not read them (-2).
static void notif_update_proc(Layer *layer, GContext *ctx) {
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
static void text_update_proc(Layer *layer, GContext *ctx) {
    s_mq[MQ_TEXT].w = 0;
    if (!s_text[0]) return;
    GRect lb = layer_get_bounds(layer);
    if (text_w(s_font_text24, s_text) <= lb.size.w) put(ctx, lb, s_text, s_fg, 0);
    else mq_draw(ctx, lb, MQ_TEXT, s_text, s_font_wx, s_fg, 0, lb.size.w);
}
#define ROW_PROC(n) static void row##n##_proc(Layer *l, GContext *c) { row_draw(l, c, n); }
ROW_PROC(0) ROW_PROC(1) ROW_PROC(2) ROW_PROC(3) ROW_PROC(4) ROW_PROC(5) ROW_PROC(6)

// ============================================================================
// DATA UPDATES
// ============================================================================

// Vibration: one short pulse at the 15-min warning, one double pulse at event
// start. s_vibed_* remember the next-event start already buzzed so each fires once.
static int s_vibed_pre = 0, s_vibed_start = 0;

// When the next event is set/changed, mark thresholds already in the past as done,
// so we only buzz on a genuine forward crossing (no retroactive buzz on launch/fetch).
static void vibe_baseline(void) {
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
static bool s_tz_unsent = false;           // the phone has not got the current name yet: retried each minute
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
static void wx_stamp(uint32_t key, int *at) {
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

static void update_time(bool full) {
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

// The health items other than live heart rate, read only while one of them is on the face.
#if defined(PBL_HEALTH)
// Average, lowest or highest heart rate since `start`, -1 when Health cannot say. PebbleOS
// answers these only for a start at most 2 hours back, so the items cover the last 2 hours.
static int hr_since(time_t start, time_t now, HealthAggregation a) {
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
static void update_health_from(bool force) {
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
    s_dist_imperial = health_service_get_measurement_system_for_display(HealthMetricWalkedDistanceMeters)
                      == MeasurementSystemImperial;
    int now_v[] = { s_steps, s_dist_m, s_kcal, s_sleep_s, s_deep_s, s_active_s, s_hr_avg, s_hr_min, s_hr_max,
                    s_steps_typ, s_steps_day_typ, s_dist_imperial };
    if (!force && memcmp(was, now_v, sizeof(was)) == 0) return;   // nothing new: no redraw
#endif
    rows_dirty();
}
static void update_health(void) { update_health_from(true); }

// Health every 10 s: read the items, and redraw only when one has changed.
static void health_poll(void *data) {
    s_health_timer = NULL;
    if (health_every() != 10 || !health_shown()) return;
    update_health_from(false);
    s_health_timer = app_timer_register(10000, health_poll, NULL);
}
static void health_timer_set(void) {   // after any settings message (the setting, rows, layout) and at start
    bool want = health_every() == 10 && health_shown();
    if (want && s_health_timer) return;   // already running: keep its pace
    if (s_health_timer) { app_timer_cancel(s_health_timer); s_health_timer = NULL; }
    if (want) s_health_timer = app_timer_register(10000, health_poll, NULL);
}

// At start: tell the phone, which may have kept running and skips what it thinks the watch
// already has (notifications are not kept over a restart). Retried while the outbox is busy.
static void hello_phone(void *data) {
    int tries = (int)(intptr_t)data;
    DictionaryIterator *it;
    if (app_message_outbox_begin(&it) == APP_MSG_OK) {
        dict_write_uint8(it, MESSAGE_KEY_REQUEST_WEATHER, 1);
        if (app_message_outbox_send() == APP_MSG_OK) return;
    }
    if (tries < 3) app_timer_register(3000, hello_phone, (void *)(intptr_t)(tries + 1));
}

static int s_hr_drawn = -2;   // the bpm the face last drew (-2: none yet)
static void update_hr(void) {
    if (!item_shown(IT_HR)) return;   // nothing to show it in
#if defined(PBL_HEALTH)
    // While live, prefer the RAW metric: the filtered one is documented as "at most
    // 15 minutes old", which is useless for a number meant to move as you watch it.
    HealthValue v = 0;
    if (s_hr_live) v = health_service_peek_current_value(HealthMetricHeartRateRawBPM);
    if (v <= 0)    v = health_service_peek_current_value(HealthMetricHeartRateBPM);
    s_hr_bpm = (int)v;
#endif
#if TT_DEV_STATE == 8
    s_hr_bpm = 68 + (int)(time(NULL) / 2 % 4);   // the store GIF: the emulator has no reading in time
#endif
    if (s_hr_bpm != s_hr_drawn) { s_hr_drawn = s_hr_bpm; rows_dirty_if(is_hr_item); }
}

// Every new reading repaints the row — that is what makes the number live.
static void health_handler(HealthEventType event, void *context) {
#if defined(PBL_HEALTH)
    if (event == HealthEventHeartRateUpdate) update_hr();
    else if (event == HealthEventSignificantUpdate) update_health();   // a new day, or history changed
    else if ((event == HealthEventMovementUpdate || event == HealthEventSleepUpdate) && !health_every())
        update_health_from(false);   // auto: as the watch reports (10 s and a minute keep their own pace)
#endif
}

static void reconfigure_soon(void);
static void battery_callback(BatteryChargeState state) {
    s_battery_level = state.charge_percent;
    reconfigure_soon();   // low power mode follows the level and the charger
    if (state.is_charging && s_hr_live) hr_live_set(false);   // plugged in: stop MEASURE
    rows_dirty();
    if (s_time_layer) layer_mark_dirty(s_time_layer);   // its charging icon
}
static void connection_callback(bool connected) {   // the Bluetooth icon
    rows_dirty();
    if (s_time_layer) layer_mark_dirty(s_time_layer);
}

// ============================================================================
// TICKS / APPMESSAGE
// ============================================================================

static void tick_handler(struct tm *tick_time, TimeUnits units_changed);

// QUIET while Do-Not-Disturb is on, else NORMAL.
static int compute_pzone(void) {
    if (TT_DEV_PZONE == 2) return PZ_QUIET;   // dev: force DND for screenshots
    if (quiet_time_is_active()) return PZ_QUIET;
    return PZ_NORMAL;
}

// Set the tick rate (second only while showing seconds, else minute), HR visibility,
// shake/touch sensors (off in QUIET), and the phone sync rate. Idempotent — only acts on
// real changes, so it's safe to call every tick.
static bool low_power(void) {
    if (!s_low_pct) return false;
    BatteryChargeState b = battery_state_service_peek();
    return !b.is_charging && !b.is_plugged && b.charge_percent < s_low_pct;
}
static int s_phone_pz = -1;   // the power zone the phone was last told (DND or low power: quiet)
static void reconfigure(void) {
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
static void wake_seconds(void) {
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
static void reconfigure_soon(void) {
    if (s_reconf_pending) return;
    s_reconf_pending = true;
    app_timer_register(0, reconfigure_deferred, NULL);
}

// Mark the exact instant of :00 while the seconds window is up — the moment you press
// the crown on the analog watch. The COUNT says which crossing it is: 1 buzz on the
// first, 2 on the second, so the glance doubles as a short timer you can follow
// without looking, and the two-buzz means no more are coming.
// Deliberately lighter than vibes_short_pulse(), which is a notification and feels
// like one. Silent in Quiet Time, like every other buzz on this face.
#define TT_TICK_VIBE_MS   60    // one pulse
#define TT_TICK_VIBE_GAP  140   // gap between pulses, wide enough to count them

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

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
    bool secs = (s_applied_tick == 1);              // showing seconds this tick?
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
static void outbox_failed_callback(DictionaryIterator *iter, AppMessageResult reason, void *context) {
    if (dict_find(iter, MESSAGE_KEY_WATCH_TZ)) s_tz_unsent = true;
    if (dict_find(iter, MESSAGE_KEY_POWER_ZONE)) s_phone_pz = -1;   // told again on the next check
}
static void inbox_received_callback(DictionaryIterator *iter, void *context) {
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
        tp->length == SLOTS + 1 && (lv = (const char *)tp->value) && lv[SLOTS] == '\0' && layout_ok(lv) &&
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
            if (!s_hr_live) health_service_set_heart_rate_sample_period(s_hr_period);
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

    if (s_wx_layer) layer_mark_dirty(s_wx_layer);       // main label / weather may have changed
    rows_dirty();                                       // the badge from the config
    update_time(true);  // refresh zones (labels/temps) and re-render
}

// ============================================================================
// WINDOW
// ============================================================================

static Layer *mk_layer(GRect frame, LayerUpdateProc proc, Layer *root) {
    Layer *l = layer_create(frame);
    layer_set_update_proc(l, proc);
    layer_add_child(root, l);
    return l;
}

// A layout is 8 known letters, each complication at most once (E may repeat), with the
// big time on exactly 2 adjacent slots.
// ROWS bytes: row count, then per row its left, middle and right item ids (0 = empty, not
// all three). Applied only when all of it is well formed; rows past the count keep theirs.
static bool rows_parse(const uint8_t *b, int len) {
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
static bool wxx_parse(const uint8_t *b, int len) {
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
static bool szones_parse(const uint8_t *b, int len) {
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
#define ZROW_LEN 14
static void zrow_read(const uint8_t *p, ZRow *r) {
    memcpy(r->code, p, 3); r->code[3] = 0;
    r->tzh = (uint32_t)rd32(p + 3); r->off = rd32(p + 7); r->temp = rd16(p + 11); r->icon = p[13];
}
// ZROWS: [1, main mode, main offset (4), has home, n, home row?, n rows]; a row is code (3),
// zone hash (4), offset (4), temperature (2), icon (1). All or nothing.
static bool zrows_parse(const uint8_t *b, int len) {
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
#define WROW_LEN 18
// WROWS: [n, n rows]; a row is code (3), icon (1), temperature (2), condition (12, zero-padded).
static bool wrows_parse(const uint8_t *b, int len) {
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

static bool layout_ok(const char *l) {
    if (strlen(l) != SLOTS) return false;
    int seen[128] = {0};
    for (int i = 0; i < SLOTS; i++) {
        char c = l[i];
        if (!strchr("TMLZWKHENX", c)) return false;
        seen[(int)c]++;
    }
    for (const char *c = "LKMNX"; *c; c++) if (seen[(int)*c] > 1) return false;
    if (seen['H'] > MAX_ROWS || seen['Z'] > MAX_Z || seen['W'] > MAX_W) return false;
    if (seen['M'] == 1) return seen['T'] == 0;              // one Main Clock: small,
    if (seen['T'] != 2) return false;                        // or big on 2 adjacent slots
    const char *t = strchr(l, 'T');
    return t[1] == 'T';
}
// Layouts from before time rows: the two city rows (1, 2) are time rows.
// The day-and-date row (D) becomes a slot row showing the day, badge and date, at the
// row's place among the slot rows; a slot row past MAX_ROWS becomes empty.
static void layout_upgrade(char *l) {
    int k = 0;
    for (char *p = l; *p; p++) {
        if (*p == '1' || *p == '2') *p = 'Z';
        if (*p == 'D') {
            for (int r = MAX_ROWS - 1; r > k; r--) memcpy(s_rows[r], s_rows[r - 1], 3);
            if (k < MAX_ROWS) { s_rows[k][0] = IT_DAY; s_rows[k][1] = IT_BADGE; s_rows[k][2] = IT_DATE; }
            *p = 'H';
        }
        if (*p == 'H' && ++k > MAX_ROWS) *p = 'E';
    }
}
// The badge's text layer goes with the slot row that shows the badge (or nowhere).
// Put every complication's layers into the slot the layout gives it; hide the rest.
static void apply_layout(void) {
    if (!strchr(s_layout, 'T')) { s_secs_active = false; s_secs_stopping = false; s_secs_zeros = 0; }   // the small clock ends a Glance's seconds
    compute_lines();
    compute_cut();
    stop_mq_scroll();
    Layer *root = window_get_root_layer(s_window);
    int w = layer_get_bounds(root).size.w;
    Layer *all[] = { s_time_layer, s_small_layer, s_wx_layer, s_cal_layer, s_notif_layer, s_text_layer };
    for (unsigned k = 0; k < ARRAY_LENGTH(all); k++) layer_set_hidden(all[k], true);
    for (int k = 0; k < MAX_ROWS; k++) layer_set_hidden(s_row_layer[k], true);
    for (int k = 0; k < MAX_Z; k++) layer_set_hidden(s_z_layer[k], true);
    for (int k = 0; k < MAX_W; k++) layer_set_hidden(s_w_layer[k], true);
    int row = 0, nz = 0, nw = 0;
    for (int i = 0; i < s_cut; i++) {   // rows under Quick View stay hidden
        int y = line_y(i), h = line_y(i + 1) - y;   // a slot's layer: its top line + inside
        switch (s_layout[i]) {
            case 'T':
                if (i > 0 && s_layout[i - 1] == 'T') break;            // second half
                layer_set_frame(s_time_layer, GRect(0, y, w, line_y(i + 2) - y));
                layer_set_hidden(s_time_layer, false);
                break;
            case 'L': layer_set_frame(s_wx_layer, GRect(8, y, w - 16, h)); layer_set_hidden(s_wx_layer, false); break;
            case 'M': layer_set_frame(s_small_layer, GRect(8, y, w - 16, h)); layer_set_hidden(s_small_layer, false); break;
            case 'Z':
                if (nz >= MAX_Z) break;
                layer_set_frame(s_z_layer[nz], GRect(8, y, w - 16, h)); layer_set_hidden(s_z_layer[nz++], false);
                break;
            case 'W':
                if (nw >= MAX_W) break;
                layer_set_frame(s_w_layer[nw], GRect(8, y, w - 16, h)); layer_set_hidden(s_w_layer[nw++], false);
                break;
            case 'K':
                layer_set_frame(s_cal_layer, GRect(0, y, w, h)); layer_set_hidden(s_cal_layer, false);
                s_cal_edge = (i == 0) ? 1 : (i == s_cut - 1) ? 2 : 0;   // the last row shown (Quick View too) rounds its corners
                break;
            case 'N': layer_set_frame(s_notif_layer, GRect(8, y, w - 16, h)); layer_set_hidden(s_notif_layer, false); break;
            case 'X': layer_set_frame(s_text_layer, GRect(8, y, w - 16, h)); layer_set_hidden(s_text_layer, false); break;
            case 'H':
                if (row >= MAX_ROWS) break;
                layer_set_frame(s_row_layer[row], GRect(8, y, w - 16, h));
                layer_set_hidden(s_row_layer[row++], false);
                break;
            default: break;                                            // E: empty
        }
    }
    if (!in_layout('K') && s_scroll_timer) {          // calendar removed: stop its marquee
        app_timer_cancel(s_scroll_timer); s_scroll_timer = NULL;
        s_scrolling = false; s_ct_scroll_px = 0;
    }
    if (!item_shown(IT_HR) && s_hr_live) hr_live_set(false);   // heart rate removed: sensor off
    update_health();
    layer_mark_dirty(s_frame_layer);
}

static void window_load(Window *window) {
    Layer *root = window_get_root_layer(window);
    GRect b = layer_get_bounds(root);
    int w = b.size.w;

    s_font_time   = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_TT_48));
    s_font_text24 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_TT_24));
    s_font_wx     = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_TT_19));
    s_font_badge  = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_TT_14));

    s_fm_n = 0;                      // measure each font once, not once per draw
    fm_register(s_font_time);
    fm_register(s_font_text24);
    fm_register(s_font_wx);
    fm_register(s_font_badge);

    s_frame_layer = mk_layer(b, frame_update_proc, root);
    s_time_layer  = mk_layer(GRect(0, 30, w, 55), time_update_proc, root);
    s_wx_layer    = mk_layer(GRect(8, 85, w - 16, 28), wx_update_proc, root);
    s_small_layer = mk_layer(GRect(8, 30, w - 16, 28), small_update_proc, root);
    LayerUpdateProc zp[MAX_Z] = { z0_proc, z1_proc, z2_proc, z3_proc, z4_proc, z5_proc, z6_proc };
    for (int i = 0; i < MAX_Z; i++) s_z_layer[i] = mk_layer(GRect(8, 113, w - 16, 28), zp[i], root);
    LayerUpdateProc wp[MAX_W] = { w0_proc, w1_proc, w2_proc, w3_proc };
    for (int i = 0; i < MAX_W; i++) s_w_layer[i] = mk_layer(GRect(8, 141, w - 16, 28), wp[i], root);
    s_cal_layer   = mk_layer(GRect(0, 169, w, 28), cal_update_proc, root);
    s_notif_layer = mk_layer(GRect(8, 169, w - 16, 28), notif_update_proc, root);
    s_text_layer  = mk_layer(GRect(8, 169, w - 16, 28), text_update_proc, root);
    LayerUpdateProc row_procs[MAX_ROWS] = { row0_proc, row1_proc, row2_proc, row3_proc, row4_proc, row5_proc, row6_proc };
    for (int i = 0; i < MAX_ROWS; i++) s_row_layer[i] = mk_layer(GRect(8, 197, w - 16, 28), row_procs[i], root);
    apply_layout();                  // move everything into the slots of s_layout

    update_time(true);
    update_hr();
    battery_callback(battery_state_service_peek());
}

static void window_unload(Window *window) {
    layer_destroy(s_frame_layer);
    if (s_colon_timer) { app_timer_cancel(s_colon_timer); s_colon_timer = NULL; }
    if (s_health_timer) { app_timer_cancel(s_health_timer); s_health_timer = NULL; }
    if (s_pulse_timer) { app_timer_cancel(s_pulse_timer); s_pulse_timer = NULL; }
    layer_destroy(s_time_layer);
    layer_destroy(s_wx_layer);
    layer_destroy(s_small_layer); s_small_layer = NULL;
    for (int i = 0; i < MAX_Z; i++) { layer_destroy(s_z_layer[i]); s_z_layer[i] = NULL; }
    for (int i = 0; i < MAX_W; i++) { layer_destroy(s_w_layer[i]); s_w_layer[i] = NULL; }
    layer_destroy(s_cal_layer);
    stop_mq_scroll();
    layer_destroy(s_notif_layer); s_notif_layer = NULL;
    layer_destroy(s_text_layer); s_text_layer = NULL;
    for (int i = 0; i < MAX_ROWS; i++) { layer_destroy(s_row_layer[i]); s_row_layer[i] = NULL; }
    fonts_unload_custom_font(s_font_time);
    fonts_unload_custom_font(s_font_text24);
    fonts_unload_custom_font(s_font_wx);
    fonts_unload_custom_font(s_font_badge);
    s_fm_n = 0;                      // cached handles are dead now
}

// ============================================================================
// LIFECYCLE
// ============================================================================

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
        char l[SLOTS + 1] = "";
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
    if (s_hr_period > 0) health_service_set_heart_rate_sample_period(s_hr_period);
#endif
    if (persist_exists(PK_NXT_S)) s_nxt_s = persist_read_int(PK_NXT_S);
    if (persist_exists(PK_NXT_E)) s_nxt_e = persist_read_int(PK_NXT_E);
    if (persist_exists(PK_NXT_T)) persist_read_string(PK_NXT_T, s_nxt_t, sizeof(s_nxt_t));
    if (persist_exists(PK_TMR_S)) s_tmr_s = persist_read_int(PK_TMR_S);
    if (persist_exists(PK_TMR_T)) persist_read_string(PK_TMR_T, s_tmr_t, sizeof(s_tmr_t));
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
static void init(void) {
    load_persist();
    theme_refresh();   // colours before the first draw
    s_window = window_create();
    window_set_background_color(s_window, s_bg);
    window_set_window_handlers(s_window, (WindowHandlers) {
        .load = window_load, .unload = window_unload });
    window_stack_push(s_window, true);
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
#if TT_DEV_STATE > 0 && !TT_STORE   // store builds: the title moves only in a Glance
    app_timer_register(3000, dev_scroll_tick, NULL);   // auto-demo the title scroll
#endif
}

static void deinit(void) {
    if (s_glance_timer) { app_timer_cancel(s_glance_timer); s_glance_timer = NULL; }
    if (s_scroll_timer) { app_timer_cancel(s_scroll_timer); s_scroll_timer = NULL; }
    if (s_hr_live_timer) { app_timer_cancel(s_hr_live_timer); s_hr_live_timer = NULL; }
#if defined(PBL_HEALTH)
    // Documented: an uncancelled request outlives the app for a while. Always cancel.
    health_service_set_heart_rate_sample_period(0);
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
