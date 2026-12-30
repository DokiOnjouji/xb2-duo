/* XC2-Duo P2 shared app definitions: canvas layout, screen ids, the immutable view spec
 * (encoded into module image keys on the tick thread, decoded by the asset worker), colours. */
#ifndef XC2_APP_H
#define XC2_APP_H

#include <stdint.h>
#include <stddef.h>
#include "xc2_gfx.h"
#include "xc2_text.h"
#include "xc2_model.h"
#include "xc2_p416_state.h"

#define XC2_W 1240
#define XC2_MAX_W 1440
#define XC2_H 1080
#define XC2_MAP_X 8
#define XC2_MAP_Y 200
#define XC2_MAP_MAX_W 1424
#define XC2_MAP_H 700
#define XC2_MAP_SCALE 2
#define XC2_MAP_MAX_IMG_W (XC2_MAP_MAX_W * XC2_MAP_SCALE)
#define XC2_MAP_IMG_H (XC2_MAP_H * XC2_MAP_SCALE)
/* The map picture's inner board rectangle (image pixels; margins leave room for edge markers). */
#define MAP_BX 44
#define MAP_BY 44
#define XC2_LIST_ROWS 10
#define XC2_BOOK_ROWS 10
#define XC2_DOC_ROWS 10
#define XC2_BLADE_ROWS 7
#define XC2_DETAIL_MAX_LINES 16
#define XC2_DETAIL_LINE_H XC2_LINE_H
#define XC2_DOC_CAP 1048576
#define XC2_TOP_TABS 2

/* P4.16 local chest-open bitmap.  The 2048-slot reserve is split into 67 chunks
 * of 31 bits; the current 802 chest-entry keys use slots 0..801, chunks 0..25.
 * These values are mirrored by the manifest builder. */
#define XC2_P416_CHEST_MAX_SLOTS 2048
#define XC2_P416_CHEST_BITS 31
#define XC2_P416_CHEST_CHUNKS 67

/* P4.17 zoom clustering: below 1.80x the P4.15 16x16 offline aggregate is
 * used.  Crossing 1.80x splits to one marker per offline point; shrinking
 * back aggregates again only after 1.70x (10% hysteresis band). */
#define XC2_P417_SPLIT_IN 1.80
#define XC2_P417_SPLIT_OUT 1.70
#define XC2_P417_SPLIT_REPZ_X1000 2400

typedef struct {
    int bucket;
    int grid;
    int repz_x1000; /* representative zoom for inverse-sized marker drawing */
} Xc2ZoomProfile;

static inline int xc2_zoom_bucket_of(double z) {
    return z >= XC2_P417_SPLIT_IN ? 1 : 0;
}
/* Hysteresis step used by the tick thread once a map is already displayed. */
static inline int xc2_zoom_mode_next(int mode, double z) {
    if (mode) return z <= XC2_P417_SPLIT_OUT ? 0 : 1;
    return z >= XC2_P417_SPLIT_IN ? 1 : 0;
}
static inline void xc2_zoom_profile_of(double z, Xc2ZoomProfile *out) {
    int b = xc2_zoom_bucket_of(z);
    out->bucket = b;
    out->grid = b ? 0 : 16;
    out->repz_x1000 = b ? XC2_P417_SPLIT_REPZ_X1000 : 1000;
}
static inline void xc2_zoom_profile_bucket(int bucket, Xc2ZoomProfile *out) {
    bucket = bucket ? 1 : 0;
    out->bucket = bucket;
    out->grid = bucket ? 0 : 16;
    out->repz_x1000 = bucket ? XC2_P417_SPLIT_REPZ_X1000 : 1000;
}
static inline void xc2_grid_cell_of(float x, float y, int grid, int *cx, int *cy) {
    if (grid < 1) grid = 16;
    int ix = (int)(x / 100.0f * (float)grid);
    int iy = (int)(y / 100.0f * (float)grid);
    if (ix < 0) ix = 0;
    if (iy < 0) iy = 0;
    if (ix >= grid) ix = grid - 1;
    if (iy >= grid) iy = grid - 1;
    *cx = ix;
    *cy = iy;
}

enum {
    SC_MAP = 0,
    SC_BOOK = 1,
    SC_FOLLOW = 2, /* retired P4.5 UI screen id; kept for state/image-key numbering */
    SC_DETAIL = 3,
    SC_KEYBOARD = 4,
    SC_REGION = 5,
    SC_FLOOR = 6,
    /* 7 retired: old full-page multi-point list, removed from the map flow in P4.15. */
    /* 8 retired: old point-detail page, removed from the map flow in P4.15. */
    SC_GROUP = 9,
    SC_HOME = 10,
    SC_DOC = 11
};
enum { INPUT_BOOK = 0 };

typedef struct {
    int rev;
    int screen;
    int tab;
    int edition;
    int region, floor, filter;
    /* P4.10 map-only subfilters and overlays (never used by documentation pages). */
    int enemy_mask, collect_mask;
    int dd_group;          /* 0 closed, 1 enemies, 3 collect (NPC is top-level only) */
    int popup_kind;        /* 0 closed, 2 unified map table (single and multi) */
    int popup_pid;         /* single-point popup pid, -1 otherwise */
    int popup_cx, popup_cy;/* multi-entry popup hit cell (0..15), -1 closed */
    int popup_off;         /* overflow-only vertical fallback offset (pixels) */
    int popup_xoff;        /* retired horizontal offset, always 0 */
    int popup_grid;        /* P4.17 grid: 16 for a cluster popup, 0 for split point */
    int popup_chest_idx;   /* legacy session field, kept at 0; chest buttons are per-table */
    int zoom_bucket;       /* P4.17 cluster mode: 0 aggregate, 1 independent split */
    int manual_saved;      /* P4.16: all manual chest bits acked by local config */
    uint32_t chest_bits[XC2_P416_CHEST_CHUNKS];
    int map_off;
    int map_pid;
    int book_edition, book_group, book_off;
    char query[64];
    int detail_id, detail_tab, detail_tab_off, detail_page, detail_raw, detail_reveal,
        detail_from, detail_img;
    int doc_bucket, doc_filter, doc_off;
    int ui_w;
    int p4_wait;
    char input[64];
    int input_target;
    int picker_edition;
    int floor_off;
    /* P2-B follow policy snapshot (displayed on the follow page; all ASCII integers) */
    int follow_ready;
    int follow_reason;
    int follow_location_valid;
    int follow_pending;
    int follow_pause;
    int follow_sources;
    /* P2.3 experimental JP locator presentation snapshot (throttled in xc2_p1.c). */
    int p23_enabled, p23_paused;
    int p23_raw_map_ok, p23_raw_map, p23_raw_pos_ok, p23_raw_flags, p23_cache_agree;
    int p23_classify, p23_candidate, p23_reason;
    int p23_raw_xm, p23_raw_ym, p23_raw_zm;
    int p23_marker_valid, p23_marker_map, p23_marker_xm, p23_marker_ym;
} Xc2Spec;

/* The module renders two logical widths: the legacy 1240x1080 (8:7) and a
 * 1440x1080 (4:3) expansion using the same 1080 pixel height.  The host puts
 * the active width into the image key; this helper keeps drawing and hit
 * testing on the same coordinate space. */
static inline int xc2_ui_width(const Xc2Spec *sp) {
    return (sp && sp->ui_w == 1240) ? 1240 : XC2_MAX_W;
}

/* P4.9 responsive width: the real 1280x960 auxiliary screen uses the 1440x1080 logical
 * canvas (8/9 scale).  Controls fill the active canvas up to the 1440 main design width;
 * anything wider than that would only add whitespace. */
static inline int xc2_layout_width(int ui_w) {
    if (ui_w < XC2_W) return XC2_W;
    if (ui_w > XC2_MAX_W) return XC2_MAX_W;
    return ui_w;
}
static inline int xc2_map_view_w(int ui_w) {
    return xc2_layout_width(ui_w) - 16;
}

static inline int xc2_ui_dx(const Xc2Spec *sp) {
    return xc2_ui_width(sp) - XC2_W;
}

/* Colours: 0xAARRGGBB */
#define C_BG 0xFF0B1220u
#define C_PANEL 0xFF121E31u
#define C_PANEL2 0xFF182A43u
#define C_LINE 0xFF274160u
#define C_TEXT 0xFFF2F5FAu
#define C_DIM 0xFFA4B5CAu
#define C_GOLD 0xFFF2D78Au
#define C_ACCENT 0xFF62B5FFu
#define C_ACTIVE_BG 0xFF254A78u
#define C_ACTIVE_BD 0xFFF2D78Au
#define C_SELECTED_BG 0xFF23496Fu
#define C_OK 0xFF6FD3A3u
#define C_WARN 0xFFF0A35Eu
#define C_DANGER 0xFFE0786Au
#define C_BTN 0xFF1C3554u
#define C_BTN_BD 0xFF335277u
#define C_CHIP 0xFF152941u
/* P4.6 map-page group containers: three distinct tints, borders and title colours. */
#define C_GRP_VERSION_BG 0xFF102A38u
#define C_GRP_VERSION_BD 0xFF3C7A94u
#define C_GRP_VERSION_FG 0xFF8DD7F2u
#define C_GRP_MAP_BG 0xFF1B2038u
#define C_GRP_MAP_BD 0xFF6A5CA8u
#define C_GRP_MAP_FG 0xFFC7BBFFu
#define C_GRP_LAYER_BG 0xFF142B26u
#define C_GRP_LAYER_BD 0xFF3F806Du
#define C_GRP_LAYER_FG 0xFF93E0C0u
/* P4.7 control-specific palettes: segmented tabs, selector/nav stepper and checkbox chips. */
#define C_SEG_TRACK_BG 0xFF081C29u
#define C_SEG_TRACK_BD 0xFF3C7A94u
#define C_SEG_ACTIVE_BG 0xFF2F91B0u
#define C_SEG_ACTIVE_FG 0xFF051721u
#define C_SEG_IDLE_FG 0xFFB8E4F4u
#define C_SEL_BG 0xFF19152Eu
#define C_SEL_FG 0xFFE5E0FFu
#define C_SEL_ACCENT 0xFFC7BBFFu
#define C_NAV_BG 0xFF17132Bu
#define C_NAV_VALUE_BG 0xFF0C1324u
#define C_NAV_FG 0xFFC7BBFFu
#define C_NAV_DIM 0xFF55607Au
#define C_CHIP_BG 0xFF10241Fu
#define C_CHIP_ACTIVE_BG 0xFF1A4B3Eu
#define C_CHIP_FG 0xFFCDEFE2u
#define C_CHIP_ACTIVE_FG 0xFFF4FFF9u
#define C_CHIP_CHECK_BG 0xFF071612u
#define C_CHIP_CHECK_ON 0xFF7FD3A3u
#define C_SEL_ACTION_BG 0xFF2A2447u
#define C_ICON_DIM 0xFF6FA58Fu
#define C_CHIP_DANGER_BG 0xFF2A1B1Eu
#define C_CHIP_DANGER_ACTIVE_BG 0xFF4A2327u
#define C_CHIP_DANGER_BD 0xFF8A4C52u
#define C_CHIP_DANGER_FG 0xFFE0B4B8u
#define C_CHIP_DANGER_ON 0xFFD96A72u

/* ---- shared layout helpers (used by both the renderer and the action hit testing) --------- */
static inline int in_rect(int px, int py, int x, int y, int w, int h) {
    return px >= x && py >= y && px < x + w && py < y + h;
}

static inline void top_tab_rect(int i, int *x, int *y, int *w, int *h) {
    *x = (XC2_W - XC2_TOP_TABS * 140 - 12) + i * 140;
    *y = 22;
    *w = 132;
    *h = 60;
}
static inline void top_tab_rect_w(int i, int ui_w, int *x, int *y, int *w, int *h) {
    /* P4.5: only 地图/资料 remain, right-aligned as a two-tab group. */
    *x = (ui_w - XC2_TOP_TABS * 140 - 12) + i * 140;
    *y = 22;
    *w = 132;
    *h = 60;
}
/* P4.12 top layout: unchanged in P4.13.  Header height 88; two right-aligned
 * navigation tabs; 资料范围 group x8..338 and 标点图层 group x346..W-8, both
 * y90..194; edition segments and five layer buttons y122..186. */
static inline void map_group_version_rect(int *x, int *y, int *w, int *h) {
    *x = 8; *y = 90; *w = 330; *h = 104;
}
static inline void map_group_map_rect(int ui_w, int *x, int *y, int *w, int *h) {
    *x = 8; *y = 904; *w = xc2_layout_width(ui_w) - 16; *h = 164;
}
static inline void map_group_layer_rect(int ui_w, int *x, int *y, int *w, int *h) {
    *x = 346; *y = 90; *w = xc2_layout_width(ui_w) - 354; *h = 104;
}
static inline void map_filter_rect(int i, int ui_w, int *x, int *y, int *w, int *h) {
    int layer_w = xc2_layout_width(ui_w) - 354;
    int bw = (layer_w - 20 - 32) / 5;
    *x = 346 + 10 + i * (bw + 8);
    *y = 122;
    *w = bw;
    *h = 64;
}
static inline void map_ed_rect(int i, int *x, int *y, int *w, int *h) {
    *x = 16 + i * 159; *y = 122; *w = 155; *h = 64;
}

/* P4.10 map-hint overlays (map-local coordinates, origin is mapview top-left).
 * Compact overlays keep the map usable on the 4-5 inch lower display. */
#define XC2_DD_W 480
#define XC2_DD_HEAD_H 52
#define XC2_DD_ROW_H 60
#define XC2_DD_BOTTOM_PAD 8

/* Enemy has exactly two real options; P4.11 collect has eight (six real types,
 * the explicit empty-sub bucket, and the independent chest option) in one
 * compact panel.  There is no paging footer. */
static inline int map_dropdown_rows(int filter) {
    return filter == 1 ? 2 : 8;
}
static inline void map_dropdown_rect(int group, int ui_w, int *x, int *y, int *w, int *h) {
    int bx, by, bw, bh;
    map_filter_rect(group == 1 ? 1 : 3, ui_w, &bx, &by, &bw, &bh);
    int vw = xc2_map_view_w(ui_w);
    int px = bx - XC2_MAP_X;
    if (px + XC2_DD_W > vw - 8) px = vw - 8 - XC2_DD_W;
    if (px < 8) px = 8;
    *x = px;
    *y = 0;
    *w = XC2_DD_W;
    *h = XC2_DD_HEAD_H + map_dropdown_rows(group) * XC2_DD_ROW_H + XC2_DD_BOTTOM_PAD;
}
static inline void map_dropdown_row_rect(int row, int group, int ui_w,
                                         int *x, int *y, int *w, int *h) {
    int px, py, pw, ph;
    map_dropdown_rect(group, ui_w, &px, &py, &pw, &ph);
    *x = px + 8;
    *y = py + XC2_DD_HEAD_H + row * XC2_DD_ROW_H;
    *w = pw - 16;
    *h = XC2_DD_ROW_H;
}
/* P4.15 unified nine-column map popup.  The single marker and a cluster use
 * this one content-sized surface.  It stays inside the unchanged 1424/1224 x
 * 700 map viewport; the module's metrics helper computes popup_w/popup_h. */
#define XC2_TABLE_MAX_W 1400
#define XC2_TABLE_MAX_H 688
#define XC2_TABLE_SCROLL_STEP 180
static inline void map_multi_popup_rect(int ui_w, int popup_w, int popup_h,
                                        int *x, int *y, int *w, int *h) {
    int vw = xc2_map_view_w(ui_w);
    int pw = popup_w;
    if (pw > vw - 16) pw = vw - 16;
    if (pw < 200) pw = vw - 4;
    if (pw < 200) pw = 200;
    int ph = popup_h;
    if (ph > XC2_TABLE_MAX_H) ph = XC2_TABLE_MAX_H;
    if (ph < 40) ph = 40;
    *w = pw;
    *h = ph;
    *x = (vw - pw) / 2;
    *y = (XC2_MAP_H - ph) / 2;
}
/* P4.13 final bottom-only design (P4.13-bottom-controls-only-wireframe.svg).
 * Three equal-height columns inside the unchanged P4.12 bottom group:
 *   left:  quick layer switcher: 《 | current map·floor | 》;
 *   mid:   map selection, fixed 338 logical (300px @1280x960);
 *   right: floor selection, fixed 338 logical;
 * left receives all remaining width.  The map viewport stays 700 high. */
#define XC2_BOTTOM_SIDE_W 338
#define XC2_BOTTOM_GAP 18
#define XC2_BOTTOM_MARGIN 16
#define XC2_BOTTOM_VIS_Y 916
#define XC2_BOTTOM_VIS_H 140
#define XC2_BOTTOM_HIT_Y 904
#define XC2_BOTTOM_HIT_H 164
static inline void map_bottom_left_rect(int ui_w, int *x, int *y, int *w, int *h) {
    *x = XC2_MAP_X + XC2_BOTTOM_MARGIN;
    *y = XC2_BOTTOM_VIS_Y;
    *w = xc2_layout_width(ui_w) - 2 * (XC2_MAP_X + XC2_BOTTOM_MARGIN) -
         2 * XC2_BOTTOM_SIDE_W - 2 * XC2_BOTTOM_GAP;
    *h = XC2_BOTTOM_VIS_H;
}
static inline void map_bottom_map_rect(int ui_w, int *x, int *y, int *w, int *h) {
    int lx, ly, lw, lh;
    map_bottom_left_rect(ui_w, &lx, &ly, &lw, &lh);
    *x = lx + lw + XC2_BOTTOM_GAP;
    *y = ly;
    *w = XC2_BOTTOM_SIDE_W;
    *h = lh;
}
static inline void map_bottom_floor_rect(int ui_w, int *x, int *y, int *w, int *h) {
    int mx, my, mw, mh;
    map_bottom_map_rect(ui_w, &mx, &my, &mw, &mh);
    *x = mx + mw + XC2_BOTTOM_GAP;
    *y = my;
    *w = mw;
    *h = mh;
}
/* Visual inner track and the two arrow pads inside the left column. */
static inline void map_bottom_track_rect(int ui_w, int *x, int *y, int *w, int *h) {
    int lx, ly, lw, lh;
    map_bottom_left_rect(ui_w, &lx, &ly, &lw, &lh);
    *x = lx + 10;
    *y = ly + 16;
    *w = lw - 20;
    *h = lh - 32;
}
static inline void map_bottom_arrow_rect(int ui_w, int right, int *x, int *y, int *w, int *h) {
    int tx, ty, tw, th;
    map_bottom_track_rect(ui_w, &tx, &ty, &tw, &th);
    *x = right ? tx + tw - 108 : tx;
    *y = ty;
    *w = 108;
    *h = th;
}
/* Whole bottom group is the hit band.  The left column is split at its
 * midpoint so any tap in it switches layer (left half backward, right half
 * forward); the map and floor columns each have a 338x164 hit box. */
static inline void map_bottom_quick_prev_hit_rect(int ui_w, int *x, int *y, int *w, int *h) {
    int lx, ly, lw, lh;
    map_bottom_left_rect(ui_w, &lx, &ly, &lw, &lh);
    *x = lx;
    *y = XC2_BOTTOM_HIT_Y;
    *w = lw / 2;
    *h = XC2_BOTTOM_HIT_H;
}
static inline void map_bottom_quick_next_hit_rect(int ui_w, int *x, int *y, int *w, int *h) {
    int lx, ly, lw, lh;
    map_bottom_left_rect(ui_w, &lx, &ly, &lw, &lh);
    *x = lx + lw / 2;
    *y = XC2_BOTTOM_HIT_Y;
    *w = lw - lw / 2;
    *h = XC2_BOTTOM_HIT_H;
}
static inline void map_bottom_map_hit_rect(int ui_w, int *x, int *y, int *w, int *h) {
    int mx, my, mw, mh;
    map_bottom_map_rect(ui_w, &mx, &my, &mw, &mh);
    *x = mx;
    *y = XC2_BOTTOM_HIT_Y;
    *w = mw;
    *h = XC2_BOTTOM_HIT_H;
}
static inline void map_bottom_floor_hit_rect(int ui_w, int *x, int *y, int *w, int *h) {
    int rx, ry, rw, rh;
    map_bottom_floor_rect(ui_w, &rx, &ry, &rw, &rh);
    *x = rx;
    *y = XC2_BOTTOM_HIT_Y;
    *w = rw;
    *h = XC2_BOTTOM_HIT_H;
}
static inline void map_zoomin_rect(int *x, int *y, int *w, int *h) {
    *x = 954; *y = 178; *w = 82; *h = 44;
}
static inline void map_zoomout_rect(int *x, int *y, int *w, int *h) {
    *x = 1042; *y = 178; *w = 82; *h = 44;
}
static inline void map_fit_rect(int *x, int *y, int *w, int *h) {
    *x = 1130; *y = 178; *w = 92; *h = 44;
}
static inline void map_row_rect(int i, int *x, int *y, int *w, int *h) {
    *x = 16; *y = 236 + i * 74; *w = 398; *h = 68;
}
static inline void map_pager_prev_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 984; *w = 122; *h = 56;
}
static inline void map_pager_next_rect(int *x, int *y, int *w, int *h) {
    *x = 292; *y = 984; *w = 122; *h = 56;
}
static inline void map_reset_btn_rect(int *x, int *y, int *w, int *h) {
    *x = 434; *y = 1000; *w = 200; *h = 56; /* not used on map screen (kept free) */
}

static inline void book_ed_rect(int i, int *x, int *y, int *w, int *h) {
    *x = 16 + i * 76; *y = 108; *w = 72; *h = 52;
}
static inline void book_search_rect(int *x, int *y, int *w, int *h) {
    *x = 166; *y = 108; *w = 560; *h = 52;
}
static inline void book_clear_rect(int *x, int *y, int *w, int *h) {
    *x = 734; *y = 108; *w = 96; *h = 52;
}
static inline void book_group_rect(int *x, int *y, int *w, int *h) {
    *x = 838; *y = 108; *w = 384; *h = 52;
}
static inline void book_row_rect(int i, int *x, int *y, int *w, int *h) {
    *x = 16; *y = 220 + i * 76; *w = 1208; *h = 70;
}
static inline void book_pager_prev_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 992; *w = 150; *h = 58;
}
static inline void book_pager_next_rect(int *x, int *y, int *w, int *h) {
    *x = 1074; *y = 992; *w = 150; *h = 58;
}
static inline void book_home_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 168; *w = 150; *h = 42;
}

/* P4.3 home/category layout: 4-column tiles, 10 list rows per page. */
static inline void home_search_rect(int ui_w, int *x, int *y, int *w, int *h) {
    *x = ui_w - 240; *y = 116; *w = 216; *h = 52;
}
static inline void home_tile_rect(int i, int ui_w, int *x, int *y, int *w, int *h) {
    const int margin = 24, gap = 16, cols = 4;
    int tw = (ui_w - margin * 2 - gap * (cols - 1)) / cols;
    *x = margin + (i % cols) * (tw + gap);
    *y = 224 + (i / cols) * (176 + 16);
    *w = tw; *h = 176;
}
static inline void doc_back_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 108; *w = 150; *h = 56;
}
/* n filter chips fill the width up to a readable cap. */
static inline void doc_filter_rect(int i, int n, int ui_w, int *x, int *y, int *w, int *h) {
    int margin = 24, gap = 8;
    int cols = n > 4 ? 4 : (n > 0 ? n : 1);
    int rows = n > 4 ? 2 : 1;
    int tw = (ui_w - margin * 2 - gap * (cols - 1)) / cols;
    if (rows == 1 && tw > 220) tw = 220;
    *x = margin + (i % cols) * (tw + gap);
    *y = 172 + (i / cols) * 60;
    *w = tw; *h = 52;
}
static inline int doc_list_top(int nf) { return nf > 4 ? 292 : 242; }
static inline int doc_list_step(int nf) { return nf > 4 ? 64 : 68; }
static inline void doc_row_rect_n(int i, int nf, int ui_w, int *x, int *y, int *w, int *h) {
    *x = 24;
    *y = doc_list_top(nf) + i * doc_list_step(nf);
    *w = ui_w - 48;
    *h = nf > 4 ? 60 : 62;
}
static inline void doc_row_rect(int i, int ui_w, int *x, int *y, int *w, int *h) {
    doc_row_rect_n(i, 1, ui_w, x, y, w, h);
}
/* Grouped blade cards carry a 32px name line + 32px real roster summary. */
static inline void blade_row_rect(int i, int ui_w, int *x, int *y, int *w, int *h) {
    *x = 24; *y = 292 + i * 88; *w = ui_w - 48; *h = 84;
}
static inline void doc_prev_rect(int *x, int *y, int *w, int *h) {
    *x = 24; *y = 944; *w = 156; *h = 56;
}
static inline void doc_next_rect(int ui_w, int *x, int *y, int *w, int *h) {
    *x = ui_w - 180; *y = 944; *w = 156; *h = 56;
}

static inline void kb_key_rect(int row, int col, int *x, int *y, int *w, int *h) {
    *x = 75 + col * 110; *y = 570 + row * 92; *w = 100; *h = 84;
}
static inline void kb_back_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 108; *w = 110; *h = 56;
}

static inline void detail_back_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 108; *w = 110; *h = 56;
}
static inline void detail_mapjump_rect(int *x, int *y, int *w, int *h) {
    *x = 1104; *y = 108; *w = 120; *h = 56;
}
static inline void detail_tab_left_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 172; *w = 48; *h = 56;
}
static inline void detail_tab_right_rect(int *x, int *y, int *w, int *h) {
    *x = 996; *y = 172; *w = 48; *h = 56;
}
static inline void detail_raw_rect(int *x, int *y, int *w, int *h) {
    *x = 1050; *y = 172; *w = 84; *h = 56;
}
static inline void detail_spoiler_rect(int *x, int *y, int *w, int *h) {
    *x = 1142; *y = 172; *w = 84; *h = 56;
}
static inline void detail_prev_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 992; *w = 160; *h = 58;
}
static inline void detail_next_rect(int *x, int *y, int *w, int *h) {
    *x = 1064; *y = 992; *w = 160; *h = 58;
}
#define DETAIL_TAB_X0 70
#define DETAIL_TAB_X1 990
#define DETAIL_TAB_Y 172
#define DETAIL_TAB_H 56

static inline void region_tile_rect(int i, int *x, int *y, int *w, int *h) {
    *x = 20 + (i % 4) * 303; *y = 184 + (i / 4) * 208; *w = 291; *h = 196;
}
static inline void region_back_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 108; *w = 120; *h = 56;
}
static inline void region_ed_rect(int i, int *x, int *y, int *w, int *h) {
    *x = 1000 + i * 92; *y = 108; *w = 84; *h = 56;
}
static inline void floor_tile_rect(int i, int *x, int *y, int *w, int *h) {
    *x = 20 + (i % 2) * 602; *y = 232 + (i / 2) * 130; *w = 590; *h = 118;
}
static inline void floor_back_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 108; *w = 120; *h = 56;
}
static inline void floor_prev_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 992; *w = 150; *h = 58;
}
static inline void floor_next_rect(int *x, int *y, int *w, int *h) {
    *x = 1074; *y = 992; *w = 150; *h = 58;
}
static inline void group_tile_rect(int i, int *x, int *y, int *w, int *h) {
    *x = 20 + (i % 4) * 303; *y = 184 + (i / 4) * 208; *w = 291; *h = 196;
}
static inline void group_back_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 108; *w = 120; *h = 56;
}
/* ---- shared map transform (map picture pixels, (view_w*2) x XC2_MAP_IMG_H) -------------------
 * The source map's percent space (0..100 in both axes, data/maps.json) is mapped into a
 * content rectangle that preserves the map's source aspect ratio inside the board box. The
 * basemap blit, the schematic grid, the markers and hit testing all call these two helpers, so
 * the optional basemap and the points can never disagree. */
typedef struct { int x, y, w, h; } Xc2RectI;

static inline void map_content_rect(int view_w, int map_w, int map_h, Xc2RectI *r) {
    long mw = map_w > 0 ? map_w : 1, mh = map_h > 0 ? map_h : 1;
    int img_w = (view_w > 0 ? view_w : 1) * XC2_MAP_SCALE;
    int img_h = XC2_MAP_H * XC2_MAP_SCALE;
    int bw = img_w - 2 * MAP_BX, bh = img_h - 2 * MAP_BY;
    if (bw < 1) bw = 1;
    if (bh < 1) bh = 1;
    if ((long)bw * mh <= (long)bh * mw) { /* width-limited: full board width */
        int w = bw;
        int h = (int)(((long)bw * mh + mw / 2) / mw);
        if (h < 1) h = 1;
        if (h > bh) h = bh;
        r->x = MAP_BX;
        r->w = w;
        r->h = h;
        r->y = MAP_BY + (bh - h) / 2;
    } else { /* height-limited */
        int h = bh;
        int w = (int)(((long)bh * mw + mh / 2) / mh);
        if (w < 1) w = 1;
        if (w > bw) w = bw;
        r->y = MAP_BY;
        r->h = h;
        r->w = w;
        r->x = MAP_BX + (bw - w) / 2;
    }
}

/* Percent (0..100) -> rounded picture pixel. Keep this exact formula in sync with the host-sim
 * and calibration tests (tests/p2host.py map_pct_to_img). */
static inline void map_pct_to_img(int view_w, int map_w, int map_h, float xp, float yp,
                                  int *ix, int *iy) {
    Xc2RectI r;
    map_content_rect(view_w, map_w, map_h, &r);
    float fx = (float)r.x + xp * 0.01f * (float)r.w;
    float fy = (float)r.y + yp * 0.01f * (float)r.h;
    *ix = (int)(fx + 0.5f);
    *iy = (int)(fy + 0.5f);
}

/* Cluster cell (0..15) of a percentage coordinate. */
static inline void cluster_cell_of(float x, float y, int *cx, int *cy) {
    int ix = (int)(x / 100.0f * 16.0f), iy = (int)(y / 100.0f * 16.0f);
    if (x < 0) ix = 0;
    if (y < 0) iy = 0;
    if (ix > 15) ix = 15;
    if (iy > 15) iy = 15;
    *cx = ix;
    *cy = iy;
}

/* compositor (xc2_doc.c): builds the displayed text document for a detail spec */
int xc2_detail_doc(const Xc2Spec *sp, char *out, int cap, int *has_spoiler);
int xc2_detail_doc_width(const Xc2Spec *sp);
int xc2_detail_doc_lines(const Xc2Spec *sp);
/* grouped blade detail (structured local catalog): @@真实标题@@ blocks */
int xc2_blade_section_count(const char *text);
int xc2_blade_section_name(const char *text, int index, char *out, int cap);
int xc2_blade_section_body(const char *text, int index, char *out, int cap);

/* detail tab strip shared layout (xc2_ui.c). Returns count of visible chips. */
typedef struct { int tab; int x, y, w, h; } Xc2TabHit;
typedef struct { int tab; int x, y, w, h; } Xc2BladeTabHit;

/* P4.3 blade detail: section tabs come from the real bladeHtml h2 titles
 * stored as @@title@@ blocks in the local catalog.  Same geometry is used by
 * the renderer and tap handler. */
static inline int xc2_blade_tabs_layout(const char *text, int off, int ui_w,
                                        Xc2BladeTabHit *out, int max) {
    int n = xc2_blade_section_count(text);
    if (off < 0) off = 0;
    int x = 72, right = ui_w - 72, cnt = 0;
    for (int i = off; i < n && cnt < max; ++i) {
        char nm[64];
        if (!xc2_blade_section_name(text, i, nm, sizeof(nm))) continue;
        int w = tx_width(nm) + 30;
        if (w < 84) w = 84;
        if (w > 240) w = 240;
        if (x + w > right) break;
        out[cnt].tab = i; out[cnt].x = x; out[cnt].y = 172; out[cnt].w = w; out[cnt].h = 56;
        ++cnt;
        x += w + 8;
    }
    return cnt;
}
static inline void xc2_blade_tab_left_rect(int *x, int *y, int *w, int *h) {
    *x = 16; *y = 172; *w = 48; *h = 56;
}
static inline void xc2_blade_tab_right_rect(int ui_w, int *x, int *y, int *w, int *h) {
    *x = ui_w - 64; *y = 172; *w = 48; *h = 56;
}
int xc2_detail_tabs_layout(int id, int tab_off, Xc2TabHit *out, int max);

/* renderers (xc2_ui.c); buffers are static/owned by the caller */
void xc2_render_ui(uint8_t *buf, const Xc2Spec *sp);
void xc2_render_map(uint8_t *buf, const Xc2Spec *sp);
/* Fixed (non-zooming) transparent overlay for the map viewport: basemap status, selected point
 * name and empty-filter hint. Rendered at XC2_MAP_W x XC2_MAP_H (host canvas pixels). */
void xc2_render_hint(uint8_t *buf, const Xc2Spec *sp);

#endif
