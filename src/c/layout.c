// Kojipu Watch: Layout queries, applying a layout, the window.

#include "face.h"

char s_layout[SLOTS + 1] = LAYOUT_DEFAULT;
// A compact time zone's index (0-5), or -1.
int zone_k(int id) { return id == IT_ZONE1 ? 0 : id == IT_ZONE2 ? 1 : id >= IT_ZONE3 && id <= IT_ZONE6 ? 2 + id - IT_ZONE3 : -1; }
#ifdef PBL_ROUND   // no heart rate sensor; the short top and bottom rows: the day, the battery
uint8_t s_rows[MAX_ROWS][3] = { { IT_DAY, 0, 0 }, { IT_STEPS, IT_STATUS, 0 }, { IT_BATT, 0, 0 } };
#else
uint8_t s_rows[MAX_ROWS][3] = { { IT_DAY, IT_BADGE, IT_DATE }, { IT_HR, IT_STATUS, IT_BATT }, { IT_STEPS, 0, IT_DIST } };
#endif
static Layer *s_row_layer[MAX_ROWS];
Layer *s_small_layer;
int s_clock_item = 0;          // the item to the right of the small Main Clock (0 none)
void rows_dirty(void) {
    for (int i = 0; i < MAX_ROWS; i++) if (s_row_layer[i]) layer_mark_dirty(s_row_layer[i]);
    if (s_small_layer && s_clock_item) layer_mark_dirty(s_small_layer);
}
// Only the visible rows (and the item beside the small clock) holding an item `has` picks.
void rows_dirty_if(bool (*has)(int id)) {
    for (int k = 0; k < MAX_ROWS; k++) {
        if (!s_row_layer[k] || layer_get_hidden(s_row_layer[k])) continue;
        for (int j = 0; j < 3; j++) if (s_rows[k][j] && has(s_rows[k][j])) { layer_mark_dirty(s_row_layer[k]); break; }
    }
    if (s_small_layer && s_clock_item && has(s_clock_item)) layer_mark_dirty(s_small_layer);
}
bool is_hr_item(int id) { return id == IT_HR; }
static int s_line[SLOTS + 1];            // y of each slot's top line; s_line[SLOTS] = bottom edge
int line_y(int i) { return s_line[i]; }
int s_slots = BASE_SLOTS;
uint8_t s_row_short[MAX_ROWS];   // round: 1 always centred (9 rows' caps), 2 when a slot shows nothing
#ifdef PBL_ROUND
static int isqrt(int n) {
    if (n <= 0) return 0;
    int x = n, y = (x + 1) / 2;
    while (y < x) { x = y; y = (x + n / x) / 2; }
    return x;
}
int rnd_half(int y) {
    int d = y < RND_C ? RND_C - y : y - RND_C;
    if (d >= RND_R) return 0;
    int h = isqrt(RND_R * RND_R - d * d);
    return h < RND_R ? h : RND_R - 1;   // the widest row alone would stick out 1 px (a line there did)
}
int s_cal_l = 0, s_cal_oy = 0, s_cal_y0 = 0, s_cal_y1 = 0;
void row_box(int y0, int y1, int *x, int *w) {
    int d0 = y0 < RND_C ? RND_C - y0 : y0 - RND_C, d1 = y1 < RND_C ? RND_C - y1 : y1 - RND_C;
    int d = (d0 > d1 ? d0 : d1) - 3;   // the text never reaches the row's lines
    int h = rnd_half(RND_C + (d > 0 ? d : 0));
    *x = RND_C - h - 2; *w = 2 * h + 4;
}
#else
void row_box(int y0, int y1, int *x, int *w) { (void)y0; (void)y1; *x = 0; *w = PBL_DISPLAY_WIDTH; }
#endif
static void compute_lines(void) {
    const char *t = strchr(s_layout, 'T');
    int shrink = t ? (int)(t - s_layout) + 1 : 0;   // second half of Big Time, else slot 0
    s_slots = (int)strlen(s_layout);
#ifdef PBL_ROUND
    (void)shrink;
    if (s_slots == 9) {   // the circle's top, the 7 full rows centred, the circle's bottom
        s_line[0] = RND_C - RND_R;
        for (int i = 1; i < 9; i++) s_line[i] = RND_C - 7 * SLOT_PITCH / 2 + (i - 1) * SLOT_PITCH;
        s_line[9] = RND_C + RND_R;   // the circle's bottom point, as far below the centre as its top is above
    } else {               // 8 rows centred, the circle's ends left out
        for (int i = 0; i <= 8; i++) s_line[i] = RND_C - 4 * SLOT_PITCH + i * SLOT_PITCH;
    }
#else
    int y = PBL_DISPLAY_HEIGHT - SLOTS * SLOT_PITCH + 1 >= 4 ? 2 : 0;   // the Duo's 6 rows fill its 168 px: no margin
    for (int i = 0; i < SLOTS; i++) { s_line[i] = y; y += SLOT_PITCH - (i == shrink ? 1 : 0); }
    s_line[SLOTS] = y;                               // 225
#endif
}
// Quick View: the timeline peek covers the bottom of the screen. The rows it would cut are
// hidden and the frame closes above it: s_cut is how many slots still show (all: SLOTS).
int s_vis_bottom = 10000;          // the visible area's bottom (the screen's when nothing covers it)
int s_cut = BASE_SLOTS;
void compute_cut(void) {
    int c = s_slots;
    while (c > 0 && s_line[c] > s_vis_bottom) c--;   // a row stays when its inside fits (its bottom line may sit at the edge)
    if (c > 0 && c < s_slots && s_layout[c - 1] == 'T' && s_layout[c] == 'T') c--;   // never half the large time
    s_cut = c;
}
bool in_layout(char c) { return strchr(s_layout, c) != NULL; }
// Is this item on a slot row of the face? The k-th 'H' in the layout shows row k.
bool item_shown(int id) {
    int k = 0;
    if (id == s_clock_item && in_layout('M')) return true;
    for (int i = 0; i < s_slots && k < MAX_ROWS; i++) {
        if (s_layout[i] != 'H') continue;
        for (int j = 0; j < 3; j++) if (s_rows[k][j] == id) return true;
        k++;
    }
    return false;
}
static Layer *s_frame_layer;
#ifdef PBL_ROUND
static Layer *s_edge_layer;   // on top: cuts along the circle what the rows draw past it
#endif
Layer *s_wx_layer;
Layer *s_z_layer[MAX_Z];
Layer *s_w_layer[MAX_W];
Layer *s_notif_layer;
Layer *s_text_layer;          // the notifications row (N), the text row (X)
GFont s_font_time;
static Layer *mk_layer(GRect frame, LayerUpdateProc proc, Layer *root) {
    Layer *l = layer_create(frame);
    layer_set_update_proc(l, proc);
    layer_add_child(root, l);
    return l;
}
bool layout_ok(const char *l) {
    int n = (int)strlen(l);
    if (n != BASE_SLOTS && n != SLOTS) return false;   // round: 9 with the extra row
    int seen[128] = {0};
    for (int i = 0; i < n; i++) {
        char c = l[i];
        if (!strchr("TMLZWKHENX", c)) return false;
        seen[(int)c]++;
    }
    for (const char *c = "LKMNX"; *c; c++) if (seen[(int)*c] > 1) return false;
    if (seen['H'] > MAX_ROWS || seen['Z'] > MAX_Z || seen['W'] > MAX_W) return false;
    if (seen['M'] == 1) return seen['T'] == 0;              // one Main Clock: small,
    if (seen['T'] != 2) return false;                        // or big on 2 adjacent slots
    const char *t = strchr(l, 'T');
    if (PBL_IF_ROUND_ELSE(l[0] == 'T' || l[n - 1] == 'T', false)) return false;   // too wide for the round's top and bottom rows
    return t[1] == 'T';
}
// Layouts from before time rows: the two city rows (1, 2) are time rows.
// The day-and-date row (D) becomes a slot row showing the day, badge and date, at the
// row's place among the slot rows; a slot row past MAX_ROWS becomes empty.
void layout_upgrade(char *l) {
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
void apply_layout(void) {
    if (!strchr(s_layout, 'T')) { s_secs_active = false; s_secs_stopping = false; s_secs_zeros = 0; }   // the small clock ends a Glance's seconds
    compute_lines();
    compute_cut();
    stop_mq_scroll();
    Layer *all[] = { s_time_layer, s_small_layer, s_wx_layer, s_cal_layer, s_notif_layer, s_text_layer };
    for (unsigned k = 0; k < ARRAY_LENGTH(all); k++) layer_set_hidden(all[k], true);
    for (int k = 0; k < MAX_ROWS; k++) { layer_set_hidden(s_row_layer[k], true); s_row_short[k] = 0; }
    for (int k = 0; k < MAX_Z; k++) layer_set_hidden(s_z_layer[k], true);
    for (int k = 0; k < MAX_W; k++) layer_set_hidden(s_w_layer[k], true);
    int row = 0, nz = 0, nw = 0;
    for (int i = 0; i < s_cut; i++) {   // rows under Quick View stay hidden
        int y = line_y(i), h = line_y(i + 1) - y;   // a slot's layer: its top line + inside
        int x, w;
        row_box(y, line_y(s_layout[i] == 'T' ? i + 2 : i + 1), &x, &w);
#ifdef PBL_ROUND
        // The short rows: a full row's height, its text just inside the line it shares with the
        // next row in, where the circle is widest; the room is the circle's at the text's far edge.
        if (s_slots == 9 && (i == 0 || i == 8)) {
            h = SLOT_PITCH;
            y = i == 0 ? line_y(1) - CAP_IN : line_y(8);   // as far from its inner line as any row's text
            int hf = rnd_half(RND_C - CAP_D);
            x = RND_C - hf - 2; w = 2 * hf + 4;
        }
#endif
        switch (s_layout[i]) {
            case 'T':
                if (i > 0 && s_layout[i - 1] == 'T') break;            // second half
                layer_set_frame(s_time_layer, GRect(x, y, w, line_y(i + 2) - y));
                layer_set_hidden(s_time_layer, false);
                break;
            case 'L': layer_set_frame(s_wx_layer, GRect(x + 8, y, w - 16, h)); layer_set_hidden(s_wx_layer, false); break;
            case 'M': layer_set_frame(s_small_layer, GRect(x + 8, y, w - 16, h)); layer_set_hidden(s_small_layer, false); break;
            case 'Z':
                if (nz >= MAX_Z) break;
                layer_set_frame(s_z_layer[nz], GRect(x + 8, y, w - 16, h)); layer_set_hidden(s_z_layer[nz++], false);
                break;
            case 'W':
                if (nw >= MAX_W) break;
                layer_set_frame(s_w_layer[nw], GRect(x + 8, y, w - 16, h)); layer_set_hidden(s_w_layer[nw++], false);
                break;
            case 'K':
#ifdef PBL_ROUND   // the whole width: its fill and its scrolling title reach the outline
                layer_set_frame(s_cal_layer, GRect(0, y, PBL_DISPLAY_WIDTH, h)); s_cal_l = x; s_cal_oy = y; s_cal_y0 = line_y(i); s_cal_y1 = line_y(i + 1);
#else
                layer_set_frame(s_cal_layer, GRect(x, y, w, h));
#endif
                layer_set_hidden(s_cal_layer, false);
                s_cal_edge = (i == 0) ? 1 : (i == s_cut - 1) ? 2 : 0;   // the last row shown (Quick View too) rounds its corners
                break;
            case 'N': layer_set_frame(s_notif_layer, GRect(x + 8, y, w - 16, h)); layer_set_hidden(s_notif_layer, false); break;
            case 'X': layer_set_frame(s_text_layer, GRect(x + 8, y, w - 16, h)); layer_set_hidden(s_text_layer, false); break;
            case 'H':
                if (row >= MAX_ROWS) break;
                layer_set_frame(s_row_layer[row], GRect(x + 8, y, w - 16, h));
                // round: the 9 rows' caps centre what they show; the first and last of 8 a lone item (Simon)
                s_row_short[row] = PBL_IF_ROUND_ELSE(i == 0 || i == s_slots - 1 ? (s_slots == 9 ? 1 : 2) : 0, 0);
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
void window_load(Window *window) {
    fit_dirty();   // new fonts and row widths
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
#ifdef PBL_ROUND
    // A row's box is the circle's width at its narrower line: content that runs past it (the
    // seconds beside the large time, a scrolling text) is cut by the circle instead (edge layer).
    Layer *open[] = { s_time_layer, s_small_layer, s_wx_layer, s_cal_layer, s_notif_layer, s_text_layer };
    for (unsigned k = 0; k < ARRAY_LENGTH(open); k++) layer_set_clips(open[k], false);
    for (int i = 0; i < MAX_Z; i++) layer_set_clips(s_z_layer[i], false);
    for (int i = 0; i < MAX_W; i++) layer_set_clips(s_w_layer[i], false);
    for (int i = 0; i < MAX_ROWS; i++) layer_set_clips(s_row_layer[i], false);
    s_edge_layer = mk_layer(b, edge_update_proc, root);
#endif
    apply_layout();                  // move everything into the slots of s_layout

    update_time(true);
    update_hr();
    battery_callback(battery_state_service_peek());
}
void window_unload(Window *window) {
    layer_destroy(s_frame_layer);
#ifdef PBL_ROUND
    layer_destroy(s_edge_layer);
#endif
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
