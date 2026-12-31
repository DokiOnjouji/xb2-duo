/* XC2-Duo P2.3 renderers: every visible pixel is produced here by the native module
 * (load_image sink). No game art is bundled: the map is an offline schematic drawn from point
 * coordinates unless the user imported an own basemap pack (data/basemaps, see BASEMAPS.md);
 * the UI is panels + bitmap-font text from the package font library. */
#include "xc2_app.h"
#include "xc2_target.h"
#include "xc2_p4map.h"
#include "xc2_p4local.h"
#include "xc2_p4docs.h"
#include "xc2_p415_popup.h"
#include "xc2_docs18.h"

extern int snprintf(char *buf, size_t n, const char *fmt, ...);
extern size_t strlen(const char *s);
extern void *memset(void *dst, int c, size_t n);
extern void *memcpy(void *dst, const void *src, size_t n);
extern int strcmp(const char *a, const char *b);
extern int memcmp(const void *a, const void *b, size_t n);

static void ui_copy_cstr(char *dst, size_t cap, const char *src) {
    size_t n;
    if (!dst || !cap) return;
    if (!src) { dst[0] = 0; return; }
    n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

/* --------------------------------------------------------------------------------------------- */
static uint32_t cat_color(int cat) {
    switch (cat) {
        case 0: return 0xFFE07A6Au;
        case 1: return 0xFF7FD3A3u;
        case 2: return 0xFF63C5E8u;
        case 3: return 0xFFF2C14Eu;
        case 4: return 0xFFB58CFFu;
        default: return C_DIM;
    }
}

static XmMapFilter spec_map_filter(const Xc2Spec *sp) {
    XmMapFilter f;
    f.filter = sp->filter;
    f.enemy_mask = (uint32_t)sp->enemy_mask;
    f.collect_mask = (uint32_t)sp->collect_mask;
    return f;
}

static void draw_button_ext(Xc2Fb *fb, int x, int y, int w, int h, const char *label, int active,
                            int enabled) {
    uint32_t fill = active ? C_ACTIVE_BG : C_BTN;
    uint32_t border = active ? C_ACTIVE_BD : C_BTN_BD;
    uint32_t fg = active ? C_GOLD : C_TEXT;
    if (!enabled) {
        fill = C_PANEL;
        border = C_LINE;
        fg = 0xFF6E7F96u;
    }
    fb_round_rect(fb, x, y, w, h, 10, fill, border, 2);
    if (!label || !label[0]) return;
    int tw = tx_width(label);
    int ty = y + (h - 38) / 2;
    if (ty < y) ty = y;
    if (tw > w - 8)
        tx_draw_clip(fb, x + 4, ty, w - 8, label, fg);
    else
        tx_draw(fb, x + (w - tw) / 2, ty, label, fg);
}

static void draw_button(Xc2Fb *fb, int x, int y, int w, int h, const char *label, int active) {
    draw_button_ext(fb, x, y, w, h, label, active, 1);
}

static void draw_header(Xc2Fb *fb, const Xc2Spec *sp) {
    fb_fill(fb, 0, 0, XC2_W, 88, C_PANEL);
    fb_fill(fb, 0, 86, XC2_W, 2, C_LINE);
    tx_draw(fb, 24, 8, "XC2-Duo P4 资源增强预览", C_GOLD);
    char sub[96];
    snprintf(sub, sizeof(sub), "%s v%s · 离线只读", XC2_REGION_CN, XC2_VERSION);
    tx_draw_clip(fb, 24, 44, 760, sub, C_DIM);
    static const char *tabs[XC2_TOP_TABS] = {"地图", "资料"};
    int W = xc2_ui_width(sp);
    for (int i = 0; i < XC2_TOP_TABS; ++i) {
        int x, y, w, h;
        top_tab_rect_w(i, W, &x, &y, &w, &h);
        draw_button(fb, x, y, w, h, tabs[i], sp->tab == i);
    }
}

/* --------------------------------------------------------------------------------------------- */
/* Map picture (2x resolution; the pan_zoom widget shows it inside XC2_MAP_X.. and scales it). */

typedef struct {
    int count;
    float sumx, sumy;
    int pid;
    int cat;
    int entries;
    int chest_entries;
    int chest_open;
} MapCell;

static MapCell g_map_cells[64 * 64];

static void map_accumulate(const Xc2Spec *sp, int map, int grid, MapCell *cells, int *total) {
    int ncell = grid * grid;
    for (int i = 0; i < ncell; ++i) {
        cells[i].count = 0;
        cells[i].sumx = cells[i].sumy = 0;
        cells[i].pid = -1;
        cells[i].cat = 0;
        cells[i].entries = 0;
        cells[i].chest_entries = 0;
        cells[i].chest_open = 0;
    }
    *total = 0;
    XmMapFilter flt = spec_map_filter(sp);
    int n = xm_map_point_count_ex(map, &flt);
    for (int i = 0; i < n; ++i) {
        Xc2PointInfo p;
        if (!xm_map_point_filtered_ex(map, &flt, i, &p)) continue;
        int cx, cy;
        xc2_grid_cell_of(p.x, p.y, grid, &cx, &cy);
        int ci = cy * grid + cx;
        cells[ci].count++;
        cells[ci].sumx += p.x;
        cells[ci].sumy += p.y;
        cells[ci].pid = p.pid;
        cells[ci].cat = p.category;
        int eids[32];
        int ne = xm_point_entries_ex(map, p.pid, &flt, eids, 32);
        for (int k = 0; k < ne; ++k) {
            const char *grp = xm_entry_group(eids[k]);
            cells[ci].entries++;
            if (grp && strcmp(grp, "宝箱") == 0) {
                cells[ci].chest_entries++;
                int slot = xc2_chest_lookup(xm_map_key(map), sp->floor, p.pid, eids[k]);
                if (slot >= 0 && xc2_chest_slot_open(sp->chest_bits, slot))
                    cells[ci].chest_open++;
            }
        }
        ++*total;
    }
}

/* Marker geometry is authored in logical screen pixels and divided by the
 * bucket's representative zoom: the host' pan_zoom widget scales the 2x map
 * picture by the real zoom, so markers keep their on-screen size and hit
 * targets. */
static int marker_px(int logical_px, int repz_x1000) {
    if (repz_x1000 < 100) repz_x1000 = 1000;
    int v = (logical_px * 2000 + repz_x1000 / 2) / repz_x1000;
    if (v < 2) v = 2;
    return v;
}

static void draw_chest_icon(Xc2Fb *fb, int cx, int cy, int r, uint32_t fill, uint32_t cut) {
    int bw = (r * 13) / 10;
    int bh = (r * 8) / 10;
    if (bw < 8) bw = 8;
    if (bh < 6) bh = 6;
    int x = cx - bw / 2, y = cy - bh / 2 + 1;
    fb_round_rect(fb, x, y, bw, bh, 2, fill, fill, 0);
    int lid_y = y + bh * 3 / 10 + 1;
    int line = bh / 7;
    if (line < 1) line = 1;
    fb_fill(fb, x + 1, lid_y, bw - 2, line, cut);
    int latch = bw / 5;
    if (latch < 2) latch = 2;
    fb_fill(fb, cx - latch / 2, lid_y, latch, bh - (lid_y - y) - 1, cut);
}

static void draw_check_icon(Xc2Fb *fb, int cx, int cy, int r, uint32_t color, int thick) {
    if (r < 2) r = 2;
    fb_line(fb, cx - (r * 45) / 100, cy + (r * 2) / 100,
            cx - (r * 8) / 100, cy + (r * 38) / 100, thick, color);
    fb_line(fb, cx - (r * 8) / 100, cy + (r * 38) / 100,
            cx + (r * 52) / 100, cy - (r * 42) / 100, thick, color);
}

static void map_point_stats(const Xc2Spec *sp, int map, const XmMapFilter *flt,
                            int pid, int *entries, int *chest_entries, int *chest_open) {
    *entries = 0;
    *chest_entries = 0;
    *chest_open = 0;
    int eids[32];
    int ne = xm_point_entries_ex(map, pid, flt, eids, 32);
    for (int k = 0; k < ne; ++k) {
        const char *grp = xm_entry_group(eids[k]);
        ++*entries;
        if (grp && strcmp(grp, "宝箱") == 0) {
            ++*chest_entries;
            int slot = xc2_chest_lookup(xm_map_key(map), sp->floor, pid, eids[k]);
            if (slot >= 0 && xc2_chest_slot_open(sp->chest_bits, slot))
                ++*chest_open;
        }
    }
}

/* One-point / one-independent-point marker.  Chest state is shown by the
 * low-saturation translucent circle plus a check glyph. */
static void draw_single_marker(Xc2Fb *fb, int px, int py, int cat, int entries,
                               int chest_entries, int chest_open, int selected,
                               const Xc2ZoomProfile *zp) {
    int chest = chest_entries > 0 && chest_entries == entries;
    int opened = chest && chest_open == chest_entries;
    if (selected) {
        fb_circle(fb, px, py, marker_px(27, zp->repz_x1000), 0xF20A1424u);
        fb_ring(fb, px, py, marker_px(25, zp->repz_x1000),
                marker_px(3, zp->repz_x1000), C_GOLD);
    }
    if (chest && opened) {
        fb_circle(fb, px, py, marker_px(20, zp->repz_x1000), 0xB04A5968u);
        fb_ring(fb, px, py, marker_px(20, zp->repz_x1000),
                marker_px(3, zp->repz_x1000), 0xCC9AA8B5u);
        draw_check_icon(fb, px, py, marker_px(14, zp->repz_x1000),
                        0xFFE3EAF0u, marker_px(4, zp->repz_x1000));
    } else if (chest) {
        fb_circle(fb, px, py, marker_px(20, zp->repz_x1000), 0xFFF2C14Eu);
        draw_chest_icon(fb, px, py, marker_px(12, zp->repz_x1000),
                        0xFF2B2010u, 0xFFF2C14Eu);
    } else {
        if (!selected)
            fb_circle(fb, px, py, marker_px(22, zp->repz_x1000), 0xE60A1424u);
        fb_circle(fb, px, py, marker_px(17, zp->repz_x1000), cat_color(cat));
    }
}

void xc2_render_map(uint8_t *buf, const Xc2Spec *sp) {
    Xc2Fb fb;
    int view_w = xc2_map_view_w(sp ? sp->ui_w : 0);
    int img_w = view_w * XC2_MAP_SCALE;
    int img_h = XC2_MAP_IMG_H;
    int bx = MAP_BX, by = MAP_BY;
    int bw = img_w - 2 * MAP_BX, bh = img_h - 2 * MAP_BY;
    fb.p = buf;
    fb.w = img_w;
    fb.h = img_h;
    fb_clear(&fb, 0xFF081426);
    if (!sp) return;
    if (sp->p4_wait) {
        /* P4.3 load gate: never keep painting the previous scene's basemap or
         * its player marker while the new raw map/floor is being confirmed.
         * p4_wait == 2 is the explicit timeout state ("地图未确认"). */
        int timed_out = sp->p4_wait == 2;
        tx_draw_center(&fb, fb.w / 2, fb.h / 2 - 100, fb.w - 240,
                       timed_out ? "地图未确认" : "地图加载确认中", C_GOLD);
        tx_draw_center(&fb, fb.w / 2, fb.h / 2 - 20, fb.w - 240,
                       timed_out ? "超时未确认 · 旧底图与旧标点已清除" : "旧底图与旧标点已清除",
                       C_TEXT);
        tx_draw_center(&fb, fb.w / 2, fb.h / 2 + 60, fb.w - 240,
                       timed_out ? "继续等待新地图稳定（不保留旧图）"
                                 : "等待新地图两帧一致确认后再显示", C_DIM);
        return;
    }
    int map = xm_map_id(sp->edition, sp->region, sp->floor);
    int mw = xm_map_width(map), mh = xm_map_height(map);
    Xc2RectI cr;
    map_content_rect(view_w, mw, mh, &cr);
    P4mImageView bv;
    int bst = p4m_get_map(xm_map_key(map), mw, mh, &bv);
    if (bst == P4M_OK) {
        /* Own basemap: drawn into the same content rect the markers are placed with. */
        fb_fill(&fb, bx, by, bw, bh, 0xFF0D2035);
        int dx0 = cr.x + (int)((double)bv.roi_x / (double)bv.source_w * (double)cr.w + 0.5);
        int dy0 = cr.y + (int)((double)bv.roi_y / (double)bv.source_h * (double)cr.h + 0.5);
        int dx1 = cr.x + (int)(((double)bv.roi_x + (double)bv.roi_w) /
                               (double)bv.source_w * (double)cr.w + 0.5);
        int dy1 = cr.y + (int)(((double)bv.roi_y + (double)bv.roi_h) /
                               (double)bv.source_h * (double)cr.h + 0.5);
        if (dx1 > dx0 && dy1 > dy0)
            fb_draw_rgba(&fb, dx0, dy0, dx1 - dx0, dy1 - dy0, bv.rgba, bv.image_w, bv.image_h);
        fb_round_rect(&fb, bx, by, bw, bh, 28, 0x00000000u, 0xFF2B4B6E, 4);
    } else {
        /* Fallback: self-drawn schematic (no basemap pack, or a missing/bad record/file). */
        fb_round_rect(&fb, bx, by, bw, bh, 28, 0xFF0D2035, 0xFF2B4B6E, 4);
        for (int k = 1; k <= 9; ++k) {
            int gx = cr.x + cr.w * k / 10;
            int gy = cr.y + cr.h * k / 10;
            fb_fill(&fb, gx - 1, cr.y + 4, 2, cr.h - 8, 0x332E567E);
            fb_fill(&fb, cr.x + 4, gy - 1, cr.w - 8, 2, 0x332E567E);
        }
    }

    Xc2ZoomProfile zp;
    xc2_zoom_profile_bucket(sp->zoom_bucket, &zp);
    if (sp->zoom_bucket) {
        static Xc2IndependentMarker markers[XC2_P417_MAX_MARKERS];
        XmMapFilter flt = spec_map_filter(sp);
        int nm = xc2_independent_markers(map, view_w, &flt, markers,
                                         XC2_P417_MAX_MARKERS);
        for (int i = 0; i < nm; ++i) {
            int entries = 0, chest_entries = 0, chest_open = 0;
            map_point_stats(sp, map, &flt, markers[i].pid,
                            &entries, &chest_entries, &chest_open);
            int selected = sp->popup_kind == 2 && sp->popup_pid == markers[i].pid;
            draw_single_marker(&fb, markers[i].ix, markers[i].iy, markers[i].category,
                               entries, chest_entries, chest_open, selected, &zp);
        }
    } else {
        int grid = zp.grid;
        MapCell *cells = g_map_cells;
        int total = 0;
        map_accumulate(sp, map, grid, cells, &total);
        for (int ci = 0; ci < grid * grid; ++ci) {
            if (cells[ci].count == 0) continue;
            float ax = cells[ci].sumx / (float)cells[ci].count;
            float ay = cells[ci].sumy / (float)cells[ci].count;
            int px, py;
            map_pct_to_img(view_w, mw, mh, ax, ay, &px, &py);
            int cx = ci % grid, cy = ci / grid;
            if (cells[ci].count == 1) {
                int selected = cells[ci].pid == sp->map_pid;
                draw_single_marker(&fb, px, py, cells[ci].cat, cells[ci].entries,
                                   cells[ci].chest_entries, cells[ci].chest_open,
                                   selected, &zp);
            } else {
                int selected_cluster = (sp->popup_kind == 2 && sp->popup_pid < 0 &&
                                        sp->popup_grid == grid &&
                                        sp->popup_cx == cx && sp->popup_cy == cy);
                int full_open = cells[ci].chest_entries > 0 &&
                                cells[ci].chest_entries == cells[ci].entries &&
                                cells[ci].chest_open == cells[ci].chest_entries;
                int rc = marker_px(32, zp.repz_x1000);
                fb_circle(&fb, px, py, rc, 0xE60A1424u);
                fb_ring(&fb, px, py, rc, marker_px(3, zp.repz_x1000),
                        selected_cluster ? C_GOLD :
                        (full_open ? 0xCC9AA8B5u : C_ACCENT));
                fb_circle(&fb, px, py, marker_px(26, zp.repz_x1000),
                          full_open ? 0xB04F6072u : 0xFF1D3C5C);
                char cnt[16];
                snprintf(cnt, sizeof(cnt), "%d", cells[ci].count);
                int tpx = marker_px(18, zp.repz_x1000);
                if (tpx < 8) tpx = 8;
                int tw = tx_width_px(cnt, tpx);
                tx_draw_px(&fb, px - tw / 2, py - tpx / 2, cnt,
                           full_open ? 0xFFE3EAF0u : 0xFFFFFFFFu, tpx);
                if (full_open) {
                    int br = marker_px(10, zp.repz_x1000);
                    int bx = px + rc - marker_px(4, zp.repz_x1000);
                    int by = py - rc + marker_px(4, zp.repz_x1000);
                    fb_circle(&fb, bx, by, br + marker_px(2, zp.repz_x1000),
                              0xF20A1424u);
                    fb_circle(&fb, bx, by, br, 0xFF4F6072u);
                    draw_check_icon(&fb, bx, by, marker_px(7, zp.repz_x1000),
                                    0xFFE3EAF0u, marker_px(2, zp.repz_x1000));
                }
            }
        }
        (void)total;
    }
    /* Experimental player marker: only on its validated UI map.  The coordinates in the key are
     * already presentation-debounced/rounded by xc2_p1.c, so the asset worker is not asked to
     * repaint this full map on every raw sample. */
    if (sp->p23_marker_valid && sp->p23_marker_map == map && bst == P4M_OK &&
        sp->p23_marker_xm >= 0 && sp->p23_marker_xm <= 100000 &&
        sp->p23_marker_ym >= 0 && sp->p23_marker_ym <= 100000) {
        int px, py;
        map_pct_to_img(view_w, mw, mh, (float)sp->p23_marker_xm * 0.001f,
                       (float)sp->p23_marker_ym * 0.001f, &px, &py);
        fb_circle(&fb, px, py, 58, 0xFF07111Fu);
        fb_ring(&fb, px, py, 52, 9, C_ACCENT);
        fb_fill(&fb, px - 70, py - 5, 140, 10, C_ACCENT);
        fb_fill(&fb, px - 5, py - 70, 10, 140, C_ACCENT);
        fb_circle(&fb, px, py, 23, 0xFF07111Fu);
        fb_circle(&fb, px, py, 15, C_GOLD);
    }
}

/* ---- fixed map-viewport overlay (not part of the pan_zoom picture: never scales/occludes) --- */
static void hint_pill(Xc2Fb *fb, int x, int y, int maxw, const char *text, uint32_t fg) {
    int tw = tx_width(text);
    int w = tw + 24;
    if (w > maxw) w = maxw;
    if (w < 24) w = 24;
    fb_round_rect(fb, x, y, w, 44, 12, 0xE60B1220u, C_LINE, 2);
    tx_draw_clip(fb, x + 12, y + 3, w - 24, text, fg);
}

static void draw_map_filter_panel(Xc2Fb *fb, const Xc2Spec *sp);
static void draw_map_table_popup(Xc2Fb *fb, const Xc2Spec *sp);

void xc2_render_hint(uint8_t *buf, const Xc2Spec *sp) {
    if (!buf) return;
    int view_w = xc2_map_view_w(sp ? sp->ui_w : 0);
    memset(buf, 0, (size_t)view_w * (size_t)XC2_MAP_H * 4u);
    if (!sp) return;
    Xc2Fb fb;
    fb.p = buf;
    fb.w = view_w;
    fb.h = XC2_MAP_H;
    int map = xm_map_id(sp->edition, sp->region, sp->floor);
    int mw = xm_map_width(map), mh = xm_map_height(map);
    XmMapFilter flt = spec_map_filter(sp);
    P4mImageView bv;
    int st = p4m_get_map(xm_map_key(map), mw, mh, &bv);
    const char *label;
    uint32_t fg;
    if (sp->p4_wait) {
        label = sp->p4_wait == 2 ? "地图未确认 · 旧底图/标点已清除"
                                 : "地图加载确认中 · 旧底图/标点已清除";
        fg = C_WARN;
    } else if (st == P4M_OK) {
        label = "xc2-local 底图 · 离线参考";
        fg = C_OK;
    } else {
        label = "底图不可用 · 已回退示意图";
        fg = C_WARN;
    }
    hint_pill(&fb, 10, 10, 500, label, fg);
    {
        const char *op = "拖动 · 双指缩放";
        int ow = tx_width(op) + 24;
        hint_pill(&fb, view_w - 10 - ow, 10, ow, op, C_DIM);
    }
    if (xm_map_point_count_ex(map, &flt) == 0) {
        const char *lt = sp->filter == 4 ? "标点已全部关闭" : "当前图层无标点";
        hint_pill(&fb, 10, 62, 420, lt, C_WARN);
    }
    if (sp->map_pid >= 0 && !sp->dd_group && sp->popup_kind == 0) {
        Xc2PointInfo pi;
        if (xm_point_get_ex(map, sp->map_pid, &flt, &pi)) {
            char nb[160];
            snprintf(nb, sizeof(nb), "选中：%s", xm_entry_name(pi.entry_id));
            hint_pill(&fb, 10, XC2_MAP_H - 104, 560, nb, C_GOLD);
        }
    }
    if (sp->dd_group)
        draw_map_filter_panel(&fb, sp);
    else if (sp->popup_kind)
        draw_map_table_popup(&fb, sp);
}

/* --------------------------------------------------------------------------------------------- */
/* P4.7 map controls: three different control silhouettes and three compact text sizes
 * (22px titles / 24px buttons / 18px auxiliary).  All drawing stays inside the rectangles
 * from xc2_app.h; click and state semantics remain in xc2_p1.c. */
static int small_text_y(int y, int h, int px) {
    int trim = px >= 24 ? 3 : 2;
    return y + (h - px) / 2 - trim;
}

/* 1) 资料范围: one shared tab frame, two equal large segments, selected segment solid. */
static void draw_segment_tab(Xc2Fb *fb, int x, int y, int w, int h,
                             const char *label, int active) {
    if (active) {
        fb_round_rect(fb, x + 1, y + 1, w - 2, h - 2, 14, C_SEG_ACTIVE_BG,
                      C_GRP_VERSION_BD, 1);
        tx_draw_center_px(fb, x + w / 2, small_text_y(y, h, 30), w - 12, label,
                          C_SEG_ACTIVE_FG, 30);
    } else {
        tx_draw_center_px(fb, x + w / 2, small_text_y(y, h, 30), w - 12, label,
                          C_SEG_IDLE_FG, 30);
    }
}

/* 3) 标点图层: 28px toolbar icons (outline idle / solid active) + 30px short labels.
 * Selected buttons get a solid icon and a bottom color bar; 清空 uses gray-red danger
 * colours.  Icon kind 0..4 corresponds to filter 0..4 exactly. */
static void draw_layer_icon(Xc2Fb *fb, int kind, int x, int y, uint32_t fg, uint32_t bg,
                            int solid) {
    if (kind == 0) { /* all: four-square grid */
        for (int i = 0; i < 4; ++i) {
            int px = x + (i % 2) * 15, py = y + (i / 2) * 15;
            if (solid) fb_round_rect(fb, px, py, 12, 12, 3, fg, fg, 0);
            else fb_round_rect(fb, px, py, 12, 12, 3, bg, fg, 3);
        }
    } else if (kind == 1) { /* enemies/salvage: hazard diamond */
        int cx = x + 14, cy = y + 14;
        if (solid) {
            fb_triangle(fb, cx, cy - 12, cx + 12, cy, cx, cy + 12, fg);
            fb_triangle(fb, cx, cy - 12, cx - 12, cy, cx, cy + 12, fg);
        } else {
            fb_line(fb, cx, cy - 12, cx + 12, cy, 3, fg);
            fb_line(fb, cx + 12, cy, cx, cy + 12, 3, fg);
            fb_line(fb, cx, cy + 12, cx - 12, cy, 3, fg);
            fb_line(fb, cx - 12, cy, cx, cy - 12, 3, fg);
        }
    } else if (kind == 2) { /* NPC: head + shoulders */
        int cx = x + 14, hy = y + 7;
        if (solid) {
            fb_circle(fb, cx, hy, 6, fg);
            fb_round_rect(fb, x + 4, y + 15, 20, 10, 5, fg, fg, 0);
        } else {
            fb_ring(fb, cx, hy, 6, 3, fg);
            fb_round_rect(fb, x + 4, y + 15, 20, 10, 5, bg, fg, 3);
        }
    } else if (kind == 3) { /* collection/treasure: chest */
        if (solid) {
            fb_round_rect(fb, x + 3, y + 8, 22, 15, 3, fg, fg, 0);
            fb_round_rect(fb, x + 11, y + 4, 6, 5, 1, fg, fg, 0);
            fb_line(fb, x + 4, y + 14, x + 24, y + 14, 2, bg);
        } else {
            fb_round_rect(fb, x + 3, y + 8, 22, 15, 3, bg, fg, 3);
            fb_round_rect(fb, x + 11, y + 4, 6, 4, 1, bg, fg, 2);
            fb_line(fb, x + 4, y + 14, x + 24, y + 14, 2, fg);
        }
    } else { /* clear: trash can, danger style */
        if (solid) {
            fb_round_rect(fb, x + 7, y + 8, 14, 16, 3, fg, fg, 0);
            fb_round_rect(fb, x + 5, y + 5, 18, 3, 1, fg, fg, 0);
            fb_round_rect(fb, x + 11, y + 3, 6, 3, 1, fg, fg, 0);
        } else {
            fb_round_rect(fb, x + 7, y + 8, 14, 16, 3, bg, fg, 3);
            fb_line(fb, x + 5, y + 5, x + 23, y + 5, 3, fg);
            fb_line(fb, x + 11, y + 2, x + 17, y + 2, 3, fg);
        }
    }
}

static void draw_toolbar_button(Xc2Fb *fb, int x, int y, int w, int h, int index,
                                const char *label, int active) {
    int danger = (index == 4);
    uint32_t bg = danger ? (active ? C_CHIP_DANGER_ACTIVE_BG : C_CHIP_DANGER_BG)
                         : (active ? C_CHIP_ACTIVE_BG : C_CHIP_BG);
    uint32_t border = danger ? (active ? C_CHIP_DANGER_ON : C_CHIP_DANGER_BD)
                             : (active ? C_GRP_LAYER_FG : C_GRP_LAYER_BD);
    uint32_t fg = danger ? C_CHIP_DANGER_FG : (active ? C_CHIP_ACTIVE_FG : C_CHIP_FG);
    uint32_t icon_fg = danger ? (active ? C_CHIP_DANGER_ON : C_CHIP_DANGER_BD)
                              : (active ? C_GRP_LAYER_FG : C_ICON_DIM);
    fb_round_rect(fb, x, y, w, h, 12, bg, border, active ? 2 : 1);
    int lw = tx_width_px(label, 30);
    int start = x + (w - (28 + 10 + lw)) / 2;
    draw_layer_icon(fb, index, start, y + (h - 28) / 2, icon_fg, bg, active);
    tx_draw_px(fb, start + 38, small_text_y(y, h, 30), label, fg, 30);
    if (active) {
        uint32_t bar = danger ? C_CHIP_DANGER_ON : C_GRP_LAYER_FG;
        fb_round_rect(fb, x + 18, y + h - 8, w - 36, 6, 3, bar, bar, 0);
    }
}

/* ---- P4.10 map overlay drawing (same geometry helpers as the tap handlers) ------------------ */
static void draw_map_filter_panel(Xc2Fb *fb, const Xc2Spec *sp) {
    int g = sp->dd_group;
    if (g != 1 && g != 3) return;
    int x, y, w, h;
    map_dropdown_rect(g, sp->ui_w, &x, &y, &w, &h);
    fb_round_rect(fb, x, y, w, h, 16, 0xFF0B1220u, C_GRP_LAYER_BD, 2);
    const char *title = g == 1 ? "敌人子筛选" : "采集/宝箱筛选";
    int n = xm_filter_option_count(g);
    uint32_t mask = g == 1 ? (uint32_t)sp->enemy_mask : (uint32_t)sp->collect_mask;
    char hdr[64];
    tx_draw_px(fb, x + 18, small_text_y(y, XC2_DD_HEAD_H, 26), title, C_GRP_LAYER_FG, 26);
    snprintf(hdr, sizeof(hdr), "已选 %d/%d", xm_filter_mask_count(g, mask), n);
    int hw = tx_width_px(hdr, 24);
    tx_draw_px(fb, x + w - 18 - hw, small_text_y(y, XC2_DD_HEAD_H, 24), hdr, C_DIM, 24);
    fb_line(fb, x + 1, y + XC2_DD_HEAD_H - 1, x + w - 2, y + XC2_DD_HEAD_H - 1, 1, C_LINE);
    for (int row = 0; row < n; ++row) {
        int rx, ry, rw, rh;
        map_dropdown_row_rect(row, g, sp->ui_w, &rx, &ry, &rw, &rh);
        int idx = row;
        uint32_t bit = xm_filter_option_bit(g, idx);
        int on = (mask & bit) != 0;
        const char *label = xm_filter_option_label(g, idx);
        uint32_t bg = on ? C_ACTIVE_BG : C_PANEL2;
        uint32_t bd = on ? C_ACTIVE_BD : C_LINE;
        fb_round_rect(fb, rx, ry + 2, rw, rh - 4, 10, bg, bd, 1);
        int cy = ry + (rh - 32) / 2;
        fb_round_rect(fb, rx + 16, cy, 32, 32, 8, C_CHIP_CHECK_BG,
                      on ? C_OK : C_LINE, 2);
        if (on) fb_round_rect(fb, rx + 24, cy + 8, 16, 16, 4, C_OK, C_OK, 0);
        tx_draw_clip_px(fb, rx + 64, small_text_y(ry, rh, 30), rw - 64 - 16, label,
                        on ? C_TEXT : C_CHIP_FG, 30);
    }
}

/* P4.15 final-reference palette.  Rarity colours are used only for item names
 * inside popup tables; no rarity wording is ever rendered. */
#define C_P415_BG            0xFF1B2A3Au
#define C_P415_BORDER        0xFF7890A4u
#define C_P415_COLLECT_TITLE 0xFF48E6D1u
#define C_P415_TEXT          0xFFF4F7FBu
#define C_P415_SUB           0xFFD7E2ECu
#define C_P415_CHEST_TITLE   0xFFF4C86Au
#define C_P415_REQ           0xFF9FB0C3u
#define C_P415_TABLE_BG      0xFF172330u
#define C_P415_TABLE_HEAD    0xFF26384Au
#define C_P415_TABLE_BORDER  0xFF5C6D7Du
#define C_P415_TABLE_GRID    0xFF536879u
#define C_P415_CLOSE_BG      0xFF26384Au
#define C_P415_WARN          0xFFFFB3A7u
#define C_RARITY_DEFAULT     0xFFF4F7FBu
#define C_RARITY_COMMON      0xFF8BE28Bu
#define C_RARITY_RARE        0xFF71D7FFu
#define C_RARITY_EPIC        0xFFD8B0FFu
#define C_RARITY_VALUABLE    0xFFFFD36Bu

static const char *const kP415CollectTitles[P415_TABLE_COLS] = {
    "数量", "道具", "概率", "道具", "概率", "道具", "概率", "道具", "概率"
};
static const char *const kP416ChestTitles[P415_CHEST_COLS] = {
    "掉落物", "数量", "场景技能等级要求", "出现条件", "标记打开"
};
static const char *const kP415OtherTitles[4] = {
    "类型", "名称", "地点/地区", "资料状态"
};

static uint32_t popup_rarity_color(int code) {
    switch (code) {
        case P415_RARITY_COMMON: return C_RARITY_COMMON;
        case P415_RARITY_RARE: return C_RARITY_RARE;
        case P415_RARITY_EPIC: return C_RARITY_EPIC;
        case P415_RARITY_VALUABLE: return C_RARITY_VALUABLE;
        default: return C_RARITY_DEFAULT;
    }
}

static uint32_t p415_state_color(int state) {
    if (state == 2) return C_RARITY_COMMON;
    if (state == 1) return C_RARITY_VALUABLE;
    return C_P415_WARN;
}

static int popup_utf8_count(const char *s) {
    int n = 0;
    if (!s) return 0;
    while (*s) {
        if (((unsigned char)*s & 0xC0u) != 0x80u) ++n;
        ++s;
    }
    return n;
}

static const char *popup_utf8_advance(const char *s, int chars) {
    if (!s) return "";
    while (*s && chars > 0) {
        ++s;
        while (((unsigned char)*s & 0xC0u) == 0x80u) ++s;
        --chars;
    }
    return s;
}

static int popup_split_half(const char *text, char *a, size_t acap,
                            char *b, size_t bcap) {
    int n = popup_utf8_count(text);
    if (n < 2 || !a || !b || acap < 2 || bcap < 2) return 0;
    const char *mid = popup_utf8_advance(text, n / 2);
    size_t j = 0;
    for (const char *p = text; p < mid && *p && j + 1 < acap; ++p) a[j++] = *p;
    a[j] = 0;
    j = 0;
    for (const char *p = mid; *p && j + 1 < bcap; ++p) b[j++] = *p;
    b[j] = 0;
    return a[0] && b[0];
}

static int popup_visible(int y, int h, int top, int bottom) {
    return y >= top && y + h <= bottom;
}

static void popup_fill_clip(Xc2Fb *fb, int x, int y, int w, int h,
                            uint32_t color, int top, int bottom) {
    int y0 = y < top ? top : y;
    int y1 = y + h > bottom ? bottom : y + h;
    if (y1 > y0 && w > 0) fb_fill(fb, x, y0, w, y1 - y0, color);
}

/* Draw one readable cell value.  Long item names shrink first, then wrap onto
 * two lines so the complete audited name is visible without a scroll. */
static void popup_text_at(Xc2Fb *fb, int x, int y, int w, int h,
                          const char *text, uint32_t color, int font,
                          int center, int min_font, int wrap) {
    if (!text || !text[0] || w <= 6 || h <= 4 || font <= 0) return;
    int avail = w - 8;
    if (avail < 4) avail = w - 2;
    int f = font;
    while (f > min_font && tx_width_px(text, f) > avail) --f;
    int tw = tx_width_px(text, f);
    if (tw <= avail) {
        int dx = center ? x + (w - tw) / 2 : x + 4;
        if (dx < x + 2) dx = x + 2;
        tx_draw_px(fb, dx, small_text_y(y, h, f), text, color, f);
        return;
    }
    if (wrap && h >= 2 * (f + 2)) {
        char a[160], b[160];
        if (popup_split_half(text, a, sizeof(a), b, sizeof(b))) {
            int f2 = f;
            while (f2 > 8 &&
                   (tx_width_px(a, f2) > avail || tx_width_px(b, f2) > avail))
                --f2;
            int lh = f2 + 2;
            int ty = y + (h - 2 * lh) / 2;
            int wa = tx_width_px(a, f2), wb = tx_width_px(b, f2);
            int ax = center ? x + (w - wa) / 2 : x + 4;
            int bx = center ? x + (w - wb) / 2 : x + 4;
            if (ax < x + 2) ax = x + 2;
            if (bx < x + 2) bx = x + 2;
            tx_draw_clip_px(fb, ax, ty, avail, a, color, f2);
            tx_draw_clip_px(fb, bx, ty + lh, avail, b, color, f2);
            return;
        }
    }
    int dx = x + 4;
    if (center) {
        dx = x + (w - tw) / 2;
        if (dx < x + 2) dx = x + 2;
    }
    tx_draw_clip_px(fb, dx, small_text_y(y, h, f), w - 4, text, color, f);
}

static void popup_draw_cell(Xc2Fb *fb, const P415Metrics *m, int tx, int ty,
                            int col, int cols, const char *text,
                            uint32_t color, int wrap) {
    int off = 0, w = 0;
    p415_col_span(m, col, cols, &off, &w);
    popup_text_at(fb, tx + off, ty, w, m->row_h, text, color, m->table_font,
                  1, 9, wrap);
}

static void popup_draw_grid(Xc2Fb *fb, const P415Metrics *m, int tx, int ty,
                            int rows, int cols, const char *const *titles,
                            int clip_top, int clip_bottom) {
    int tw = m->table_w;
    int hh = m->head_h, rh = m->row_h;
    if (rows < 1) rows = 1;
    int total_h = hh + rows * rh;
    popup_fill_clip(fb, tx, ty, tw, total_h, C_P415_TABLE_BG, clip_top, clip_bottom);
    popup_fill_clip(fb, tx, ty, tw, hh, C_P415_TABLE_HEAD, clip_top, clip_bottom);
    int y0 = ty < clip_top ? clip_top : ty;
    int y1 = ty + total_h > clip_bottom ? clip_bottom : ty + total_h;
    if (y1 > y0) {
        for (int c = 1; c < cols; ++c) {
            int off = 0, w = 0;
            p415_col_span(m, c, cols, &off, &w);
            fb_line(fb, tx + off, y0, tx + off, y1 - 1, 1, C_P415_TABLE_GRID);
        }
        fb_line(fb, tx, y0, tx, y1 - 1, 1, C_P415_TABLE_BORDER);
        fb_line(fb, tx + tw - 1, y0, tx + tw - 1, y1 - 1, 1, C_P415_TABLE_BORDER);
        if (ty >= y0 && ty < y1)
            fb_line(fb, tx, ty, tx + tw - 1, ty, 1, C_P415_TABLE_BORDER);
        if (ty + total_h - 1 >= y0 && ty + total_h - 1 < y1)
            fb_line(fb, tx, ty + total_h - 1, tx + tw - 1, ty + total_h - 1,
                    1, C_P415_TABLE_BORDER);
        if (ty + hh >= y0 && ty + hh < y1)
            fb_line(fb, tx, ty + hh, tx + tw - 1, ty + hh, 1, C_P415_TABLE_GRID);
    }
    if (titles && popup_visible(ty, hh, clip_top, clip_bottom)) {
        for (int c = 0; c < cols; ++c) {
            int off = 0, w = 0;
            p415_col_span(m, c, cols, &off, &w);
            popup_text_at(fb, tx + off, ty, w, hh, titles[c], C_P415_TEXT,
                          m->table_font, 1, 9, 0);
        }
    }
}

static void popup_flatten(char *dst, size_t cap, const char *src, int len) {
    size_t j = 0;
    if (!dst || cap == 0) return;
    if (!src || len <= 0) { dst[0] = 0; return; }
    for (int i = 0; i < len && j + 1 < cap; ++i) {
        char c = src[i];
        if (c == '\n' || c == '\r') {
            int already_sep = j > 0 && dst[j - 1] == ' ';
            if (j >= 3 && (unsigned char)dst[j - 3] == 0xEF &&
                (unsigned char)dst[j - 2] == 0xBC &&
                (unsigned char)dst[j - 1] == 0x9B)
                already_sep = 1;
            if (j > 0 && !already_sep && j + 3 < cap) {
                dst[j++] = (char)0xEF; dst[j++] = (char)0xBC; dst[j++] = (char)0x9B;
            }
        } else {
            dst[j++] = c;
        }
    }
    dst[j] = 0;
}

static void popup_collect_heading(Xc2Fb *fb, const P415Metrics *m, int tx,
                                  int y, int entry_id, int clip_top,
                                  int clip_bottom) {
    char label[96];
    p415_collect_label(entry_id, label, sizeof(label));
    if (popup_visible(y, m->sec_title_h, clip_top, clip_bottom))
        popup_text_at(fb, tx, y, m->table_w, m->sec_title_h, label,
                      C_P415_COLLECT_TITLE, m->sec_font, 0, 9, 0);
}

static void popup_draw_collect(Xc2Fb *fb, const P415Metrics *m, int tx,
                               int *yp, P415Section *sec, int clip_top,
                               int clip_bottom) {
    int y = *yp;
    popup_collect_heading(fb, m, tx, y, sec->entry_id, clip_top, clip_bottom);
    y += m->sec_title_h;
    int rows = p415_section_table_rows(sec);
    popup_draw_grid(fb, m, tx, y, rows, P415_TABLE_COLS, kP415CollectTitles,
                    clip_top, clip_bottom);
    int ry = y + m->head_h;
    P4mPointDetail d;
    int has = p4m_point_detail(sec->entry_id, &d) && d.kind == 1;
    for (int r = 0; r < rows; ++r) {
        if (popup_visible(ry, m->row_h, clip_top, clip_bottom)) {
            char qty[48];
            qty[0] = 0;
            int range_ok = has && d.min_qty > 0 && d.max_qty >= d.min_qty;
            if (has && (range_ok || d.item_count > 0)) {
                if (range_ok) snprintf(qty, sizeof(qty), "%d～%d", d.min_qty, d.max_qty);
                else snprintf(qty, sizeof(qty), "本地资料未收录");
            }
            popup_draw_cell(fb, m, tx, ry, 0, P415_TABLE_COLS, qty,
                            range_ok ? C_P415_TEXT : C_P415_WARN, 0);
            if (has && d.item_count <= 0 && r == 0) {
                popup_draw_cell(fb, m, tx, ry, 1, P415_TABLE_COLS,
                                "本地资料未收录", C_P415_WARN, 1);
            } else if (!has && r == 0) {
                popup_draw_cell(fb, m, tx, ry, 1, P415_TABLE_COLS,
                                "本地资料未收录", C_P415_WARN, 1);
            }
            for (int s = 0; s < P415_TABLE_PAIRS; ++s) {
                int idx = r * P415_TABLE_PAIRS + s;
                if (!has || idx >= d.item_count) continue;
                P4mPointItemView it;
                if (!p4m_point_item(&d, idx, &it)) continue;
                const char *name = it.name ? it.name : "";
                uint32_t ic = popup_rarity_color(p415_rarity_code(it.rarity));
                popup_draw_cell(fb, m, tx, ry, 1 + s * 2, P415_TABLE_COLS,
                                name, ic, 1);
                const char *chance = "本地资料未收录";
                uint32_t cc = C_P415_WARN;
                if (it.chance_len > 0 && it.chance) {
                    chance = it.chance;
                    cc = C_P415_TEXT;
                }
                popup_draw_cell(fb, m, tx, ry, 2 + s * 2, P415_TABLE_COLS,
                                chance, cc, 0);
            }
        }
        ry += m->row_h;
    }
    *yp = ry + m->gap;
}

static void popup_draw_chest_cell(Xc2Fb *fb, const P415Metrics *m, int tx, int ty,
                                  int col, const char *text, uint32_t color, int wrap) {
    int off = 0, w = 0;
    p415_chest_col_span(m, col, &off, &w);
    popup_text_at(fb, tx + off, ty, w, m->row_h, text, color, m->table_font,
                  1, 9, wrap);
}

/* P4.16 five-column chest grid.  Horizontal data-row separators stop after the
 * quantity column: skill requirement, condition and mark-open are one merged
 * chest-level cell each, not repeated on every drop row. */
static void popup_draw_chest_grid(Xc2Fb *fb, const P415Metrics *m, int tx, int ty,
                                  int rows, int clip_top, int clip_bottom) {
    int tw = m->table_w, hh = m->head_h, rh = m->row_h;
    if (rows < 1) rows = 1;
    int total_h = hh + rows * rh;
    popup_fill_clip(fb, tx, ty, tw, total_h, C_P415_TABLE_BG, clip_top, clip_bottom);
    popup_fill_clip(fb, tx, ty, tw, hh, C_P415_TABLE_HEAD, clip_top, clip_bottom);
    int y0 = ty < clip_top ? clip_top : ty;
    int y1 = ty + total_h > clip_bottom ? clip_bottom : ty + total_h;
    if (y1 > y0) {
        for (int c = 1; c < P415_CHEST_COLS; ++c) {
            int off = 0, w = 0;
            p415_chest_col_span(m, c, &off, &w);
            fb_line(fb, tx + off, y0, tx + off, y1 - 1, 1, C_P415_TABLE_GRID);
        }
        fb_line(fb, tx, y0, tx, y1 - 1, 1, C_P415_TABLE_BORDER);
        fb_line(fb, tx + tw - 1, y0, tx + tw - 1, y1 - 1, 1, C_P415_TABLE_BORDER);
        if (ty >= y0 && ty < y1)
            fb_line(fb, tx, ty, tx + tw - 1, ty, 1, C_P415_TABLE_BORDER);
        if (ty + total_h - 1 >= y0 && ty + total_h - 1 < y1)
            fb_line(fb, tx, ty + total_h - 1, tx + tw - 1, ty + total_h - 1,
                    1, C_P415_TABLE_BORDER);
        if (ty + hh >= y0 && ty + hh < y1)
            fb_line(fb, tx, ty + hh, tx + tw - 1, ty + hh, 1, C_P415_TABLE_GRID);
        int split = 0;
        p415_chest_col_span(m, 2, &split, 0);
        for (int r = 1; r < rows; ++r) {
            int ly = ty + hh + r * rh;
            if (ly >= y0 && ly < y1)
                fb_line(fb, tx, ly, tx + split, ly, 1, C_P415_TABLE_GRID);
        }
    }
    if (popup_visible(ty, hh, clip_top, clip_bottom)) {
        for (int c = 0; c < P415_CHEST_COLS; ++c) {
            int off = 0, w = 0;
            p415_chest_col_span(m, c, &off, &w);
            popup_text_at(fb, tx + off, ty, w, hh, kP416ChestTitles[c],
                          C_P415_TEXT, m->table_font, 1, 9, 0);
        }
    }
}

static void popup_draw_chest(Xc2Fb *fb, const P415Metrics *m, int tx,
                             int *yp, P415Section *sec, const Xc2Spec *sp,
                             int map, const char *loc, const char *region,
                             int clip_top, int clip_bottom) {
    int y = *yp;
    P4mPointDetail d;
    int has = p4m_point_detail(sec->entry_id, &d) && d.kind == 2;
    const char *name = xm_entry_name(sec->entry_id);
    if (!name) name = "";
    int slot = xc2_chest_lookup(xm_map_key(map), xm_map_floor(map), sec->pid,
                                sec->entry_id);
    int open = slot >= 0 && xc2_chest_slot_open(sp->chest_bits, slot);
    char heading[384];
    snprintf(heading, sizeof(heading), "宝箱 %s　地点：%s　地区：%s",
             name, loc, region);
    char status[192];
    if (slot < 0) {
        snprintf(status, sizeof(status), "手动标记：不可用 · 仅本地");
    } else {
        snprintf(status, sizeof(status), "手动标记：%s · %s · 仅本地，非游戏真实状态",
                 open ? "已打开" : "未打开",
                 sp->manual_saved ? "已保存" : "保存中…");
    }
    int sf = m->req_font;
    if (sf > 15) sf = 15;
    while (sf > 9 && tx_width_px(status, sf) > m->table_w * 54 / 100) --sf;
    int sw = tx_width_px(status, sf);
    int title_w = m->table_w - sw - 16;
    if (title_w < 100) title_w = m->table_w;
    if (popup_visible(y, m->sec_title_h, clip_top, clip_bottom)) {
        popup_text_at(fb, tx, y, title_w, m->sec_title_h, heading,
                      C_P415_CHEST_TITLE, m->chest_title_font, 0, 8, 0);
        if (title_w < m->table_w) {
            uint32_t sc = slot < 0 ? C_WARN : (open ? 0xFF9DDEC2u : 0xFFAFC0D3u);
            tx_draw_px(fb, tx + m->table_w - sw,
                       small_text_y(y, m->sec_title_h, sf), status, sc, sf);
        }
    }
    y += m->sec_title_h;
    int rows = p415_section_table_rows(sec);
    int grid_y = y;
    int total_h = m->head_h + rows * m->row_h;
    popup_draw_chest_grid(fb, m, tx, grid_y, rows, clip_top, clip_bottom);

    char req[384];
    char cond[384];
    char body[256];
    if (!has || !d.needs_present) {
        snprintf(req, sizeof(req), "本地资料未收录");
    } else if (d.needs_len <= 0) {
        snprintf(req, sizeof(req), "无");
    } else {
        popup_flatten(body, sizeof(body), d.needs, d.needs_len);
        snprintf(req, sizeof(req), "%s", body);
    }
    if (!has || !d.when_present) {
        snprintf(cond, sizeof(cond), "本地资料未收录");
    } else if (d.when_len <= 0) {
        snprintf(cond, sizeof(cond), "无");
    } else {
        popup_flatten(body, sizeof(body), d.when, d.when_len);
        snprintf(cond, sizeof(cond), "%s", body);
    }

    int body_y = grid_y + m->head_h;
    int body_h = rows * m->row_h;
    P415ChestRow cr[P415_CHEST_MAX_ROWS];
    int nr = p415_chest_rows(sec->entry_id, cr, P415_CHEST_MAX_ROWS);
    for (int r = 0; r < rows; ++r) {
        int ry = body_y + r * m->row_h;
        if (!popup_visible(ry, m->row_h, clip_top, clip_bottom)) continue;
        if (nr <= 0) {
            if (r == 0)
                popup_draw_chest_cell(fb, m, tx, ry, 0,
                                      has ? "无掉落物" : "本地资料未收录",
                                      has ? C_P415_TEXT : C_P415_WARN, 1);
        } else if (r < nr) {
            popup_draw_chest_cell(fb, m, tx, ry, 1,
                                  cr[r].qty ? cr[r].qty : "", C_P415_TEXT, 0);
            P4mPointItemView *it = &cr[r].item;
            const char *iname = it->name ? it->name : "";
            uint32_t ic = popup_rarity_color(p415_rarity_code(it->rarity));
            popup_draw_chest_cell(fb, m, tx, ry, 0, iname, ic, 1);
        }
    }
    /* Skill, condition and mark-open are chest-level fields: each is drawn
     * once in its merged column cell, never once per drop row. */
    if (popup_visible(body_y, body_h, clip_top, clip_bottom)) {
        int off = 0, w = 0;
        p415_chest_col_span(m, 2, &off, &w);
        popup_text_at(fb, tx + off, body_y, w, body_h, req, C_P415_REQ,
                      m->req_font, 1, 8, 1);
        p415_chest_col_span(m, 3, &off, &w);
        popup_text_at(fb, tx + off, body_y, w, body_h, cond, C_P415_REQ,
                      m->req_font, 1, 8, 1);
        p415_chest_col_span(m, 4, &off, &w);
        int bx = tx + off + 7, bw = w - 14;
        int bh = body_h - 14;
        if (bh > 38) bh = 38;
        if (bh < 22) bh = 22;
        if (bh > body_h - 4) bh = body_h - 4;
        if (bh < 8) bh = 8;
        int by = body_y + (body_h - bh) / 2;
        uint32_t fill = slot < 0 ? 0xFF223447u : (open ? 0xFF355D4Au : 0xFF2D4A60u);
        uint32_t border = slot < 0 ? C_LINE : (open ? 0xFF6AA587u : C_P415_BORDER);
        uint32_t fg = slot < 0 ? 0xFF6E7F96u :
                      (open ? 0xFFE1F4E9u : C_P415_TEXT);
        const char *label = slot < 0 ? "不可用" : (open ? "取消标记" : "标记打开");
        int lf = 16;
        while (lf > 11 && tx_width_px(label, lf) > bw - 8) --lf;
        fb_round_rect(fb, bx, by, bw, bh, 8, fill, border, 2);
        tx_draw_center_px(fb, bx + bw / 2,
                          by + (bh - lf) / 2 - 2, bw - 8, label, fg, lf);
    }
    *yp = grid_y + total_h + m->gap;
}

static void popup_draw_other(Xc2Fb *fb, const P415Metrics *m, int tx,
                             int *yp, P415Section *sections, int n,
                             int other_count, const char *loc, const char *region,
                             int clip_top, int clip_bottom) {
    if (other_count <= 0) return;
    int y = *yp;
    if (popup_visible(y, m->sec_title_h, clip_top, clip_bottom))
        popup_text_at(fb, tx, y, m->table_w, m->sec_title_h, "其他条目",
                      C_P415_SUB, m->sec_font, 0, 8, 0);
    y += m->sec_title_h;
    popup_draw_grid(fb, m, tx, y, other_count, 4, kP415OtherTitles,
                    clip_top, clip_bottom);
    int ry = y + m->head_h;
    char area[160];
    snprintf(area, sizeof(area), "%s / %s", loc, region);
    for (int i = 0; i < n; ++i) {
        if (sections[i].kind != P415_SECTION_OTHER) continue;
        if (popup_visible(ry, m->row_h, clip_top, clip_bottom)) {
            char type_label[96];
            p415_entry_type_label(sections[i].entry_id, sections[i].category,
                                  type_label, sizeof(type_label));
            const char *name = xm_entry_name(sections[i].entry_id);
            if (!name) name = "";
            int st = p415_entry_state(sections[i].entry_id, sections[i].category);
            popup_draw_cell(fb, m, tx, ry, 0, 4, type_label, C_P415_TEXT, 1);
            popup_draw_cell(fb, m, tx, ry, 1, 4, name, C_P415_TEXT, 1);
            popup_draw_cell(fb, m, tx, ry, 2, 4, area, C_P415_TEXT, 1);
            popup_draw_cell(fb, m, tx, ry, 3, 4, p415_state_label(st),
                            p415_state_color(st), 1);
        }
        ry += m->row_h;
    }
}

static void draw_map_table_popup(Xc2Fb *fb, const Xc2Spec *sp) {
    if (sp->popup_kind == 0) return;
    int map = xm_map_id(sp->edition, sp->region, sp->floor);
    XmMapFilter flt = spec_map_filter(sp);
    P415Section sections[P415_TABLE_MAX_SECTIONS];
    P415Summary sum;
    int got;
    if (sp->popup_pid >= 0) {
        got = p415_layout_point(map, sp->popup_pid, &flt, sections,
                                P415_TABLE_MAX_SECTIONS, &sum);
    } else {
        got = p415_layout_grid(map, 16, sp->popup_cx, sp->popup_cy, &flt,
                               sections, P415_TABLE_MAX_SECTIONS, &sum);
    }
    if (got <= 0 || sum.total_entries <= 0) return;
    P415Metrics met;
    p415_metrics(sp->ui_w, &sum, &met);
    int total_h = met.popup_h;
    int px, py, pw, ph;
    map_multi_popup_rect(sp->ui_w, met.popup_w, total_h, &px, &py, &pw, &ph);
    fb_round_rect(fb, px, py, pw, ph, 18, C_P415_BG, C_P415_BORDER, 2);
    int tx = px + met.pad_x;
    int clip_top = py + met.pad_y;
    int clip_bottom = py + met.popup_h - met.pad_y;
    int off = sp->popup_off;
    if (off < 0) off = 0;
    if (off > met.scroll_limit) off = met.scroll_limit;
    int y = clip_top - off;
    const char *loc = xm_region_map_label(sp->edition, sp->region, sp->floor);
    if (!loc || !loc[0]) loc = xm_map_title(map);
    if (!loc) loc = "";
    const char *region = xm_region_name(sp->edition, sp->region);
    if (!region || !region[0]) region = "";
    int close_x, close_y, close_w, close_h;
    p415_close_rect(&met, px, py, &close_x, &close_y, &close_w, &close_h);
    int title_w = met.table_w - close_w - 12;
    if (title_w < 80) title_w = 80;
    if (sum.collect > 0) {
        char title[256];
        snprintf(title, sizeof(title), "采集点　地点：%s　地区：%s", loc, region);
        if (popup_visible(y, met.top_bar, clip_top, clip_bottom))
            popup_text_at(fb, tx, y, title_w, met.top_bar, title,
                          C_P415_COLLECT_TITLE, met.title_font, 0, 9, 0);
        y += met.top_bar;
        if (met.subtitle_h > 0 && popup_visible(y, met.subtitle_h, clip_top, clip_bottom))
            popup_text_at(fb, tx, y, met.table_w, met.subtitle_h,
                          "每个采集类型独立表格，九列固定网格",
                          C_P415_SUB, met.subtitle_font, 0, 8, 0);
        y += met.subtitle_h;
        for (int i = 0; i < got; ++i)
            if (sections[i].kind == P415_SECTION_COLLECT)
                popup_draw_collect(fb, &met, tx, &y, &sections[i], clip_top, clip_bottom);
    } else {
        y += met.top_bar;
    }
    for (int i = 0; i < got; ++i)
        if (sections[i].kind == P415_SECTION_CHEST)
            popup_draw_chest(fb, &met, tx, &y, &sections[i], sp, map, loc,
                             region, clip_top, clip_bottom);
    popup_draw_other(fb, &met, tx, &y, sections, got, sum.other, loc, region,
                     clip_top, clip_bottom);
    /* Close is fixed above scrolled content. */
    fb_round_rect(fb, close_x, close_y, close_w, close_h, 8,
                  C_P415_CLOSE_BG, C_P415_BORDER, 1);
    popup_text_at(fb, close_x, close_y, close_w, close_h, "关闭",
                  C_P415_TEXT, met.close_font, 1, 8, 0);
}

/* Current map selection summary.  It uses the same context as marker rendering
 * so the point count is the actual visible point count on this map. */
static void summary_append(char *out, size_t cap, const char *s) {
    size_t n = strlen(out);
    size_t m = strlen(s);
    if (n + 1 >= cap) return;
    if (m > cap - 1 - n) m = cap - 1 - n;
    memcpy(out + n, s, m);
    out[n + m] = 0;
}
static void map_filter_summary(int g, uint32_t mask, const char *none_label,
                               const char *all_label, char *out, size_t cap) {
    int n = xm_filter_option_count(g);
    int sel = 0;
    for (int i = 0; i < n; ++i)
        if (mask & xm_filter_option_bit(g, i)) ++sel;
    out[0] = 0;
    if (sel == 0) { summary_append(out, cap, none_label); return; }
    if (sel == n) { summary_append(out, cap, all_label); return; }
    int shown = 0;
    int want = sel > 2 ? 2 : sel;
    for (int i = 0; i < n && shown < want; ++i) {
        if (!(mask & xm_filter_option_bit(g, i))) continue;
        if (shown > 0) summary_append(out, cap, "、");
        const char *label = (g == 3 && i == 6) ? "未标注" : xm_filter_option_label(g, i);
        summary_append(out, cap, label);
        ++shown;
    }
    if (sel > shown) {
        char tail[32];
        snprintf(tail, sizeof(tail), "等%d项", sel);
        summary_append(out, cap, tail);
    }
}
static void __attribute__((unused)) build_map_summary(const Xc2Spec *sp, int map, char *out, size_t cap) {
    XmMapFilter flt = spec_map_filter(sp);
    int count = xm_map_point_count_ex(map, &flt);
    out[0] = 0;
    if (sp->filter == 4) {
        snprintf(out, cap, "清空 · 0 点");
        return;
    }
    if (sp->filter == 0 || sp->filter < 0 || sp->filter > 4) {
        snprintf(out, cap, "全部 · %d 点", count);
        return;
    }
    char sel[160] = "";
    if (sp->filter == 1) {
        uint32_t emask = (uint32_t)sp->enemy_mask;
        int enemy_selected = xm_filter_mask_count(1, emask);
        if (enemy_selected == 0) {
            summary_append(sel, sizeof(sel), "仅打捞点");
        } else if (enemy_selected >= 2) {
            summary_append(sel, sizeof(sel), "全部（含打捞点）");
        } else {
            map_filter_summary(1, emask, "未选敌人", "普通/珍稀", sel, sizeof(sel));
            summary_append(sel, sizeof(sel), " + 打捞点");
        }
        snprintf(out, cap, "敌人/打捞点：%s · %d 点", sel, count);
    } else if (sp->filter == 2) {
        snprintf(out, cap, "NPC · %d 点", count);
    } else {
        map_filter_summary(3, (uint32_t)sp->collect_mask, "未选任何类别", "全部类型（含宝箱）",
                           sel, sizeof(sel));
        snprintf(out, cap, "采集/宝箱：%s · %d 点", sel, count);
    }
}

/* --------------------------------------------------------------------------------------------- */
static void render_map_ui(Xc2Fb *fb, const Xc2Spec *sp) {
    int ed = sp->edition, r = sp->region, f = sp->floor;
    int x, y, w, h;
    int W = xc2_ui_width(sp);
    int gx, gy, gw, gh;
    int map = xm_map_id(ed, r, f);
    int nfloor = xm_region_map_count(ed, r);
    char buf[256];

    /* P4.12 top controls: restored verbatim (no P4.13 redesign or enlargement). */
    map_group_version_rect(&gx, &gy, &gw, &gh);
    fb_round_rect(fb, gx, gy, gw, gh, 12, C_GRP_VERSION_BG, C_GRP_VERSION_BD, 2);
    tx_draw_px(fb, gx + 10, gy, "资料范围", C_GRP_VERSION_FG, 26);
    map_group_layer_rect(W, &gx, &gy, &gw, &gh);
    fb_round_rect(fb, gx, gy, gw, gh, 12, C_GRP_LAYER_BG, C_GRP_LAYER_BD, 2);
    tx_draw_px(fb, gx + 10, gy, "标点图层", C_GRP_LAYER_FG, 26);
    fb_round_rect(fb, 16, 122, 314, 64, 16, C_SEG_TRACK_BG, C_SEG_TRACK_BD, 2);
    for (int i = 0; i < 2; ++i) {
        map_ed_rect(i, &x, &y, &w, &h);
        draw_segment_tab(fb, x, y, w, h, xm_edition_name(i), sp->edition == i);
    }
    fb_line(fb, 173, 130, 173, 178, 1, C_SEG_TRACK_BD);
    static const char *layer_names[5] = {"全部", "敌人", "NPC", "采集", "清空"};
    for (int i = 0; i < 5; ++i) {
        map_filter_rect(i, W, &x, &y, &w, &h);
        draw_toolbar_button(fb, x, y, w, h, i, layer_names[i], sp->filter == i);
    }

    /* P4.13 bottom-only three-column controls: equal height, the middle and
     * right columns keep their 338 logical width, and all remaining width goes
     * to the left quick-layer column.  The map viewport above is untouched. */
    map_group_map_rect(W, &gx, &gy, &gw, &gh);
    fb_round_rect(fb, gx, gy, gw, gh, 12, C_GRP_MAP_BG, C_GRP_MAP_BD, 2);
    int tx, ty, tw, th, ax, ay, aw, ah;
    map_bottom_left_rect(W, &x, &y, &w, &h);
    fb_round_rect(fb, x, y, w, h, 16, 0xFF303647u, 0xFF9BA8D7u, 2);
    map_bottom_track_rect(W, &tx, &ty, &tw, &th);
    fb_round_rect(fb, tx, ty, tw, th, 16, 0xFF3D4962u, 0xFF3D4962u, 0);
    for (int side = 0; side < 2; ++side) {
        int enabled = side == 0 ? f > 0 : f < nfloor - 1;
        map_bottom_arrow_rect(W, side, &ax, &ay, &aw, &ah);
        fb_round_rect(fb, ax, ay, aw, ah, 16,
                      enabled ? 0xFF4B5B78u : 0xFF39465Fu, 0xFF4B5B78u, 0);
        tx_draw_center_px(fb, ax + aw / 2, small_text_y(ay, ah, 40), aw - 8,
                          side == 0 ? "《" : "》",
                          enabled ? 0xFFFFFFFFu : 0xFF7C8AA5u, 40);
    }
    snprintf(buf, sizeof(buf), "%s", xm_map_title(map));
    int label_max = tw - 2 * 108 - 12;
    int label_w = tx_width_px(buf, 28);
    if (label_w > label_max) label_w = label_max;
    if (label_w < 24) label_w = 24;
    tx_draw_clip_px(fb, tx + tw / 2 - label_w / 2, small_text_y(ty, th, 28),
                    label_w, buf, 0xFFFFFFFFu, 28);

    map_bottom_map_rect(W, &x, &y, &w, &h);
    fb_round_rect(fb, x, y, w, h, 16, 0xFF2B3F4Du, 0xFF78BCE8u, 2);
    snprintf(buf, sizeof(buf), "地图选择   %s", xm_region_name(ed, r));
    tx_draw_clip_px(fb, x + 24, small_text_y(y, h, 25), w - 78, buf, 0xFFFFFFFFu, 25);
    int chx = x + w - 34, chy = y + h / 2;
    fb_line(fb, chx - 8, chy - 4, chx, chy + 5, 2, 0xFFFFFFFFu);
    fb_line(fb, chx, chy + 5, chx + 8, chy - 4, 2, 0xFFFFFFFFu);

    map_bottom_floor_rect(W, &x, &y, &w, &h);
    fb_round_rect(fb, x, y, w, h, 16, 0xFF473B2Eu, 0xFFE2B46Bu, 2);
    snprintf(buf, sizeof(buf), "楼层选择   %s", xm_region_map_label(ed, r, f));
    tx_draw_clip_px(fb, x + 24, small_text_y(y, h, 25), w - 78, buf, 0xFFFFFFFFu, 25);
    chx = x + w - 34;
    chy = y + h / 2;
    fb_line(fb, chx - 8, chy - 4, chx, chy + 5, 2, 0xFFFFFFFFu);
    fb_line(fb, chx, chy + 5, chx + 8, chy - 4, 2, 0xFFFFFFFFu);
}

/* --------------------------------------------------------------------------------------------- */
static void render_book(Xc2Fb *fb, const Xc2Spec *sp) {
    int x, y, w, h;
    int W = xc2_ui_width(sp);
    int dx = W - XC2_W;
    for (int i = 0; i < 2; ++i) {
        book_ed_rect(i, &x, &y, &w, &h);
        draw_button(fb, x, y, w, h, xm_edition_name(i), sp->book_edition == i);
    }
    book_search_rect(&x, &y, &w, &h);
    fb_round_rect(fb, x, y, w, h, 10, 0xFF0C1829u, sp->query[0] ? C_ACTIVE_BD : C_BTN_BD, 2);
    if (sp->query[0])
        tx_draw_clip(fb, x + 14, y + (h - 38) / 2, w - 28, sp->query, C_TEXT);
    else
        tx_draw_clip(fb, x + 14, y + (h - 38) / 2, w - 28, "拼音 / 名称 / 编号搜索", C_DIM);
    book_clear_rect(&x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "清空", 0, sp->query[0] != 0);
    book_group_rect(&x, &y, &w, &h);
    w += dx;
    char label[96];
    snprintf(label, sizeof(label), "分类：%s",
             sp->book_group >= 0 ? xm_group_name(sp->book_edition, sp->book_group) : "全部");
    draw_button(fb, x, y, w, h, label, sp->book_group >= 0);

    int ids[XC2_BOOK_ROWS];
    int total = 0;
    int got = xm_search_page(sp->query, sp->book_edition, sp->book_group, sp->book_off,
                             XC2_BOOK_ROWS, ids, &total);
    int pages = (total + XC2_BOOK_ROWS - 1) / XC2_BOOK_ROWS;
    if (pages < 1) pages = 1;
    int page = sp->book_off / XC2_BOOK_ROWS + 1;
    char info[128];
    snprintf(info, sizeof(info), "找到 %d 条 · 第 %d/%d 页", total, page, pages);
    book_home_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回首页", 0);
    tx_draw(fb, 184, 170, info, C_DIM);
    if (p4l_count() > 0) {
        char lc[64];
        snprintf(lc, sizeof(lc), "xc2-local 本地资料 %d 条", p4l_count());
        tx_draw_clip(fb, W - 390, 170, 360, lc, C_OK);
    }
    if (total == 0) {
        tx_draw_center(fb, W / 2, 380, W - 240, "没有匹配的条目", C_TEXT);
        tx_draw_center(fb, W / 2, 440, W - 240, "可以换一个拼音首字母，或点「清空」浏览全部", C_DIM);
    }
    for (int i = 0; i < XC2_BOOK_ROWS; ++i) {
        int id = i < got ? ids[i] : 0;
        if (!id) continue;
        book_row_rect(i, &x, &y, &w, &h);
        w = W - 32;
        fb_round_rect(fb, x, y, w, h, 10, C_PANEL2, C_LINE, 1);
        Xc2EntryInfo ei;
        const char *grp = xm_entry_group(id);
        int gw = tx_width(grp);
        if (gw > 0) {
            tx_draw(fb, x + w - 16 - gw, y + 16, grp, C_GOLD);
        }
        if (!xm_entry_info(id, &ei) || !grp) { /* still show name */ }
        tx_draw_clip(fb, x + 18, y + 16, w - 40 - gw - 24, xm_entry_name(id), C_TEXT);
    }
    book_pager_prev_rect(&x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "上页", 0, page > 1);
    book_pager_next_rect(&x, &y, &w, &h);
    x = W - 166;
    draw_button_ext(fb, x, y, w, h, "下页", 0, page < pages);
    snprintf(label, sizeof(label), "第 %d/%d 页", page, pages);
    tx_draw_center(fb, W / 2, 1006, 300, label, C_TEXT);
}

/* --------------------------------------------------------------------------------------------- */
/* P4.18 docs-only visuals: region pickers for bucket 2 (enemies) and 5 (NPC),
 * and the docs-side chest collection/detail popup.  None of this changes the
 * map renderer, map filters, map popup, or map state. */
#define C18_INFO      0xFF142338u
#define C18_RARE_BG   0xFF3A2A20u
#define C18_RARE_BD   0xFFD29A54u
#define C18_RARE_FG   0xFFFFD7A8u
#define C18_NORMAL_BG 0xFF1A2D43u
#define C18_NORMAL_BD 0xFF36506Bu
#define C18_OPEN_BG   0xFF1F3A3Au
#define C18_OPEN_BD   0xFF4E8B80u
#define C18_OPEN_FG   0xFF9FE0D2u
#define C18_HEAD_BG   0xFF1D3A5Cu
#define C18_TABLE_BG  0xFF172330u
#define C18_TABLE_BD  0xFF3A5572u
#define C18_ROW_BD    0xFF344A64u
#define C18_OVERLAY   0xCC060C16u
#define C18_POPUP_BD  0xFF426184u

static void ui_chip(Xc2Fb *fb, int x, int y, int w, int h, const char *label,
                    uint32_t fill, uint32_t border, uint32_t fg, int px) {
    fb_round_rect(fb, x, y, w, h, 10, fill, border, 2);
    tx_draw_center_px(fb, x + w / 2, small_text_y(y, h, px), w - 12, label, fg, px);
}

static int ui_utf8_len(unsigned char c) {
    return c < 0x80u ? 1 : (c < 0xE0u ? 2 : (c < 0xF0u ? 3 : 4));
}

/* Wrap to pixel width using the scaled PFI1 glyphs.  fb==NULL counts lines. */
static int ui_wrap_px(Xc2Fb *fb, int x, int y, int maxw, int max_lines, int line_h,
                      const char *text, uint32_t argb, int px) {
    const unsigned char *p = (const unsigned char *)(text ? text : "");
    char buf[512];
    int line = 0, ly = y;
    if (maxw <= 0 || px <= 0 || max_lines <= 0) return 0;
    if (line_h <= 0) line_h = (px * 34 + 16) / 32;
    while (*p && line < max_lines) {
        if (*p == '\r') { ++p; continue; }
        if (*p == '\n') { ++p; ++line; ly += line_h; continue; }
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) break;
        if (*p == '\n' || *p == '\r') continue;
        const unsigned char *start = p, *q = p;
        int len = 0;
        while (*q && *q != '\n' && *q != '\r') {
            int n = ui_utf8_len(*q);
            if ((size_t)len + (size_t)n >= sizeof(buf)) break;
            memcpy(buf, start, (size_t)len);
            memcpy(buf + len, q, (size_t)n);
            buf[len + n] = 0;
            if (len > 0 && tx_width_px(buf, px) > maxw) break;
            len += n;
            q += n;
        }
        if (q == start) {
            int n = ui_utf8_len(*p);
            if (n > (int)sizeof(buf) - 1) n = 1;
            len = n;
            q = start + n;
        }
        memcpy(buf, start, (size_t)len);
        buf[len] = 0;
        if (fb) tx_draw_px(fb, x, ly, buf, argb, px);
        p = q;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p == '\r') ++p;
        if (*p == '\n') ++p;
        ++line;
        ly += line_h;
    }
    return line;
}

static int ui_wrap_count_px(const char *text, int maxw, int px) {
    /* Same measurement as d18_chest_detail_body_h(); tap geometry uses the
     * helper result so the button must land inside the drawn mode. */
    return d18_wrap_count_px(text, maxw, px);
}

static void doc18_draw_back_search(Xc2Fb *fb, int W, const char *title) {
    int x, y, w, h;
    doc18_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回", 0);
    doc18_search_rect(W, &x, &y, &w, &h);
    int maxw = x - 158 - 16;
    tx_draw_clip(fb, 158, 116, maxw > 80 ? maxw : 80, title, C_TEXT);
}

static void render_doc18_area_picker(Xc2Fb *fb, const Xc2Spec *sp, int bucket) {
    int W = xc2_ui_width(sp), x, y, w, h;
    doc18_draw_back_search(fb, W, bucket == 2 ? "敌人 · 地区" : "NPC · 地区");
    doc18_search_rect(W, &x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "搜索", 0);
    if (p4d_state() != 1) {
        tx_draw_center(fb, W / 2, 430, W - 180, "本地分类索引不可用", C_WARN);
        return;
    }
    int ng = p4d_area_group_count(bucket);
    int start = sp->doc_area_off;
    if (start < 0 || start >= ng) start = 0;
    char buf[256];
    for (int i = 0; i < 12; ++i) {
        int gi = start + i;
        if (gi >= ng) break;
        doc18_region_tile_rect(i, W, &x, &y, &w, &h);
        fb_round_rect(fb, x, y, w, h, 14, C_PANEL2, C_LINE, 2);
        tx_draw_clip(fb, x + 20, y + 20, w - 64, p4d_area_group_name(bucket, gi), C_TEXT);
        snprintf(buf, sizeof(buf), "%d 条", p4d_area_group_total(bucket, gi));
        tx_draw(fb, x + 20, y + 70, buf, C_GOLD);
        tx_draw(fb, x + w - 42, y + 24, ">", C_ACCENT);
    }
    int has_un = ng > 0 &&
                 strcmp(p4d_area_group_name(bucket, ng - 1), "未标注地区") == 0;
    int labeled = ng - has_un;
    fb_round_rect(fb, 24, 770, W - 48, 120, 12, C18_INFO, C_LINE, 2);
    if (bucket == 2) {
        snprintf(buf, sizeof(buf),
                 "地区来自源 area：%d 个有值地区 + %s；共 %d 个入口。",
                 labeled, has_un ? "未标注地区" : "0 个未标注", ng);
        tx_draw_clip_px(fb, 44, 786, W - 88, buf, C_TEXT, 26);
        tx_draw_clip_px(fb, 44, 822, W - 88,
                        "选中地区后再按普通 / 稀有页签浏览；普通 = 非稀有，稀有 = 源分类「珍稀种」。",
                        C_DIM, 26);
        tx_draw_clip_px(fb, 44, 858, W - 88,
                        "本页只做资料分类；不在地图筛选里新增或同步任何控件。", C_DIM, 26);
    } else {
        snprintf(buf, sizeof(buf),
                 "地区来自源 area：%d 个有值地区 + %s；共 %d 个入口。",
                 labeled, has_un ? "未标注地区" : "0 个未标注", ng);
        tx_draw_clip_px(fb, 44, 786, W - 88, buf, C_TEXT, 26);
        tx_draw_clip_px(fb, 44, 822, W - 88,
                        "选中地区后进入 NPC 列表；人种来自源正文「性别 · 人种」，仅作资料标签。",
                        C_DIM, 26);
        tx_draw_clip_px(fb, 44, 858, W - 88,
                        "NPC 只做资料分类；不新增地图复选框，不改变地图筛选。", C_DIM, 26);
    }
    int pages = (ng + 11) / 12;
    if (pages < 1) pages = 1;
    int page = start / 12 + 1;
    doc18_prev_rect(&x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "上一页", 0, page > 1);
    doc18_next_rect(W, &x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "下一页", 0, page < pages);
    snprintf(buf, sizeof(buf), "第 %d / %d 页 · 共 %d 个入口", page, pages, ng);
    tx_draw_center(fb, W / 2, 974, 460, buf, C_TEXT);
}

static void render_doc18_area_list(Xc2Fb *fb, const Xc2Spec *sp, int bucket) {
    int W = xc2_ui_width(sp), x, y, w, h;
    int area = sp->doc_area;
    char title[256], buf[512];
    const char *aname = p4d_area_group_name(bucket, area);
    snprintf(title, sizeof(title), "%s · %s", bucket == 2 ? "敌人" : "NPC", aname);
    doc18_draw_back_search(fb, W, title);
    doc18_search_rect(W, &x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "搜索", 0);

    doc18_region_pick_rect(&x, &y, &w, &h);
    fb_round_rect(fb, x, y, w, h, 10, C_BTN, C_BTN_BD, 2);
    tx_draw_center_px(fb, x + w / 2, small_text_y(y, h, 26), w - 16,
                      p4d_area_group_name(bucket, area), C_TEXT, 26);
    int kind = bucket == 2 ? (sp->doc_tab ? 1 : 0) : 0;
    if (bucket == 2) {
        for (int k = 0; k < 2; ++k) {
            doc18_type_tab_rect(k, &x, &y, &w, &h);
            snprintf(buf, sizeof(buf), "%s %d", k ? "稀有" : "普通",
                     p4d_area_group_kind_total(bucket, area, k));
            draw_button(fb, x, y, w, h, buf, kind == k);
        }
        if (kind > 1) kind = 0;
    }
    int total = p4d_area_list_total(bucket, area, kind);
    int pages = (total + 6) / 7;
    if (pages < 1) pages = 1;
    int off = sp->doc_off;
    if (off < 0) off = 0;
    if (off >= pages * 7) off = (pages - 1) * 7;
    P4dEntry rows[7];
    int got = p4d_area_list_page(bucket, area, kind, off, 7, rows, &total);
    pages = (total + 6) / 7;
    if (pages < 1) pages = 1;
    for (int i = 0; i < 7; ++i) {
        if (i >= got) break;
        doc18_list_row_rect(i, W, &x, &y, &w, &h);
        fb_round_rect(fb, x, y, w, h, 12, C_PANEL2, C_LINE, 2);
        int rare = bucket == 2 && strcmp(rows[i].sub, "珍稀种") == 0;
        const char *label = rows[i].sub[0] ? rows[i].sub : "未标注";
        if (rare) label = "◆ 稀有 · 珍稀种";
        int badge_w = 232, id_w = 118;
        int badge_x = x + w - 18 - id_w - 12 - badge_w;
        tx_draw_clip(fb, x + 18, y + 24, badge_x - x - 34, rows[i].name, C_TEXT);
        if (rare)
            ui_chip(fb, badge_x, y + 20, badge_w, 44, label, C18_RARE_BG, C18_RARE_BD,
                    C18_RARE_FG, 26);
        else
            ui_chip(fb, badge_x, y + 20, badge_w, 44, label, C18_NORMAL_BG, C18_NORMAL_BD,
                    C_DIM, 26);
        snprintf(buf, sizeof(buf), "ID %d", rows[i].id);
        int iw = tx_width_px(buf, 24);
        tx_draw_px(fb, x + w - 18 - iw, y + 29, buf, C_DIM, 24);
    }
    fb_round_rect(fb, 24, 892, W - 48, 80, 12, C18_INFO, C_LINE, 2);
    if (bucket == 2) {
        tx_draw_clip_px(fb, 44, 902, W - 88,
                        "稀有 = 源分类「珍稀种」；金边标签 + 文字标识，不只靠颜色。",
                        C_TEXT, 26);
        tx_draw_clip_px(fb, 44, 938, W - 88,
                        "普通 = 非稀有；本页只切资料分类，不在地图筛选里新增或同步控件。",
                        C_DIM, 26);
    } else {
        tx_draw_clip_px(fb, 44, 902, W - 88,
                        "人种来自源正文的「性别 · 人种」，仅作列表标签；本地数据没有职业/阵营字段。",
                        C_TEXT, 26);
        tx_draw_clip_px(fb, 44, 938, W - 88,
                        "NPC 只做资料分类；不新增地图复选框，不改变地图筛选。", C_DIM, 26);
    }
    doc18_list_prev_rect(&x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "上一页", 0, off > 0);
    doc18_list_next_rect(W, &x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "下一页", 0, off + 7 < total);
    int page = off / 7 + 1;
    snprintf(buf, sizeof(buf), "第 %d / %d 页 · 共 %d 条", page, pages, total);
    tx_draw_center(fb, W / 2, 994, 520, buf, C_TEXT);
}

static void render_doc18_chest_collection(Xc2Fb *fb, const Xc2Spec *sp, int W,
                                          const D18ChestRef *refs, int n) {
    int px, py, pw, ph, x, y, w, h;
    doc18_collect_modal_rect(W, n, &px, &py, &pw, &ph);
    fb_round_rect(fb, px, py, pw, ph, 20, C_PANEL, C18_POPUP_BD, 2);
    fb_fill(fb, px + 20, py + 14, pw - 40, 4, C_GOLD);
    char title[128], line[512], meta[384];
    snprintf(title, sizeof(title), "同格宝箱 · %d 个", n);
    tx_draw(fb, px + 32, py + 28, title, C_TEXT);
    const char *mt = xm_map_title(sp->doc_chest_map);
    tx_draw_clip_px(fb, px + 32, py + 68, pw - 200, mt && mt[0] ? mt : "内置地图点位", C_DIM, 26);
    doc18_collect_close_rect(px, py, pw, &x, &y, &w, &h);
    ui_chip(fb, x, y, w, h, "关闭", C_BTN, C_BTN_BD, C_TEXT, 26);

    int opened = 0;
    for (int i = 0; i < n && i < 32; ++i)
        if (sp->doc_chest_open_bits & (1u << i)) ++opened;
    doc18_collect_summary_rect(px, py, pw, &x, &y, &w, &h);
    fb_round_rect(fb, x, y, w, h, 10, C18_INFO, C_LINE, 2);
    snprintf(line, sizeof(line), "已打开 %d · 未打开 %d　｜　仅本地手动标记，非游戏真实状态",
             opened, n - opened);
    tx_draw_clip_px(fb, x + 14, small_text_y(y, h, 26), w - 28, line, C_TEXT, 26);

    for (int i = 0; i < n; ++i) {
        doc18_collect_row_rect_w(W, px, py, n, i, &x, &y, &w, &h);
        if (y + h > py + ph - 80) break;
        fb_round_rect(fb, x, y, w, h, 12, C_PANEL2, C_LINE, 2);
        const char *nm = xm_entry_name(refs[i].entry_id);
        char numbers[32];
        snprintf(numbers, sizeof(numbers), "%s", nm && nm[0] ? nm : "-");
        fb_round_rect(fb, x + 16, y + 16, 60, 60, 10, C18_TABLE_BG, C_LINE, 2);
        tx_draw_center_px(fb, x + 46, small_text_y(y + 16, 60, 24), 52, numbers, C_GOLD, 24);
        snprintf(title, sizeof(title), "宝箱 %s", numbers);
        tx_draw_clip(fb, x + 92, y + 16, w - 330, title, C_TEXT);
        P4mPointDetail d;
        int has = p4m_point_detail(refs[i].entry_id, &d) && d.kind == 2;
        if (!has) {
            snprintf(meta, sizeof(meta), "本地资料未收录");
        } else if (d.item_count <= 0) {
            if (d.gold_len > 0 && d.gold)
                snprintf(meta, sizeof(meta), "金币 %.*s · 无掉落物",
                         (int)d.gold_len, d.gold);
            else
                snprintf(meta, sizeof(meta), "无掉落物");
        } else if (d.gold_len > 0 && d.gold) {
            snprintf(meta, sizeof(meta), "%d 个掉落 · 金币 %.*s",
                     (int)d.item_count, (int)d.gold_len, d.gold);
        } else {
            snprintf(meta, sizeof(meta), "%d 个掉落", (int)d.item_count);
        }
        tx_draw_clip_px(fb, x + 92, y + 54, w - 330, meta, C_DIM, 24);
        int open = (sp->doc_chest_open_bits & (1u << i)) != 0;
        int chip_x = x + w - 210;
        ui_chip(fb, chip_x, y + 24, 142, 44, open ? "已打开" : "未打开",
                open ? C18_OPEN_BG : C18_RARE_BG, open ? C18_OPEN_BD : C18_RARE_BD,
                open ? C18_OPEN_FG : C18_RARE_FG, 24);
        tx_draw(fb, x + w - 42, y + 26, ">", C_ACCENT);
    }

    doc18_collect_footer_rect(px, py, pw, n, &x, &y, &w, &h);
    fb_round_rect(fb, x, y, w, h, 10, C18_INFO, C_LINE, 2);
    tx_draw_clip_px(fb, x + 14, small_text_y(y, h, 24), w - 28,
                    "点按宝箱进入详情表格；每只宝箱独立标记，无总开关。", C_DIM, 24);
}

static void render_doc18_chest_detail(Xc2Fb *fb, const Xc2Spec *sp, int W,
                                      const D18ChestRef *refs, int cluster_n) {
    int px, py, pw, ph, x, y, w, h;
    int body_h = d18_chest_detail_body_h(sp->doc_chest_sel_id, W);
    doc18_detail_modal_rect(W, body_h, &px, &py, &pw, &ph);
    fb_round_rect(fb, px, py, pw, ph, 20, C_PANEL, C18_POPUP_BD, 2);
    fb_fill(fb, px + 20, py + 14, pw - 40, 4, C_GOLD);
    char title[160], subtitle[512], line[512];
    const char *nm = xm_entry_name(sp->doc_chest_sel_id);
    snprintf(title, sizeof(title), "宝箱 %s", nm && nm[0] ? nm : "-");
    int multi = cluster_n > 1;
    int title_x = px + 32;
    if (multi) {
        doc18_detail_back_rect(px, py, &x, &y, &w, &h);
        draw_button(fb, x, y, w, h, "‹ 返回集合", 0);
        title_x = px + 316;
    }
    doc18_detail_close_rect(px, py, pw, &x, &y, &w, &h);
    ui_chip(fb, x, y, w, h, "关闭", C_BTN, C_BTN_BD, C_TEXT, 26);
    int title_max = (x - 16) - title_x;
    tx_draw_clip(fb, title_x, py + 28, title_max > 80 ? title_max : 80, title, C_TEXT);
    const char *mt = xm_map_title(sp->doc_chest_map);
    int sel_idx = 0;
    for (int i = 0; i < cluster_n && i < D18_MAX_CLUSTER_CHESTS; ++i)
        if (refs[i].pid == sp->doc_chest_sel_pid && refs[i].entry_id == sp->doc_chest_sel_id) {
            sel_idx = i;
            break;
        }
    snprintf(subtitle, sizeof(subtitle), "当前第 %d / %d 个 · %s",
             sel_idx + 1, cluster_n,
             mt && mt[0] ? mt : "内置地图点位");
    tx_draw_clip_px(fb, title_x, py + 66, title_max > 80 ? title_max : 80, subtitle, C_DIM, 26);

    int open = (sp->doc_chest_open_bits & 1u) != 0;
    int enabled = sp->doc_chest_mark_enabled != 0;
    P4mPointDetail d;
    int has = p4m_point_detail(sp->doc_chest_sel_id, &d) && d.kind == 2;
    P4mPointItemView items[8];
    int n_items = 0;
    if (has) {
        n_items = (int)d.item_count;
        if (n_items > 8) n_items = 8;
        for (int i = 0; i < n_items; ++i)
            if (!p4m_point_item(&d, i, &items[i])) n_items = i;
    }

    int tx = px + 24, ty = py + 116, tw = pw - 48;
    int rows_y = py + 164;
    int c0, c1, c2, c3, c4, c5;
    doc18_detail_cols(tx, tw, &c0, &c1, &c2, &c3, &c4, &c5);
    char skbuf[512], wnbuf[256];
    if (!has) {
        snprintf(skbuf, sizeof(skbuf), "本地资料未收录");
        snprintf(wnbuf, sizeof(wnbuf), "本地资料未收录");
    } else {
        if (!d.needs_present) snprintf(skbuf, sizeof(skbuf), "本地资料未收录");
        else if (d.needs_len == 0 || !d.needs) snprintf(skbuf, sizeof(skbuf), "无");
        else snprintf(skbuf, sizeof(skbuf), "%.*s", (int)d.needs_len, d.needs);
        if (!d.when_present) snprintf(wnbuf, sizeof(wnbuf), "本地资料未收录");
        else if (d.when_len == 0 || !d.when) snprintf(wnbuf, sizeof(wnbuf), "无");
        else snprintf(wnbuf, sizeof(wnbuf), "%.*s", (int)d.when_len, d.when);
    }
    int rows_n = n_items > 0 ? n_items : 1;
    int rh[8] = {0};
    int sum = 0;
    for (int i = 0; i < rows_n; ++i) {
        if (n_items > 0) {
            int nl = ui_wrap_count_px(items[i].name, c1 - c0 - 20, 26);
            rh[i] = nl > 1 ? 82 : 56;
        } else {
            rh[i] = 56;
        }
        sum += rh[i];
    }
    int sl = ui_wrap_count_px(skbuf, c3 - c2 - 20, 26);
    int wl = ui_wrap_count_px(wnbuf, c4 - c3 - 20, 26);
    int need_h = sl * 30 + 24;
    if (wl * 30 + 24 > need_h) need_h = wl * 30 + 24;
    if (sum < body_h) {
        int extra = body_h - sum;
        for (int i = 0; i < rows_n; ++i)
            rh[i] += extra / rows_n + (i < extra % rows_n ? 1 : 0);
        sum = body_h;
    }
    fb_fill(fb, tx, ty, tw, 48, C18_HEAD_BG);
    fb_fill(fb, tx, rows_y, tw, body_h, C18_TABLE_BG);
    fb_fill(fb, tx, ty, tw, 2, C18_TABLE_BD);
    fb_fill(fb, tx, ty + 48, tw, 2, C18_TABLE_BD);
    fb_fill(fb, tx, rows_y + body_h - 2, tw, 2, C18_TABLE_BD);
    fb_fill(fb, tx, ty, 2, 48 + body_h, C18_TABLE_BD);
    fb_fill(fb, tx + tw - 2, ty, 2, 48 + body_h, C18_TABLE_BD);
    fb_fill(fb, c1, ty, 2, 48 + body_h, C18_TABLE_BD);
    fb_fill(fb, c2, ty, 2, 48 + body_h, C18_TABLE_BD);
    fb_fill(fb, c3, ty, 2, 48 + body_h, C18_TABLE_BD);
    fb_fill(fb, c4, ty, 2, 48 + body_h, C18_TABLE_BD);
    tx_draw_px(fb, c0 + 10, small_text_y(ty, 48, 26), "掉落物", C_TEXT, 26);
    tx_draw_center_px(fb, (c1 + c2) / 2, small_text_y(ty, 48, 26), c2 - c1 - 8,
                      "数量", C_TEXT, 26);
    tx_draw_px(fb, c2 + 10, small_text_y(ty, 48, 26), "场景技能等级要求", C_TEXT, 26);
    tx_draw_px(fb, c3 + 10, small_text_y(ty, 48, 26), "出现条件", C_TEXT, 26);
    tx_draw_center_px(fb, (c4 + c5) / 2, small_text_y(ty, 48, 26), c5 - c4 - 8,
                      "标记打开", C_TEXT, 26);

    int ry = rows_y;
    for (int i = 0; i < rows_n; ++i) {
        if (n_items > 0) {
            int nl = ui_wrap_count_px(items[i].name, c1 - c0 - 20, 26);
            if (nl <= 1)
                tx_draw_px(fb, c0 + 10, small_text_y(ry, rh[i], 26), items[i].name, C_TEXT, 26);
            else
                ui_wrap_px(fb, c0 + 10, ry + 8, c1 - c0 - 20, 3, 30, items[i].name, C_TEXT, 26);
            tx_draw_center_px(fb, (c1 + c2) / 2, small_text_y(ry, rh[i], 26), c2 - c1 - 8,
                              items[i].qty ? items[i].qty : "", C_TEXT, 26);
        } else {
            tx_draw_px(fb, c0 + 10, small_text_y(ry, rh[i], 26), "无掉落物", C_DIM, 26);
        }
        if (i + 1 < rows_n) fb_fill(fb, tx, ry + rh[i] - 1, c2 - tx, 2, C18_ROW_BD);
        ry += rh[i];
    }
    ui_wrap_px(fb, c2 + 10, rows_y + 12, c3 - c2 - 20, 14, 30, skbuf,
               !has || !d.needs_present ? C_WARN : (d.needs_len == 0 ? C_DIM : C_TEXT), 26);
    ui_wrap_px(fb, c3 + 10, rows_y + 12, c4 - c3 - 20, 14, 30, wnbuf,
               !has || !d.when_present ? C_WARN : (d.when_len == 0 ? C_DIM : C_TEXT), 26);
    int sw = 138, sh = 48;
    ui_chip(fb, c4 + (c5 - c4 - sw) / 2, rows_y + (body_h - sh) / 2, sw, sh,
            open ? "已打开" : "未打开", open ? C18_OPEN_BG : C18_RARE_BG,
            open ? C18_OPEN_BD : C18_RARE_BD, open ? C18_OPEN_FG : C18_RARE_FG, 24);

    doc18_detail_bottom_rect(px, py, pw, body_h, &x, &y, &w, &h);
    fb_round_rect(fb, x, y, w, h, 12, 0xFF16263Bu, C18_TABLE_BD, 2);
    if (!enabled)
        snprintf(line, sizeof(line), "手动标记：不可用 · 点位/槽位未映射");
    else
        snprintf(line, sizeof(line), "手动标记：%s · %s", open ? "已打开" : "未打开",
                 sp->manual_saved ? "已保存" : "保存中…");
    tx_draw_clip_px(fb, x + 20, y + 16, w - 300, line, C_TEXT, 26);
    tx_draw_clip_px(fb, x + 20, y + 56, w - 300,
                    "仅本地，非游戏真实状态；只作用于整只宝箱", C_DIM, 24);
    doc18_detail_mark_rect(px, py, pw, body_h, &x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, open ? "取消标记" : "标记打开", open ? 0 : 1, enabled);
}

static void render_doc18_chest_popup(Xc2Fb *fb, const Xc2Spec *sp) {
    if (sp->doc_chest_kind == 0) return;
    int W = xc2_ui_width(sp);
    fb_fill(fb, 0, 88, W, 992, C18_OVERLAY);
    D18ChestRef refs[D18_MAX_CLUSTER_CHESTS];
    int n = d18_chest_cluster(sp->doc_chest_map, sp->doc_chest_cx, sp->doc_chest_cy,
                              refs, D18_MAX_CLUSTER_CHESTS);
    if (sp->doc_chest_kind == 1 && n >= 2) {
        if (n > 5) n = 5;
        render_doc18_chest_collection(fb, sp, W, refs, n);
    } else {
        render_doc18_chest_detail(fb, sp, W, refs, n);
    }
}

/* --------------------------------------------------------------------------------------------- */
/* P4.18 Phase 1 docs map hub: category -> region -> maps -> map markers -> popup.
 * These pages only read the frozen offline P1 map tables and the visible docs
 * index.  They never read player position or mutate map filter state. */
static const char *ui_bucket_label(int bucket) {
    switch (bucket) {
        case 2: return "敌人";
        case 3: return "宝箱";
        case 4: return "采集点";
        case 5: return "NPC";
        case 9: return "打捞点";
        default: return "资料";
    }
}

static int ui_bucket_cat_index(int bucket) {
    switch (bucket) {
        case 2: return 0;
        case 5: return 1;
        case 4: return 2;
        case 3: return 3;
        case 9: return 4;
        default: return -1;
    }
}

static int ui_raw_field(const char *raw, const char *key, char *out, size_t cap) {
    size_t kl;
    if (!out || !cap) return 0;
    out[0] = 0;
    if (!raw || !key) return 0;
    kl = strlen(key);
    const char *p = raw;
    while (*p) {
        const char *e = p;
        while (*e && *e != '\n' && *e != '\r') ++e;
        if ((size_t)(e - p) > kl + 3 && memcmp(p, key, kl) == 0 &&
            (unsigned char)p[kl] == 0xE3 && (unsigned char)p[kl + 1] == 0x80 &&
            (unsigned char)p[kl + 2] == 0x80) {
            const char *v = p + kl + 3;
            size_t n = (size_t)(e - v);
            while (n > 0 && (v[n - 1] == ' ' || v[n - 1] == '\t')) --n;
            if (n >= cap) n = cap - 1;
            memcpy(out, v, n);
            out[n] = 0;
            return 1;
        }
        if (!*e) break;
        p = e;
        while (*p == '\r' || *p == '\n') ++p;
    }
    return 0;
}

static void ui_rarity_colors(const char *rarity, uint32_t *fill, uint32_t *border, uint32_t *fg) {
    if (rarity && strcmp(rarity, "史诗") == 0) {
        *fill = 0xFF392A52u; *border = 0xFFB18CE8u; *fg = 0xFFE2C6FFu;
    } else if (rarity && strcmp(rarity, "稀有") == 0) {
        *fill = 0xFF17395Bu; *border = 0xFF5AA9F0u; *fg = 0xFF9DD4FFu;
    } else {
        *fill = 0xFF26384Au; *border = 0xFF6B8095u; *fg = 0xFFC4D2E0u;
    }
}

static void ui_doc18_step_bar(Xc2Fb *fb, int W, int active) {
    static const char *labels[4] = {"① 地区", "② 地图 / 楼层", "③ 地图与标点", "④ 点位详情"};
    int gap = 8, y = 94, h = 42;
    int w = (W - 48 - gap * 3) / 4;
    for (int i = 0; i < 4; ++i) {
        int x = 24 + i * (w + gap);
        uint32_t fill = i == active ? C_ACTIVE_BG : (i < active ? 0xFF16352Fu : C_PANEL);
        uint32_t bd = i == active ? C_ACTIVE_BD : (i < active ? 0xFF4E8B80u : C_LINE);
        uint32_t fg = i == active ? C_GOLD : (i < active ? C_OK : C_DIM);
        fb_round_rect(fb, x, y, w, h, 8, fill, bd, 2);
        tx_draw_center_px(fb, x + w / 2, small_text_y(y, h, 22), w - 8, labels[i], fg, 22);
    }
}

static void ui_doc18_map_header(Xc2Fb *fb, const Xc2Spec *sp, int active,
                                const char *back, const char *title, const char *meta,
                                const char *subtitle) {
    int W = xc2_ui_width(sp);
    int x, y, w, h;
    ui_doc18_step_bar(fb, W, active);
    doc18_map_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, back, 0);
    tx_draw_clip_px(fb, 230, 158, W - 500, title, C_TEXT, 28);
    tx_draw_clip_px(fb, W - 470, 166, 446, meta, C_DIM, 21);
    if (subtitle && subtitle[0])
        tx_draw_clip_px(fb, 24, 208, W - 48, subtitle, C_DIM, 20);
    (void)h; (void)y;
}

static void ui_doc18_region_picker(Xc2Fb *fb, const Xc2Spec *sp, int bucket) {
    int W = xc2_ui_width(sp);
    char title[128], meta[160], sub[256], buf[96];
    int groups[64];
    int ng = d18_region_visible_groups(bucket, groups, 64);
    snprintf(title, sizeof(title), "第 1 层 · %s · 地区选择", ui_bucket_label(bucket));
    snprintf(meta, sizeof(meta), "%d 个地区 · %d 条资料", ng, p4d_bucket_total(bucket));
    snprintf(sub, sizeof(sub), "本页只列有%s地图数据的地区；点击后只显示该地区的%s地图。",
             ui_bucket_label(bucket), ui_bucket_label(bucket));
    ui_doc18_map_header(fb, sp, 0, sp->doc_map_mode ? "‹ 返回资料" : "‹ 资料首页", title, meta, sub);
    if (p4d_state() != 1 || ng == 0) {
        tx_draw_center(fb, W / 2, 430, W - 160,
                       p4d_state() != 1 ? "本地资料索引不可用" : "该类别暂无可进入地图的地区", C_WARN);
        return;
    }
    int start = sp->doc_area_off;
    if (start < 0 || start >= ng) start = 0;
    for (int i = 0; i < 12; ++i) {
        int vi = start + i;
        if (vi >= ng) break;
        int g = groups[vi];
        int x, y, w, h;
        doc18_map_region_tile(i, W, &x, &y, &w, &h);
        int target_here = sp->doc_target_id > 0 &&
                          d18_entry_area_group(sp->doc_target_id) == g;
        fb_round_rect(fb, x, y, w, h, 14, C_PANEL2, target_here ? C_GOLD : C_LINE, target_here ? 3 : 2);
        tx_draw_clip_px(fb, x + 18, y + 14, w - 36, p4d_area_group_name(bucket, g), C_TEXT, 27);
        snprintf(buf, sizeof(buf), "%d 条", p4d_area_group_total(bucket, g));
        tx_draw_px(fb, x + 18, y + 64, buf, C_GOLD, 34);
        tx_draw_clip_px(fb, x + w - 176, y + 110, 164, "进入地图列表 ›", C_DIM, 20);
    }
    int x, y, w, h;
    doc18_map_region_pager(1, W, &x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "‹ 上一页", 0, start > 0);
    doc18_map_region_pager(0, W, &x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "下一页 ›", 0, start + 12 < ng);
    int pages = (ng + 11) / 12;
    int page = start / 12 + 1;
    snprintf(buf, sizeof(buf), "第 %d / %d 页 · 共 %d 个地区", page, pages, ng);
    tx_draw_center(fb, W / 2, 906, 460, buf, C_TEXT);
    tx_draw_clip(fb, 24, 1018, W - 48,
                 "三个入口同构：宝箱 / 采集点 / 打捞点均先进入地区选择；本页不显示标点列表。", C_DIM);
}

static void ui_doc18_map_list(Xc2Fb *fb, const Xc2Spec *sp, int bucket) {
    int W = xc2_ui_width(sp);
    char title[192], meta[160], sub[256], buf[96], label[64], other_label[96];
    int maps[128], points[128], entries[128];
    int ed = sp->doc_map_ed ? 1 : 0;
    int count = d18_maps_for_region(bucket, sp->doc_area, ed, maps, points, entries, 128);
    int count0 = d18_maps_for_region(bucket, sp->doc_area, 0, 0, 0, 0, 0);
    int count1 = d18_maps_for_region(bucket, sp->doc_area, 1, 0, 0, 0, 0);
    const char *area = p4d_area_group_name(bucket, sp->doc_area);
    snprintf(title, sizeof(title), "第 2 层 · %s · %s · 地图列表", ui_bucket_label(bucket), area);
    snprintf(meta, sizeof(meta), "只列有%s标点的地图", ui_bucket_label(bucket));
    snprintf(sub, sizeof(sub), "当前地区：%s。范围为高亮项；每张卡片显示地图名、楼层与%s标点摘要。",
             area, ui_bucket_label(bucket));
    ui_doc18_map_header(fb, sp, 1, "‹ 地区选择", title, meta, sub);
    int x, y, w, h;
    tx_draw_px(fb, 24, 248, "资料范围：", C_DIM, 21);
    int counts[2] = {count0, count1};
    for (int i = 0; i < 2; ++i) {
        doc18_map_range_rect(i, &x, &y, &w, &h);
        snprintf(label, sizeof(label), "%s %d", i == 0 ? "本体" : "伊拉", counts[i]);
        draw_button_ext(fb, x, y, w, h, label, sp->doc_map_ed == i, 1);
    }
    if (count == 0) {
        fb_round_rect(fb, 24, 300, W - 48, 250, 14, C_PANEL, C_LINE, 2);
        snprintf(label, sizeof(label), "该范围暂无%s地图", ui_bucket_label(bucket));
        tx_draw_center(fb, W / 2, 360, W - 160, label, C_TEXT);
        tx_draw_center(fb, W / 2, 408, W - 160,
                       "不自动换范围；可切回另一范围或返回地区选择。", C_DIM);
        int other = 1 - ed;
        if (counts[other] > 0) {
            doc18_map_empty_switch_rect(W, &x, &y, &w, &h);
            snprintf(other_label, sizeof(other_label), "切回%s %d 张",
                     other == 0 ? "本体" : "伊拉", counts[other]);
            draw_button_ext(fb, x, y, w, h, other_label, 1, 1);
        }
        tx_draw_clip(fb, 24, 970, W - 48, "空状态只提供返回/切回范围，不创建假地图。", C_DIM);
        return;
    }
    int start = sp->doc_map_off;
    if (start < 0) start = 0;
    if (start >= count) start = ((count - 1) / 6) * 6;
    start = (start / 6) * 6;
    for (int i = 0; i < 6; ++i) {
        int mi = start + i;
        if (mi >= count) break;
        int map = maps[mi];
        doc18_map_card_rect(i, W, &x, &y, &w, &h);
        int target_here = sp->doc_target_id > 0 && d18_map_has_target(map, sp->doc_target_id);
        fb_round_rect(fb, x, y, w, h, 14, C_PANEL2, target_here ? C_GOLD : C_LINE, target_here ? 3 : 2);
        tx_draw_clip_px(fb, x + 18, y + 14, w - 180, xm_map_title(map), C_TEXT, 26);
        int floor = xm_map_floor(map) + 1;
        int floors = xm_region_map_count(xm_map_edition(map), xm_map_region(map));
        snprintf(buf, sizeof(buf), "楼层 %d/%d", floor, floors);
        tx_draw_px(fb, x + w - 154, y + 16, buf, C_GOLD, 20);
        snprintf(buf, sizeof(buf), "地图 %s · %s", xm_map_key(map),
                 xm_map_edition(map) ? "伊拉" : "本体");
        tx_draw_clip_px(fb, x + 18, y + 50, w - 36, buf, C_DIM, 18);
        snprintf(buf, sizeof(buf), "标点 %d 个 · 资料 %d 条", points[mi], entries[mi]);
        tx_draw_clip_px(fb, x + 18, y + 88, w - 220, buf, C_TEXT, 21);
        if (target_here)
            tx_draw_clip_px(fb, x + 18, y + h - 42, 150, "含目标资料", C_GOLD, 18);
        int bx, by, bw, bh;
        bx = x + w - 190; by = y + h - 60; bw = 170; bh = 42;
        draw_button_ext(fb, bx, by, bw, bh, "进入地图 ›", 0, 1);
    }
    doc18_map_list_pager(1, W, &x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "‹ 上一页", 0, start > 0);
    doc18_map_list_pager(0, W, &x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "下一页 ›", 0, start + 6 < count);
    int pages = (count + 5) / 6;
    snprintf(buf, sizeof(buf), "第 %d / %d 页 · %s共 %d 张地图", start / 6 + 1, pages,
             ed == 0 ? "本体" : "伊拉", count);
    tx_draw_center(fb, W / 2, 870, 620, buf, C_TEXT);
    tx_draw_clip(fb, 24, 938, W - 48,
                 "楼层 = 地区内的地图序位，在第二层选定；第三层只显示所选地图/楼层与当前类别标点。", C_DIM);
    tx_draw_clip(fb, 24, 976, W - 48,
                 "只列该类别有点位的该地区地图；不在此层显示资料列表，也不混入其他地区。", C_DIM);
}

static void ui_doc18_map_view(Xc2Fb *fb, const Xc2Spec *sp, int bucket) {
    int W = xc2_ui_width(sp);
    char title[256], meta[160], sub[256], buf[160];
    int map = sp->doc_map;
    int mw = map >= 0 ? xm_map_width(map) : 0;
    int mh = map >= 0 ? xm_map_height(map) : 0;
    int md = map >= 0 ? xm_map_edition(map) : 0;
    int map_ok = map >= 0 && mw > 0 && mh > 0;
    int marker_count = 0;
    int marker_cat = ui_bucket_cat_index(bucket);
    int px, py, pw, ph;
    doc18_map_panel_rect(W, &px, &py, &pw, &ph);
    int cx, cy, cw, ch;
    if (map_ok) {
        d18_map_content_rect(map, px + 8, py + 8, pw - 16, ph - 16, &cx, &cy, &cw, &ch);
        int n = xm_map_point_count(map, 0);
        for (int i = 0; i < n; ++i) {
            Xc2PointInfo p;
            if (!xm_map_point_filtered(map, 0, i, &p)) continue;
            int ids[64];
            if (d18_map_point_doc_entries(map, p.pid, bucket, sp->doc_area, ids, 64) > 0)
                ++marker_count;
        }
    }
    snprintf(title, sizeof(title), "第 3 层 · %s · %s",
             ui_bucket_label(bucket), map_ok ? xm_map_title(map) : "地图不存在");
    snprintf(meta, sizeof(meta), "楼层 %d/%d · 标点 %d 个",
             map_ok ? xm_map_floor(map) + 1 : 0,
             map_ok ? xm_region_map_count(md, xm_map_region(map)) : 0,
             marker_count);
    snprintf(sub, sizeof(sub), "当前类别：%s。只绘制本类别标点；点标点打开纯资料弹窗。",
             ui_bucket_label(bucket));
    ui_doc18_map_header(fb, sp, 2, "‹ 地图列表", title, meta, sub);
    fb_round_rect(fb, px, py, pw, ph, 18, 0xFF0E1C2Cu, 0xFF3C5978u, 2);
    if (!map_ok) {
        tx_draw_center(fb, W / 2, py + ph / 2, W - 200, "地图不存在", C_WARN);
    } else {
        P4mImageView iv;
        int bst = p4m_get_map(xm_map_key(map), mw, mh, &iv);
        if (bst == P4M_OK) {
            int dx0 = cx + (int)((double)iv.roi_x / (double)iv.source_w * (double)cw + 0.5);
            int dy0 = cy + (int)((double)iv.roi_y / (double)iv.source_h * (double)ch + 0.5);
            int dx1 = cx + (int)(((double)iv.roi_x + (double)iv.roi_w) /
                                 (double)iv.source_w * (double)cw + 0.5);
            int dy1 = cy + (int)(((double)iv.roi_y + (double)iv.roi_h) /
                                 (double)iv.source_h * (double)ch + 0.5);
            if (dx1 > dx0 && dy1 > dy0)
                fb_draw_rgba(fb, dx0, dy0, dx1 - dx0, dy1 - dy0, iv.rgba, iv.image_w, iv.image_h);
        } else {
            fb_fill(fb, cx, cy, cw, ch, 0xFF142438u);
            for (int k = 1; k < 8; ++k) {
                fb_fill(fb, cx, cy + ch * k / 8, cw, 1, 0x332E567Eu);
                fb_fill(fb, cx + cw * k / 8, cy, 1, ch, 0x332E567Eu);
            }
            tx_draw_center_px(fb, cx + cw / 2, cy + 18, cw - 20, "内置底图不可用 · 仅显示离线坐标", C_WARN, 20);
        }
        int n = xm_map_point_count(map, 0);
        for (int i = 0; i < n; ++i) {
            Xc2PointInfo p;
            if (!xm_map_point_filtered(map, 0, i, &p)) continue;
            int ids[64];
            int cnt = d18_map_point_doc_entries(map, p.pid, bucket, sp->doc_area, ids, 64);
            if (cnt <= 0) continue;
            int sx = cx + (int)(p.x / 100.0f * (float)cw + 0.5f);
            int sy = cy + (int)(p.y / 100.0f * (float)ch + 0.5f);
            int target = 0;
            if (sp->doc_target_id > 0) {
                for (int k = 0; k < cnt; ++k)
                    if (ids[k] == sp->doc_target_id) { target = 1; break; }
            }
            if (target) {
                fb_circle(fb, sx, sy, 27, 0x55000000u);
                fb_ring(fb, sx, sy, 25, 5, 0xCCF2D78Au);
            }
            fb_circle(fb, sx, sy, 19, 0xCC07111Fu);
            fb_circle(fb, sx, sy, 15, marker_cat >= 0 ? cat_color(marker_cat) : C_DIM);
            fb_ring(fb, sx, sy, 15, 2, 0xAA0A1424u);
            if (cnt > 1) {
                fb_circle(fb, sx + 15, sy - 15, 11, 0xFF07111Fu);
                snprintf(buf, sizeof(buf), "%d", cnt);
                tx_draw_center_px(fb, sx + 15, sy - 24, 20, buf, C_TEXT, 16);
            }
            (void)buf;
        }
        tx_draw_clip_px(fb, cx + 10, cy + 10, cw - 20, "内置离线底图 · 离线只读", C_DIM, 18);
    }
    int x, y, w, h;
    doc18_map_view_back_ctrl(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "‹ 地图列表", 0);
    doc18_map_change_ctrl(W, &x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "更换地图 / 楼层", 1);
    int midx = 288, midw = W - 604;
    fb_round_rect(fb, midx, 898, midw, 64, 12, C_PANEL2, C_LINE, 2);
    if (map_ok)
        snprintf(buf, sizeof(buf), "当前：%s · 楼层 %d/%d", xm_map_title(map),
                 xm_map_floor(map) + 1, xm_region_map_count(md, xm_map_region(map)));
    else
        snprintf(buf, sizeof(buf), "当前：地图不存在");
    tx_draw_center_px(fb, midx + midw / 2, small_text_y(898, 64, 22), midw - 16, buf, C_TEXT, 22);
    if (map_ok && marker_count == 0)
        tx_draw_center(fb, W / 2, py + ph - 66, W - 140, "这张地图暂无当前类别标点", C_WARN);
    tx_draw_clip(fb, 24, 994, W - 48,
                 "点标点打开资料弹窗；回地图保留原楼层。楼层在第二层选择，更换地图/楼层回地图列表。", C_DIM);
    tx_draw_clip(fb, 24, 1028, W - 48,
                 "不显示玩家位置、不自动传送、不读取运行时坐标；地图标点来自冻结离线表。", C_DIM);
}

static const int kDocSalvagePct2[2] = {12, 88};
static const int kDocSalvagePct4[4] = {10, 26, 8, 56};
static const int kDocSalvagePct6[6] = {7, 9, 11, 21, 8, 44};
static const char *const kDocSalvageTitles2[2] = {"概率", "名称"};
static const char *const kDocSalvageTitles4[4] = {
    "概率", "必出道具", "数量", "额外道具（概率）"
};
static const char *const kDocSalvageTitles6[6] = {
    "概率", "宝箱类型", "金币", "必出道具", "数量", "额外道具（概率）"
};

static const int *ui_doc18_salvage_pcts(int cols) {
    if (cols == 2) return kDocSalvagePct2;
    if (cols == 4) return kDocSalvagePct4;
    if (cols == 6) return kDocSalvagePct6;
    return 0;
}

static const char *const *ui_doc18_salvage_titles(int cols) {
    if (cols == 2) return kDocSalvageTitles2;
    if (cols == 4) return kDocSalvageTitles4;
    if (cols == 6) return kDocSalvageTitles6;
    return 0;
}

static void ui_doc18_salvage_span(int tw, int cols, int col, int *off, int *width) {
    const int *pct = ui_doc18_salvage_pcts(cols);
    int acc = 0;
    if (!pct || col < 0 || col >= cols || tw <= 0) {
        if (off) *off = 0;
        if (width) *width = 0;
        return;
    }
    for (int i = 0; i < col; ++i) acc += pct[i];
    int a = tw * acc / 100;
    int b = tw * (acc + pct[col]) / 100;
    if (off) *off = a;
    if (width) *width = b - a;
}

static void ui_doc18_point_shell(Xc2Fb *fb, int px, int py, int pw, int ph, int multi,
                                 const char *title, const char *subtitle,
                                 uint32_t title_color) {
    fb_round_rect(fb, px, py, pw, ph, 20, C_PANEL, C18_POPUP_BD, 2);
    fb_fill(fb, px + 20, py + 14, pw - 40, 4, C_GOLD);
    int title_x = px + 32;
    int x, y, w, h;
    if (multi) {
        doc18_detail_back_rect(px, py, &x, &y, &w, &h);
        draw_button(fb, x, y, w, h, "‹ 返回集合", 0);
        title_x = px + 316;
    }
    doc18_detail_close_rect(px, py, pw, &x, &y, &w, &h);
    ui_chip(fb, x, y, w, h, "关闭", C_BTN, C_BTN_BD, C_TEXT, 26);
    int title_max = (x - 16) - title_x;
    if (title_max < 80) title_max = 80;
    tx_draw_clip_px(fb, title_x, py + 28, title_max, title ? title : "",
                    title_color, 30);
    tx_draw_clip_px(fb, title_x, py + 68, title_max, subtitle ? subtitle : "",
                    C_DIM, 24);
}

static void ui_doc18_collect_full(Xc2Fb *fb, const Xc2Spec *sp, int W,
                                  int entry_id, int total_n) {
    int px, py, pw, ph;
    doc18_full_modal_rect(W, DOC18_COLLECT_FULL_H, &px, &py, &pw, &ph);
    char short_label[96], title[192], subtitle[300];
    p415_collect_label(entry_id, short_label, sizeof(short_label));
    const char *nm = short_label[0] ? short_label : xm_entry_name(entry_id);
    snprintf(title, sizeof(title), "采集点　%s", nm && nm[0] ? nm : "-");
    int map = sp->doc_point_map;
    const char *mt = map >= 0 ? xm_map_title(map) : "";
    if (!mt || !mt[0]) mt = "内置地图";
    const char *rn = map >= 0 ? xm_region_name(xm_map_edition(map), xm_map_region(map)) : "";
    snprintf(subtitle, sizeof(subtitle), "%s%s%s · 横向九列固定表格",
             mt, rn && rn[0] ? " · " : "", rn ? rn : "");
    ui_doc18_point_shell(fb, px, py, pw, ph, total_n > 1, title, subtitle,
                         C_P415_COLLECT_TITLE);

    P4mPointDetail d;
    int items = 0;
    if (p4m_point_detail(entry_id, &d) && d.kind == 1) items = d.item_count;
    int rows = (items + P415_TABLE_PAIRS - 1) / P415_TABLE_PAIRS;
    if (rows < 1) rows = 1;
    P415Section sec;
    memset(&sec, 0, sizeof(sec));
    sec.kind = P415_SECTION_COLLECT;
    sec.entry_id = entry_id;
    sec.pid = sp->doc_point_pid;
    sec.category = 2;
    sec.rows = rows;
    P415Summary sum;
    memset(&sum, 0, sizeof(sum));
    sum.collect = 1;
    sum.total_entries = 1;
    sum.points = 1;
    sum.collect_rows = rows;
    P415Metrics met;
    p415_metrics(W, &sum, &met);
    met.popup_w = pw;
    met.table_w = pw - 2 * met.pad_x;
    int tx = px + met.pad_x;
    int y = py + 116;
    popup_draw_collect(fb, &met, tx, &y, &sec, py + 112, py + ph - 80);
    tx_draw_clip_px(fb, px + 32, py + ph - 52, pw - 64,
                    "掉落物与素材已全部显示；关闭返回地图并保留当前楼层与目标高亮。",
                    C_DIM, 22);
}

static void ui_doc18_salvage_full(Xc2Fb *fb, const Xc2Spec *sp, int W,
                                  int entry_id, int total_n) {
    int px, py, pw, ph;
    doc18_full_modal_rect(W, DOC18_SALVAGE_FULL_H, &px, &py, &pw, &ph);
    const char *nm = xm_entry_name(entry_id);
    char title[192], subtitle[300];
    snprintf(title, sizeof(title), "打捞点　%s", nm && nm[0] ? nm : "-");
    int map = sp->doc_point_map;
    const char *mt = map >= 0 ? xm_map_title(map) : "";
    if (!mt || !mt[0]) mt = "内置地图";
    const char *rn = map >= 0 ? xm_region_name(xm_map_edition(map), xm_map_region(map)) : "";
    snprintf(subtitle, sizeof(subtitle), "%s%s%s", mt,
             rn && rn[0] ? " · " : "", rn ? rn : "");
    ui_doc18_point_shell(fb, px, py, pw, ph, total_n > 1, title, subtitle,
                         C_P415_CHEST_TITLE);
    if (p4d_salvage_state() != 1) {
        tx_draw_center_px(fb, W / 2, py + ph / 2 - 18, pw - 120,
                          "本地打捞点表格资源不可用", C_WARN, 30);
        return;
    }
    int pages = p4d_salvage_page_count(entry_id);
    if (pages <= 0) {
        tx_draw_center_px(fb, W / 2, py + ph / 2 - 18, pw - 120,
                          "该打捞点源资料未收录掉落/物品表格", C_WARN, 30);
        return;
    }
    int page_i = sp->doc_point_off;
    if (page_i < 0) page_i = 0;
    if (page_i >= pages) page_i = pages - 1;
    P4dSalvagePage page;
    memset(&page, 0, sizeof(page));
    if (!p4d_salvage_page(entry_id, page_i, &page)) {
        tx_draw_center_px(fb, W / 2, py + ph / 2 - 18, pw - 120,
                          "打捞点表格读取失败", C_WARN, 30);
        return;
    }
    const char *weather = page.weather && page.weather[0] ? page.weather : "未标注";
    const char *keys = page.keys && page.keys[0] ? page.keys : "-";
    const char *bottle = page.bottle && page.bottle[0] ? page.bottle : "-";
    char ctx[700];
    snprintf(ctx, sizeof(ctx), "条件：%s　按键：%s　气瓶：%s", weather, keys, bottle);
    int x = px + 32, tw = pw - 64;
    int y = py + 112;
    tx_draw_clip_px(fb, x, y, tw, ctx, C_P415_SUB, 24);
    y += 34;
    tx_draw_clip_px(fb, x, y, tw, page.title && page.title[0] ? page.title : "掉落/物品表格",
                    C_GOLD, 28);
    y += 36;
    int table_y = y;
    int avail = (py + ph - 90) - table_y;
    if (avail < 80) avail = 80;
    int rows_n = page.rows > 64 ? 64 : page.rows;
    int cols = page.cols;
    const int *pct = ui_doc18_salvage_pcts(cols);
    const char *const *titles = ui_doc18_salvage_titles(cols);
    if (!pct || !titles) return;

    int font = 18, line_h = 22, pad_y = 5, head_h = 38;
    int row_h[64], row_lines[64], total = 0;
    for (;;) {
        total = head_h;
        for (int r = 0; r < rows_n; ++r) {
            int lines = 1;
            for (int c = 0; c < cols; ++c) {
                int off = 0, cw = 0;
                ui_doc18_salvage_span(tw, cols, c, &off, &cw);
                const char *text = p4d_salvage_cell(&page, r, c);
                int n = ui_wrap_px(0, 0, 0, cw - 16, 64, line_h,
                                   text, 0, font);
                if (n > lines) lines = n;
            }
            row_lines[r] = lines;
            row_h[r] = lines * line_h + 2 * pad_y;
            total += row_h[r];
        }
        if (total <= avail || font <= 12) break;
        font -= 2;
        line_h = font + 4;
        pad_y = font >= 16 ? 5 : 3;
        head_h = font + 20;
    }
    fb_fill(fb, x, table_y, tw, head_h, C_P415_TABLE_HEAD);
    if (total > head_h) fb_fill(fb, x, table_y + head_h, tw, total - head_h, C_P415_TABLE_BG);
    for (int c = 0; c < cols; ++c) {
        int off = 0, cw = 0;
        ui_doc18_salvage_span(tw, cols, c, &off, &cw);
        popup_text_at(fb, x + off, table_y, cw, head_h, titles[c],
                      C_P415_TEXT, font + 2, 1, 9, 0);
    }
    for (int c = 1; c < cols; ++c) {
        int off = 0, cw = 0;
        ui_doc18_salvage_span(tw, cols, c, &off, &cw);
        fb_line(fb, x + off, table_y, x + off, table_y + total - 1, 1,
                C_P415_TABLE_GRID);
    }
    fb_line(fb, x, table_y, x + tw - 1, table_y, 1, C_P415_TABLE_BORDER);
    fb_line(fb, x, table_y + total - 1, x + tw - 1, table_y + total - 1, 1,
            C_P415_TABLE_BORDER);
    fb_line(fb, x, table_y, x, table_y + total - 1, 1, C_P415_TABLE_BORDER);
    fb_line(fb, x + tw - 1, table_y, x + tw - 1, table_y + total - 1, 1,
            C_P415_TABLE_BORDER);
    fb_line(fb, x, table_y + head_h, x + tw - 1, table_y + head_h, 1,
            C_P415_TABLE_GRID);
    int ry = table_y + head_h;
    for (int r = 0; r < rows_n; ++r) {
        for (int c = 0; c < cols; ++c) {
            int off = 0, cw = 0;
            ui_doc18_salvage_span(tw, cols, c, &off, &cw);
            const char *text = p4d_salvage_cell(&page, r, c);
            if (text && text[0])
                ui_wrap_px(fb, x + off + 8, ry + pad_y, cw - 16, row_lines[r],
                           line_h, text, C_P415_TEXT, font);
        }
        if (r + 1 < rows_n)
            fb_line(fb, x, ry + row_h[r], x + tw - 1, ry + row_h[r], 1,
                    C_P415_TABLE_GRID);
        ry += row_h[r];
    }
    int bx, by, bw, bh;
    doc18_full_prev_rect(px, py, pw, ph, &bx, &by, &bw, &bh);
    ui_chip(fb, bx, by, bw, bh, "‹ 上一页",
            page_i > 0 ? C_BTN : C_PANEL, page_i > 0 ? C_BTN_BD : C_LINE,
            page_i > 0 ? C_TEXT : 0xFF6E7F96u, 24);
    int prev_x = bx;
    doc18_full_next_rect(px, py, pw, ph, &bx, &by, &bw, &bh);
    ui_chip(fb, bx, by, bw, bh, "下一页 ›",
            page_i + 1 < pages ? C_BTN : C_PANEL,
            page_i + 1 < pages ? C_BTN_BD : C_LINE,
            page_i + 1 < pages ? C_TEXT : 0xFF6E7F96u, 24);
    char pagebuf[80];
    snprintf(pagebuf, sizeof(pagebuf), "第 %d / %d 页", page_i + 1, pages);
    int left = px + 32, right = prev_x - 24;
    if (right > left + 160)
        tx_draw_center_px(fb, (left + right) / 2, py + ph - 58, right - left,
                          pagebuf, C_P415_SUB, 24);
}

static void ui_doc18_point_popup(Xc2Fb *fb, const Xc2Spec *sp, int bucket) {
    int map = sp->doc_point_map, pid = sp->doc_point_pid;
    int ids[64];
    int total_n = map >= 0 && pid >= 0 ? d18_map_point_doc_entries(map, pid, bucket, sp->doc_area, ids, 64) : 0;
    if (total_n <= 0) return;
    int W = xc2_ui_width(sp);
    fb_fill(fb, 0, 88, W, 992, 0xCC060C16u);
    if (sp->doc_point_kind == 2 && (bucket == 4 || bucket == 9)) {
        if (bucket == 4)
            ui_doc18_collect_full(fb, sp, W, sp->doc_target_id, total_n);
        else
            ui_doc18_salvage_full(fb, sp, W, sp->doc_target_id, total_n);
        return;
    }
    int n = total_n;
    if (n > 7) n = 7;
    int px, py, pw, ph;
    doc18_point_modal_rect(W, n, &px, &py, &pw, &ph);
    fb_round_rect(fb, px, py, pw, ph, 20, C_PANEL, C18_POPUP_BD, 3);
    fb_fill(fb, px + 20, py + 14, pw - 40, 4, C_GOLD);
    char title[128], sub[256], buf[128];
    snprintf(title, sizeof(title), "点位资料 · %d 条", n);
    tx_draw(fb, px + 32, py + 28, title, C_TEXT);
    const char *mt = map >= 0 ? xm_map_title(map) : "";
    snprintf(sub, sizeof(sub), "%s · %s", mt && mt[0] ? mt : "内置地图", ui_bucket_label(bucket));
    tx_draw_clip_px(fb, px + 32, py + 68, pw - 180, sub, C_DIM, 24);
    int x, y, w, h;
    doc18_point_close_rect(px, py, pw, &x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "×", 0);
    for (int i = 0; i < n; ++i) {
        doc18_point_row_rect_w(px, py, pw, i, &x, &y, &w, &h);
        fb_round_rect(fb, x, y, w, h, 10, C_PANEL2, C_LINE, 1);
        snprintf(buf, sizeof(buf), "%d", i + 1);
        tx_draw(fb, x + 18, y + 16, buf, C_GOLD);
        tx_draw_clip(fb, x + 60, y + 16, w - 230, xm_entry_name(ids[i]), C_TEXT);
        tx_draw(fb, x + w - 150, y + 18,
                (bucket == 4 || bucket == 9) ? "打开 ›" : "查看资料 ›", C_GOLD);
    }
    tx_draw_clip(fb, px + 24, py + ph - 52, pw - 48,
                 (bucket == 4 || bucket == 9)
                     ? "点条目直接打开完整内容；关闭返回原地图并保留楼层。"
                     : "点条目进入完整资料；关闭返回原地图并保留楼层。", C_DIM);
}

static void ui_doc18_map_flow(Xc2Fb *fb, const Xc2Spec *sp) {
    int b = sp->doc_bucket;
    if (p4d_state() != 1) {
        int W = xc2_ui_width(sp);
        ui_doc18_step_bar(fb, W, 0);
        tx_draw_center(fb, W / 2, 430, W - 160, "本地资料索引不可用", C_WARN);
        return;
    }
    if (sp->doc_area < 0 || sp->doc_area >= p4d_area_group_count(b)) {
        ui_doc18_region_picker(fb, sp, b);
    } else if (sp->doc_map < 0) {
        ui_doc18_map_list(fb, sp, b);
    } else {
        ui_doc18_map_view(fb, sp, b);
        if (sp->doc_chest_kind) render_doc18_chest_popup(fb, sp);
        if (sp->doc_point_kind) ui_doc18_point_popup(fb, sp, b);
    }
}

static void ui_button_px(Xc2Fb *fb, int x, int y, int w, int h, const char *label,
                         int active, int enabled, int px) {
    uint32_t fill = active ? C_ACTIVE_BG : C_BTN;
    uint32_t border = active ? C_ACTIVE_BD : C_BTN_BD;
    uint32_t fg = active ? C_GOLD : C_TEXT;
    if (!enabled) { fill = C_PANEL; border = C_LINE; fg = 0xFF6E7F96u; }
    fb_round_rect(fb, x, y, w, h, 10, fill, border, 2);
    tx_draw_center_px(fb, x + w / 2, small_text_y(y, h, px), w - 8, label, fg, px);
}

static void ui_right_text(Xc2Fb *fb, int right, int y, const char *text, uint32_t color, int px) {
    if (!text) return;
    int tw = tx_width_px(text, px);
    tx_draw_clip_px(fb, right - tw, y, tw + 4, text, color, px);
}

static void ui_hub_header(Xc2Fb *fb, const Xc2Spec *sp, const char *back,
                          const char *title, const char *meta, const char *subtitle) {
    int W = xc2_ui_width(sp);
    int x, y, w, h;
    doc18_hub_back_rect(&x, &y, &w, &h);
    ui_button_px(fb, x, y, w, h, back, 0, 1, 20);
    tx_draw_clip_px(fb, 244, 118, W - 520, title, C_TEXT, 30);
    if (meta) ui_right_text(fb, W - 24, 126, meta, C_DIM, 21);
    if (subtitle && subtitle[0]) tx_draw_clip_px(fb, 24, 174, W - 48, subtitle, C_DIM, 20);
}

static void ui_hub_pager(Xc2Fb *fb, int W, int y, int kind, int page, int pages, const char *center) {
    int x, yy, w, h;
    if (kind == 0) { /* 12-card category page */
        doc18_cat_pager(1, W, &x, &yy, &w, &h);
        ui_button_px(fb, x, yy, w, h, "‹ 上一页", 0, page > 1, 22);
        doc18_cat_pager(0, W, &x, &yy, &w, &h);
        ui_button_px(fb, x, yy, w, h, "下一页 ›", 0, page < pages, 22);
    } else if (kind == 1) { /* 6-row hub list */
        doc18_hub_pager(1, W, &x, &yy, &w, &h);
        ui_button_px(fb, x, yy, w, h, "‹ 上一页", 0, page > 1, 22);
        doc18_hub_pager(0, W, &x, &yy, &w, &h);
        ui_button_px(fb, x, yy, w, h, "下一页 ›", 0, page < pages, 22);
        yy = 868;
    } else { /* 7-row challenge list */
        doc18_challenge_pager(1, W, &x, &yy, &w, &h);
        ui_button_px(fb, x, yy, w, h, "‹ 上一页", 0, page > 1, 22);
        doc18_challenge_pager(0, W, &x, &yy, &w, &h);
        ui_button_px(fb, x, yy, w, h, "下一页 ›", 0, page < pages, 22);
        yy = 926;
    }
    tx_draw_center_px(fb, W / 2, yy, 660, center, C_TEXT, 22);
    (void)y;
}

static void ui_hub_empty(Xc2Fb *fb, int W, const char *message) {
    fb_round_rect(fb, 24, 300, W - 48, 240, 14, C_PANEL, C_LINE, 2);
    tx_draw_center(fb, W / 2, 386, W - 160, message, C_TEXT);
    tx_draw_center(fb, W / 2, 434, W - 160, "可返回上一级重新选择。", C_DIM);
}

static void ui_doc18_cat_page(Xc2Fb *fb, const Xc2Spec *sp, int bucket, int filter) {
    int W = xc2_ui_width(sp);
    char title[160], meta[160], sub[220], name[96], buf[96];
    int n = p4d_cat_group_count(bucket, filter);
    int is_flower = bucket == 12;
    snprintf(title, sizeof(title), "%s · %s · 选择分类",
             is_flower ? "第 1 层" : "第 2 层",
             is_flower ? "花的零件" : (bucket == 6 && filter == 1 ? "物品" : "武器"));
    snprintf(meta, sizeof(meta), "%d 条 · %d 个分类位", p4d_filter_total(bucket, filter), n);
    snprintf(sub, sizeof(sub), "分类来自本地字段；空值归入「未标注」。每页 12 个分类，整卡可点。");
    ui_hub_header(fb, sp, is_flower ? "‹ 资料首页" :
                  (bucket == 6 && filter == 1 ? "‹ 物品/武器入口" : "‹ 物品/武器入口"),
                  title, meta, sub);
    int x, y, w, h;
    doc18_hub_all_rect(W, &x, &y, &w, &h);
    snprintf(buf, sizeof(buf), "全部 %d 条", p4d_filter_total(bucket, filter));
    ui_button_px(fb, x, y, w, h, buf, 0, 1, 22);
    if (p4d_state() != 1 || n <= 0) { ui_hub_empty(fb, W, "本地分类数据不可用"); return; }
    int start = sp->doc_cat_off;
    if (start < 0 || start >= n) start = 0;
    start = (start / 12) * 12;
    for (int i = 0; i < 12; ++i) {
        int gi = start + i;
        if (gi >= n) break;
        doc18_cat_tile_rect(i, W, &x, &y, &w, &h);
        fb_round_rect(fb, x, y, w, h, 14, C_PANEL2, C_LINE, 2);
        const char *nm = p4d_cat_group_name(bucket, filter, gi);
        if (nm && strcmp(nm, "未标注") == 0) {
            snprintf(name, sizeof(name), "未标注（%s为空）",
                     bucket == 12 ? "种类" : "sub");
            nm = name;
        }
        tx_draw_clip_px(fb, x + 18, y + 14, w - 36, nm, C_TEXT, 25);
        snprintf(buf, sizeof(buf), "%d 条", p4d_cat_group_total(bucket, filter, gi));
        tx_draw_px(fb, x + 18, y + 62, buf, C_GOLD, 34);
        tx_draw_clip_px(fb, x + w - 150, y + 98, 138, "进入列表 ›", C_DIM, 20);
    }
    int pages = (n + 11) / 12;
    snprintf(buf, sizeof(buf), "第 %d / %d 页 · 共 %d 个分类位", start / 12 + 1, pages, n);
    ui_hub_pager(fb, W, 850, 0, start / 12 + 1, pages, buf);
    tx_draw_clip(fb, 24, 950, W - 48,
                 is_flower ? "分类与计数来自本地数据库的种类字段；未标注不并入其他类别。" :
                 "物品/武器各自使用本地 sub 字段；两类不混排。", C_DIM);
}

static void ui_doc18_hub_entry(Xc2Fb *fb, const Xc2Spec *sp) {
    int W = xc2_ui_width(sp);
    char buf[96], meta[96];
    int n_items = p4d_cat_group_count(6, 1);
    int n_weapons = p4d_cat_group_count(6, 2);
    snprintf(meta, sizeof(meta), "本地资料 %d 条", p4d_bucket_total(6));
    ui_hub_header(fb, sp, "‹ 资料首页", "第 1 层 · 物品 / 武器 · 选择大类", meta,
                  "第 1 层 · 两个独立大类入口；物品和武器不混排，各自进入分类页、列表和详情。");
    for (int i = 0; i < 2; ++i) {
        int x, y, w, h, bx, by, bw, bh;
        doc18_entry_card_rect(i, W, &x, &y, &w, &h);
        doc18_entry_btn_rect(i, W, &bx, &by, &bw, &bh);
        fb_round_rect(fb, x, y, w, h, 18, C_PANEL2, C_LINE, 2);
        tx_draw_px(fb, x + 28, y + 22, i == 0 ? "物品" : "武器", C_TEXT, 34);
        snprintf(buf, sizeof(buf), "%d 条", p4d_filter_total(6, i == 0 ? 1 : 2));
        tx_draw_px(fb, x + 28, y + 66, buf, C_GOLD, 28);
        snprintf(buf, sizeof(buf), i == 0 ? "按本地 sub 分为 %d 个分类位" :
                                           "按本地武器种类分为 %d 类", i == 0 ? n_items : n_weapons);
        tx_draw_clip_px(fb, x + 28, y + 112, w - 56, buf, C_DIM, 21);
        tx_draw_clip_px(fb, x + 28, y + 148, w - 56,
                        i == 0 ? "饰品 · 收藏道具 · 辅助核心 · 收纳包道具…" :
                                 "圣杯之剑 · 弯刀 · 花之臂 · 大剑 · 长枪…", C_DIM, 20);
        tx_draw_clip_px(fb, x + 28, y + 184, w - 56,
                        i == 0 ? "进入后先选物品分类，再进入列表。" :
                                 "进入后先选武器种类，再进入列表。", C_DIM, 18);
        ui_button_px(fb, bx, by, bw, bh, i == 0 ? "进入物品分类 ›" : "进入武器分类 ›", 1, 1, 24);
    }
    tx_draw_clip(fb, 24, 610, W - 48,
                 "大类入口：物品 / 武器各自独立；物品按 sub 分 11 类，武器按本地武器种类分 32 类。", C_DIM);
    tx_draw_clip(fb, 24, 644, W - 48,
                 "返回：本页返回资料首页；分类页返回本页；列表返回分类页；详情返回列表。", C_DIM);
}

static void ui_doc18_hub_list(Xc2Fb *fb, const Xc2Spec *sp, int bucket) {
    int W = xc2_ui_width(sp);
    char title[160], meta[128], buf[160], cat[96];
    int filter = bucket == 6 ? (sp->doc_filter == 2 ? 2 : 1) : 0;
    int catg = sp->doc_cat;
    int total = p4d_cat_list_total(bucket, filter, catg);
    const char *cn = catg >= 0 ? p4d_cat_group_name(bucket, filter, catg) : "全部";
    int is_flower = bucket == 12;
    int is_weapon = bucket == 6 && filter == 2;
    snprintf(title, sizeof(title), "%s · %s · %s",
             is_flower ? "第 2 层" : "第 3 层",
             is_flower ? "花的零件" : (is_weapon ? "武器" : "物品"), cn);
    snprintf(meta, sizeof(meta), "%d 条", total);
    if (is_flower)
        snprintf(buf, sizeof(buf), "该种类列表，每页 6 条；整行可点，详情显示完整效果与字段。");
    else if (is_weapon)
        snprintf(buf, sizeof(buf), "每页 6 把；显示等级、晶片与战斗数值；特殊效果有值时单独显示。");
    else
        snprintf(buf, sizeof(buf), "每页 6 条；整行可点；稀有度、种类与效果摘要显示在行内。");
    ui_hub_header(fb, sp, is_flower ? "‹ 分类页" : "‹ 分类页", title, meta, buf);
    int x, y, w, h;
    snprintf(cat, sizeof(cat), "分类：%s", cn);
    ui_button_px(fb, 24, 194, 320, 48, cat, 1, 1, 21);
    ui_button_px(fb, W - 284, 194, 260, 48, is_weapon ? "更换武器种类" : "更换分类", 0, 1, 21);
    P4dEntry rows[6];
    int got = p4d_cat_list_page(bucket, filter, catg, sp->doc_off, 6, rows, &total);
    if (got <= 0) {
        ui_hub_empty(fb, W, "该分类当前没有本地条目");
    }
    for (int i = 0; i < got; ++i) {
        int id = rows[i].id;
        doc18_hub_row_rect(i, W, &x, &y, &w, &h);
        fb_round_rect(fb, x, y, w, h, 10, C_PANEL2, C_LINE, 1);
        const char *raw = xm_entry_raw(id);
        if (is_flower) {
            char eff[256], energy[48], book[128];
            int he = ui_raw_field(raw, "效果说明", eff, sizeof(eff));
            int hn = ui_raw_field(raw, "能量使用量", energy, sizeof(energy));
            int hb = ui_raw_field(raw, "技术书", book, sizeof(book));
            tx_draw_clip_px(fb, x + 16, y + 8, w - 360, xm_entry_name(id), C_TEXT, 24);
            tx_draw_clip_px(fb, x + 16, y + 48, w - 420, he ? eff : "本地效果未收录", C_DIM, 20);
            if (hn) {
                snprintf(buf, sizeof(buf), "能量 %s", energy);
                ui_chip(fb, x + w - 176, y + 12, 140, 38, buf, C_PANEL, C_LINE, C_GOLD, 20);
            }
            if (hb) tx_draw_clip_px(fb, x + w - 430, y + 56, 390, book, C_DIM, 18);
        } else if (is_weapon) {
            char lvl[32], core[96], atk[48], stab[48], crit[48], blk[48], special[192];
            int hl = ui_raw_field(raw, "武器级别", lvl, sizeof(lvl));
            int hc = ui_raw_field(raw, "核心晶片", core, sizeof(core));
            int ha = ui_raw_field(raw, "攻击力", atk, sizeof(atk));
            int hs = ui_raw_field(raw, "稳定性", stab, sizeof(stab));
            int hcr = ui_raw_field(raw, "暴击率", crit, sizeof(crit));
            int hb = ui_raw_field(raw, "格挡率", blk, sizeof(blk));
            int hsp = ui_raw_field(raw, "特殊效果", special, sizeof(special));
            tx_draw_clip_px(fb, x + 16, y + 8, w - 40, xm_entry_name(id), C_TEXT, 24);
            snprintf(buf, sizeof(buf), "%s%s%s%s",
                     rows[i].sub && rows[i].sub[0] ? rows[i].sub : "武器",
                     hl ? " · Lv" : "", hl ? lvl : "",
                     hc ? " · 核心晶片 " : "");
            size_t bl = strlen(buf);
            if (hc) snprintf(buf + bl, sizeof(buf) - bl, "%s", core);
            tx_draw_clip_px(fb, x + 16, y + 46, w * 45 / 100, buf, C_DIM, 19);
            snprintf(buf, sizeof(buf), "攻击 %s　稳定 %s　暴击 %s　格挡 %s",
                     ha ? atk : "-", hs ? stab : "-", hcr ? crit : "-", hb ? blk : "-");
            tx_draw_clip_px(fb, x + w * 48 / 100, y + 10, w * 43 / 100, buf, C_TEXT, 19);
            if (hsp) {
                snprintf(buf, sizeof(buf), "特殊：%s", special);
                tx_draw_clip_px(fb, x + w * 48 / 100, y + 44, w * 43 / 100, buf, C_GOLD, 18);
            }
        } else {
            char kind[64], rar[32], price[32], eff[256], desc[256];
            int hk = ui_raw_field(raw, "种类", kind, sizeof(kind));
            int hr = ui_raw_field(raw, "稀有度", rar, sizeof(rar));
            int hp = ui_raw_field(raw, "出售价格", price, sizeof(price));
            int he = ui_raw_field(raw, "效果说明", eff, sizeof(eff));
            int hd = ui_raw_field(raw, "说明", desc, sizeof(desc));
            uint32_t rf, rb, rfcol;
            ui_rarity_colors(hr ? rar : "", &rf, &rb, &rfcol);
            tx_draw_clip_px(fb, x + 16, y + 8, w * 48 / 100, xm_entry_name(id), C_TEXT, 24);
            snprintf(buf, sizeof(buf), "种类 %s%s%s", hk ? kind : "未标注",
                     hp ? " · 出售价格 " : "", hp ? price : "");
            tx_draw_clip_px(fb, x + 16, y + 46, w * 48 / 100, buf, C_DIM, 19);
            tx_draw_clip_px(fb, x + w * 52 / 100, y + 28, w * 38 / 100,
                            he ? eff : (hd ? desc : "本地效果未收录"), C_GOLD, 21);
            if (hr) ui_chip(fb, x + w - 136, y + 10, 88, 36, rar, rf, rb, rfcol, 19);
        }
        tx_draw_px(fb, x + w - 26, y + 28, "›", C_GOLD, 28);
    }
    int pages = (total + 5) / 6;
    if (pages < 1) pages = 1;
    int page = sp->doc_off / 6 + 1;
    snprintf(buf, sizeof(buf), "第 %d / %d 页 · 共 %d 条", page, pages, total);
    ui_hub_pager(fb, W, 856, 1, page, pages, buf);
    if (is_flower)
        tx_draw_clip(fb, 24, 952, W - 48,
                     "列表只显示名称、效果摘要、能量与技术书；完整字段进入详情，不把长效果挤成小字。", C_DIM);
    else if (is_weapon)
        tx_draw_clip(fb, 24, 952, W - 48,
                     "武器没有稀有度字段；不伪造稀有度颜色。特殊效果无值时不显示。", C_DIM);
    else
        tx_draw_clip(fb, 24, 952, W - 48,
                     "物品列表只列物品；普通灰蓝 / 稀有蓝 / 史诗紫；详情返回后保留分类与页码。", C_DIM);
}

static void ui_doc18_challenge_list(Xc2Fb *fb, const Xc2Spec *sp) {
    int W = xc2_ui_width(sp);
    char title[128], meta[128], buf[192];
    int total = p4d_filter_total(11, 0);
    snprintf(title, sizeof(title), "挑战战斗 · %d 条", total);
    snprintf(meta, sizeof(meta), "按本地挑战列表顺序 · 不按波次分组");
    ui_hub_header(fb, sp, "‹ 资料首页", title, meta,
                  "挑战战斗按本地挑战列表显示难度星级；SPECIAL BATTLE 原样保留。");
    fb_round_rect(fb, 24, 196, W - 48, 94, 12, C18_INFO, C_LINE, 2);
    tx_draw_clip_px(fb, 40, 202, W - 80, "通用开启条件（本地挑战战斗页 · 概述原文要点）", C_GOLD, 19);
    tx_draw_clip_px(fb, 40, 224, W - 80, "1. 购买 Expansion Pass 并更新 1.5.0 版本", C_TEXT, 18);
    tx_draw_clip_px(fb, 40, 244, W - 80, "2. 领取「诺彭的挑战书」", C_TEXT, 18);
    tx_draw_clip_px(fb, 40, 264, W - 80, "3. 主线剧情第 4 章后，前往英维迪亚·卡拉姆遗迹解锁挑战战斗", C_TEXT, 18);
    P4dEntry rows[7];
    int got = p4d_list_page(11, 0, sp->doc_off, 7, rows, &total);
    if (got <= 0) ui_hub_empty(fb, W, "挑战战斗当前没有本地条目");
    for (int i = 0; i < got; ++i) {
        int x, y, w, h;
        doc18_challenge_row_rect(i, W, &x, &y, &w, &h);
        fb_round_rect(fb, x, y, w, h, 10, C_PANEL2, C_LINE, 1);
        tx_draw_clip_px(fb, x + 18, y + 12, w * 52 / 100, rows[i].name, C_TEXT, 25);
        tx_draw_px(fb, x + w * 56 / 100, y + 20, "难度", C_DIM, 19);
        const char *diff = rows[i].sub && rows[i].sub[0] ? rows[i].sub : "本地资料未收录";
        tx_draw_px(fb, x + w * 64 / 100, y + 12, diff, C_GOLD, 26);
        tx_draw_px(fb, x + w - 28, y + 18, "›", C_GOLD, 28);
    }
    int pages = (total + 6) / 7;
    if (pages < 1) pages = 1;
    int page = sp->doc_off / 7 + 1;
    snprintf(buf, sizeof(buf), "第 %d / %d 页 · 共 %d 条挑战战斗", page, pages, total);
    ui_hub_pager(fb, W, 914, 2, page, pages, buf);
    tx_draw_clip(fb, 24, 1000, W - 48,
                 "24 条星数原文 + 3 条 SPECIAL BATTLE；不按波次分类。", C_DIM);
}

/* --------------------------------------------------------------------------------------------- */
/* P4.3 local documentation home: the “资料” tab opens here, never the old long list. */
static void render_home(Xc2Fb *fb, const Xc2Spec *sp) {
    int W = xc2_ui_width(sp);
    int x, y, w, h;
    tx_draw_s(fb, 24, 104, "资料首页", C_GOLD, 2);
    home_search_rect(W, &x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "搜索全库", 0);
    char line[256];
    if (p4d_state() == 1) {
        snprintf(line, sizeof(line),
                 "xc2-local 本地版 · %d 条可见资料 · %d 个大类 · 隐藏攻略不进入正常分类",
                 p4d_bucket_total(0) + p4d_bucket_total(1) + p4d_bucket_total(2) +
                 p4d_bucket_total(3) + p4d_bucket_total(4) + p4d_bucket_total(5) +
                 p4d_bucket_total(6) + p4d_bucket_total(7) + p4d_bucket_total(8) +
                 p4d_bucket_total(9) + p4d_bucket_total(10) + p4d_bucket_total(11) +
                 p4d_bucket_total(12),
                 p4d_bucket_count());
    } else {
        snprintf(line, sizeof(line), "分类索引不可用；仍可点“搜索全库”使用继承资料详情");
    }
    tx_draw_clip(fb, 24, 176, W - 48, line, p4d_state() == 1 ? C_DIM : C_WARN);
    int nb = p4d_bucket_count();
    for (int i = 0; i < nb; ++i) {
        home_tile_rect(i, W, &x, &y, &w, &h);
        fb_round_rect(fb, x, y, w, h, 14, C_PANEL2, C_LINE, 2);
        tx_draw_clip(fb, x + 16, y + 6, w - 48, p4d_bucket_name(i), C_TEXT);
        tx_draw(fb, x + w - 32, y + 6, ">", C_ACCENT);
        char cnt[64];
        snprintf(cnt, sizeof(cnt), "%d 条", p4d_bucket_total(i));
        tx_draw_s(fb, x + 16, y + 44, cnt, C_GOLD, 2);
        tx_draw_clip(fb, x + 16, y + 116, w - 32, "点按查看分类", C_DIM);
    }
    if (p4d_state() != 1)
        tx_draw_center(fb, W / 2, 460, W - 200,
                       p4d_state() < 0 ? "doc-index.bin 校验失败，首页分类不可用" :
                                         "正在读取本地分类索引", C_WARN);
    tx_draw_clip(fb, 24, 1016, W - 48,
                 "来源：xc2-local 当前本地版内嵌数据库 · 离线只读 · 分类只使用已有字段", C_DIM);
}

/* --------------------------------------------------------------------------------------------- */
static void render_doc(Xc2Fb *fb, const Xc2Spec *sp) {
    int W = xc2_ui_width(sp);
    int b = sp->doc_bucket;
    if (b == 2 || b == 5) {
        if (sp->doc_map_mode) {
            ui_doc18_map_flow(fb, sp);
            return;
        }
        if (p4d_state() != 1 || sp->doc_area < 0 ||
            sp->doc_area >= p4d_area_group_count(b))
            render_doc18_area_picker(fb, sp, b);
        else
            render_doc18_area_list(fb, sp, b);
        return;
    }
    if (b == 3 || b == 4 || b == 9) {
        ui_doc18_map_flow(fb, sp);
        return;
    }
    if (b == 11) {
        ui_doc18_challenge_list(fb, sp);
        return;
    }
    if (b == 12) {
        if (sp->doc_cat == -2) ui_doc18_cat_page(fb, sp, 12, 0);
        else ui_doc18_hub_list(fb, sp, 12);
        return;
    }
    if (b == 6) {
        if (sp->doc_filter == 0) ui_doc18_hub_entry(fb, sp);
        else if (sp->doc_cat == -2) ui_doc18_cat_page(fb, sp, 6, sp->doc_filter == 2 ? 2 : 1);
        else ui_doc18_hub_list(fb, sp, 6);
        return;
    }
    int x, y, w, h;
    doc_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回首页", 0);
    char title[192], pagebuf[80];
    int total = p4d_filter_total(b, sp->doc_filter);
    int nf = p4d_filter_count(b);
    if (b == 1 && sp->doc_filter >= 1 && sp->doc_filter < nf)
        snprintf(title, sizeof(title), "%s · %d 条", p4d_filter_label(b, sp->doc_filter), total);
    else
        snprintf(title, sizeof(title), "%s · %d 条", p4d_bucket_name(b), total);
    tx_draw_clip(fb, 184, 120, W - 200, title, C_TEXT);
    if (p4d_state() != 1) {
        tx_draw_center(fb, W / 2, 480, W - 200,
                       "本地分类索引不可用，请返回首页使用搜索", C_WARN);
        return;
    }
    int first_filter = (b == 1) ? 1 : 0; /* blades: no ungrouped flat "all 118" chip */
    int shown_filters = nf - first_filter;
    if (shown_filters < 1) shown_filters = 1;
    for (int i = first_filter; i < nf; ++i) {
        doc_filter_rect(i - first_filter, shown_filters, W, &x, &y, &w, &h);
        char label[80];
        const char *fl = p4d_filter_label(b, i);
        if (b == 1 && i == 3 && strcmp(fl, "Expansion Pass 异刃") == 0)
            fl = "Expansion Pass"; /* keep count visible on narrow width */
        if (b == 1 && i == 5 && strcmp(fl, "Nintendo Switch 2 Edition") == 0)
            fl = "Switch 2 Edition"; /* readable chip; audit keeps the full local name */
        snprintf(label, sizeof(label), "%s %d", fl, p4d_filter_total(b, i));
        draw_button(fb, x, y, w, h, label, sp->doc_filter == i);
    }
    P4dEntry rows[XC2_DOC_ROWS];
    int t = 0;
    int row_n = (b == 1) ? XC2_BLADE_ROWS : XC2_DOC_ROWS;
    int got = p4d_list_page(b, sp->doc_filter, sp->doc_off, row_n, rows, &t);
    if (t == 0)
        tx_draw_center(fb, W / 2, 470, W - 200, "该分类当前没有本地条目", C_DIM);
    for (int i = 0; i < got && i < row_n; ++i) {
        if (b == 1) blade_row_rect(i, W, &x, &y, &w, &h);
        else doc_row_rect_n(i, shown_filters, W, &x, &y, &w, &h);
        fb_round_rect(fb, x, y, w, h, 10, C_PANEL2, C_LINE, 1);
        const char *badge = rows[i].sub[0] ? rows[i].sub : (b == 3 ? "宝箱" : "空字段");
        int bw = tx_width(badge);
        if (bw > 270) bw = 270;
        if (b == 1) {
            /* Blade roster rows are two-line cards: real name + raw sub on the
             * first line, six roster columns summarized on the second. */
            int bx = x + w - 16 - bw;
            char meta[320];
            if (sp->doc_filter == 6)
                snprintf(meta, sizeof(meta), "牵绊圆环附页 · 返回主异刃查看完整分组 · %s", rows[i].area);
            else
                ui_copy_cstr(meta, sizeof(meta), rows[i].area);
            tx_draw_clip(fb, bx, y + 4, bw, badge, C_GOLD);
            tx_draw_clip(fb, x + 16, y + 4, bx - x - 28, rows[i].name, C_TEXT);
            tx_draw_clip(fb, x + 16, y + 42, w - 32, meta, C_DIM);
            continue;
        }
        int aw = rows[i].area[0] ? tx_width(rows[i].area) : 0;
        int bx = x + w - 16 - bw;
        int ax = bx - 18 - aw;
        if (aw > 0) {
            if (aw > 200) aw = 200;
            ax = bx - 18 - aw;
            tx_draw_clip(fb, ax, y + 13, aw, rows[i].area, C_DIM);
        }
        tx_draw_clip(fb, bx, y + 13, bw, badge, C_GOLD);
        tx_draw_clip(fb, x + 16, y + 13, (aw > 0 ? ax : bx) - x - 28, rows[i].name, C_TEXT);
    }
    int pages = (t + row_n - 1) / row_n;
    if (pages < 1) pages = 1;
    int page = sp->doc_off / row_n + 1;
    doc_prev_rect(&x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "上页", 0, page > 1);
    doc_next_rect(W, &x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "下页", 0, page < pages);
    snprintf(pagebuf, sizeof(pagebuf), "第 %d/%d 页 · 共 %d 条", page, pages, t);
    tx_draw_center(fb, W / 2, 952, 420, pagebuf, C_TEXT);
    tx_draw_clip(fb, 24, 1014, W - 48,
                 b == 1 ? "异刃名册按本地 bladeTypes 分组 · 圆环附页独立 · 详情按真实区块分页"
                        : "本地索引只读 · 点行查看详情 · 详情返回后保留当前分类与分页", C_DIM);
    if (b == 3 && sp->doc_chest_kind)
        render_doc18_chest_popup(fb, sp);
}

/* --------------------------------------------------------------------------------------------- */
int xc2_detail_tabs_layout(int id, int tab_off, Xc2TabHit *out, int max) {
    int n = xm_tab_count(id);
    if (n <= 0) return 0;
    if (tab_off < 0) tab_off = 0;
    if (tab_off >= n) tab_off = n - 1;
    int x = DETAIL_TAB_X0;
    int cnt = 0;
    for (int t = tab_off; t < n && cnt < max; ++t) {
        const char *ti = xm_tab_title(id, t);
        int w = tx_width(ti) + 24;
        if (w < 72) w = 72;
        if (x + w > DETAIL_TAB_X1) break;
        out[cnt].tab = t;
        out[cnt].x = x;
        out[cnt].y = DETAIL_TAB_Y;
        out[cnt].w = w;
        out[cnt].h = DETAIL_TAB_H;
        ++cnt;
        x += w + 8;
    }
    return cnt;
}

static char g_doc[XC2_DOC_CAP];

int xc2_detail_doc_width(const Xc2Spec *sp) {
    int W = xc2_ui_width(sp);
    if (!sp || sp->detail_raw) return W - 88;
    P4lImageView img;
    return p4l_load_image(sp->detail_id, &img) == P4L_OK ? W - 680 : W - 88;
}

int xc2_detail_doc_lines(const Xc2Spec *sp) {
    if (!sp || sp->detail_raw) return XC2_DETAIL_MAX_LINES;
    return p4l_entry_state(sp->detail_id) == P4L_OK ? 15 : XC2_DETAIL_MAX_LINES;
}

static void ui_detail_panel_title(Xc2Fb *fb, int x, int y, int w, const char *label) {
    tx_draw_clip_px(fb, x + 24, y + 14, w - 48, label, C_GOLD, 24);
}

static void ui_detail_field(Xc2Fb *fb, const char *raw, const char *key,
                            int lx, int vx, int y, int vw, uint32_t vfg) {
    char val[320];
    const char *v = ui_raw_field(raw, key, val, sizeof(val)) ? val : "本地资料未收录";
    tx_draw_px(fb, lx, y, key, C_DIM, 21);
    tx_draw_clip_px(fb, vx, y, vw, v, vfg, 23);
}

static void ui_detail_effect(Xc2Fb *fb, const char *raw, const char *key,
                             int x, int y, int w, int h) {
    char val[512];
    const char *v = ui_raw_field(raw, key, val, sizeof(val)) ? val : "本地资料未收录";
    ui_wrap_px(fb, x + 24, y + 52, w - 48, 2, 38, v,
               strcmp(v, "本地资料未收录") == 0 ? C_DIM : C_TEXT, 30);
    (void)h;
}

static void ui_detail_names_panel(Xc2Fb *fb, const Xc2Spec *sp, const char *raw,
                                  int y, int h, int include_weapon_art, const char *kind_label) {
    int W = xc2_ui_width(sp);
    int x = 24, w = W - 48;
    int lx = 48, rx = W / 2 + 8;
    int lv = 210, rv = W / 2 + 170;
    fb_round_rect(fb, x, y, w, h, 14, C_PANEL2, C_LINE, 2);
    ui_detail_panel_title(fb, x, y, w, "名称与编号（本地原文）");
    ui_detail_field(fb, raw, "简体中文名", lx, lv, y + 62, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "繁体中文名", rx, rv, y + 62, W / 2 - 190, C_TEXT);
    ui_detail_field(fb, raw, "日文名", lx, lv, y + 110, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "英文名", rx, rv, y + 110, W / 2 - 190, C_TEXT);
    {
        char idbuf[32];
        const char *idv = ui_raw_field(raw, "ID", idbuf, sizeof(idbuf)) ? idbuf : 0;
        char fallback[32];
        if (!idv) {
            snprintf(fallback, sizeof(fallback), "%d", sp->detail_id);
            idv = fallback;
        }
        tx_draw_px(fb, lx, y + 158, "ID", C_DIM, 21);
        tx_draw_clip_px(fb, lv, y + 158, W / 2 - 230, idv, C_TEXT, 23);
    }
    if (include_weapon_art) {
        ui_detail_field(fb, raw, "武器立绘", rx, rv, y + 158, W / 2 - 190, C_TEXT);
    } else {
        tx_draw_px(fb, rx, y + 158, "本地类别", C_DIM, 21);
        tx_draw_clip_px(fb, rv, y + 158, W / 2 - 190, kind_label ? kind_label : "", C_TEXT, 23);
    }
}

int xc2_special_detail_page_count(int entry_id, int ui_w) {
    const char *raw = xm_entry_raw(entry_id);
    if (!raw) return 1;
    int n = tx_page_count(raw, ui_w - 96, 11, XC2_DETAIL_LINE_H);
    return n > 0 ? n : 1;
}

static void ui_detail_special_header(Xc2Fb *fb, const Xc2Spec *sp, int id) {
    int W = xc2_ui_width(sp);
    int dx = W - XC2_W;
    int x, y, w, h;
    detail_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回", 0);
    detail_mapjump_rect(&x, &y, &w, &h);
    x += dx;
    int mcount = xm_entry_map_count(id);
    ui_button_px(fb, x, y, w, h, mcount > 0 ? "在地图查看" : "暂无对应地图点位", 0, mcount > 0, 20);
    tx_draw_clip_px(fb, 140, 120, x - 152, xm_entry_name(id), C_TEXT, 28);
}

static void ui_detail_flower(Xc2Fb *fb, const Xc2Spec *sp, int id, const char *raw) {
    ui_detail_special_header(fb, sp, id);
    int W = xc2_ui_width(sp);
    int x = 24, w = W - 48;
    int lx = 48, rx = W / 2 + 8, lv = 210, rv = W / 2 + 170;
    fb_round_rect(fb, x, 176, w, 118, 14, C_PANEL, C_LINE, 2);
    ui_detail_panel_title(fb, x, 176, w, "效果说明（本地原文）");
    ui_detail_effect(fb, raw, "效果说明", x, 176, w, 118);
    fb_round_rect(fb, x, 308, w, 246, 14, C_PANEL2, C_LINE, 2);
    ui_detail_panel_title(fb, x, 308, w, "参数（按本地字段分组）");
    ui_detail_field(fb, raw, "种类", lx, lv, 370, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "能量使用量", lx, lv, 418, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "所需以太结晶", lx, lv, 466, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "结晶化", rx, rv, 370, W / 2 - 190, C_TEXT);
    ui_detail_field(fb, raw, "技术书", rx, rv, 418, W / 2 - 190, C_TEXT);
    char js[32], jk[32], jd[32], v[128];
    int hj = ui_raw_field(raw, "JS", js, sizeof(js));
    int hk = ui_raw_field(raw, "JK", jk, sizeof(jk));
    int hd = ui_raw_field(raw, "JD", jd, sizeof(jd));
    if (hj || hk || hd) {
        snprintf(v, sizeof(v), "JS %s · JK %s · JD %s",
                 !hj ? "未收录" : (strcmp(js, "TRUE") == 0 ? "可用" : "不可用"),
                 !hk ? "未收录" : (strcmp(jk, "TRUE") == 0 ? "可用" : "不可用"),
                 !hd ? "未收录" : (strcmp(jd, "TRUE") == 0 ? "可用" : "不可用"));
        tx_draw_px(fb, rx, 466, "适用异刃", C_DIM, 21);
        tx_draw_clip_px(fb, rv, 466, W / 2 - 190, v, C_TEXT, 22);
    }
    ui_detail_names_panel(fb, sp, raw, 568, 320, 0, "花的零件");
    tx_draw_clip_px(fb, 24, 1004, W - 48, "字段值来自本地数据库原文；空字段不生成占位。", C_DIM, 18);
}

static void ui_detail_item(Xc2Fb *fb, const Xc2Spec *sp, int id, const char *raw) {
    ui_detail_special_header(fb, sp, id);
    int W = xc2_ui_width(sp);
    int x = 24, w = W - 48;
    int lx = 48, rx = W / 2 + 8, lv = 210, rv = W / 2 + 170;
    fb_round_rect(fb, x, 176, w, 224, 14, C_PANEL2, C_LINE, 2);
    ui_detail_panel_title(fb, x, 176, w, "基础（本地字段）");
    ui_detail_field(fb, raw, "种类", lx, lv, 230, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "稀有度", lx, lv, 278, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "出售价格", lx, lv, 326, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "地区1", rx, rv, 230, W / 2 - 190, C_TEXT);
    /* 大类 / 分类 are structural from the visible index, not invented fields. */
    P4dEntry de;
    tx_draw_px(fb, rx, 278, "大类", C_DIM, 21);
    tx_draw_px(fb, rv, 278, "物品", C_TEXT, 23);
    if (p4d_entry_info(id, &de)) {
        tx_draw_px(fb, rx, 326, "分类", C_DIM, 21);
        tx_draw_clip_px(fb, rv, 326, W / 2 - 190, de.sub, C_TEXT, 23);
    }
    fb_round_rect(fb, x, 412, w, 112, 14, C_PANEL, C_GOLD, 2);
    ui_detail_panel_title(fb, x, 412, w, "效果（本地原文）");
    ui_detail_effect(fb, raw, "效果说明", x, 412, w, 112);
    ui_detail_names_panel(fb, sp, raw, 536, 320, 0, "物品");
}

static void ui_detail_weapon(Xc2Fb *fb, const Xc2Spec *sp, int id, const char *raw) {
    ui_detail_special_header(fb, sp, id);
    int W = xc2_ui_width(sp);
    int x = 24, w = W - 48;
    int lx = 48, rx = W / 2 + 8, lv = 210, rv = W / 2 + 170;
    fb_round_rect(fb, x, 176, w, 224, 14, C_PANEL2, C_LINE, 2);
    ui_detail_panel_title(fb, x, 176, w, "武器参数（本地字段）");
    ui_detail_field(fb, raw, "武器种类", lx, lv, 230, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "武器级别", lx, lv, 278, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "攻击力", lx, lv, 326, W / 2 - 230, C_TEXT);
    ui_detail_field(fb, raw, "稳定性", rx, rv, 230, W / 2 - 190, C_TEXT);
    ui_detail_field(fb, raw, "暴击率", rx, rv, 278, W / 2 - 190, C_TEXT);
    ui_detail_field(fb, raw, "格挡率", rx, rv, 326, W / 2 - 190, C_TEXT);
    fb_round_rect(fb, x, 412, w, 154, 14, C_PANEL, C_GOLD, 2);
    ui_detail_panel_title(fb, x, 412, w, "核心晶片与特殊效果");
    ui_detail_field(fb, raw, "核心晶片", lx, lv, 464, w - 280, C_TEXT);
    char eff[384];
    const char *ev = ui_raw_field(raw, "特殊效果", eff, sizeof(eff)) ? eff : "本地资料未收录";
    tx_draw_px(fb, lx, 512, "特殊效果", C_DIM, 21);
    ui_wrap_px(fb, lv, 510, w - 280, 2, 34, ev,
               strcmp(ev, "本地资料未收录") == 0 ? C_DIM : C_TEXT, 25);
    ui_detail_names_panel(fb, sp, raw, 578, 322, 1, "武器");
}

static void ui_detail_challenge(Xc2Fb *fb, const Xc2Spec *sp, int id, const char *raw,
                                const char *diff) {
    ui_detail_special_header(fb, sp, id);
    int W = xc2_ui_width(sp);
    int x = 24, w = W - 48;
    fb_round_rect(fb, x, 176, w, 84, 14, C_PANEL, C_GOLD, 2);
    tx_draw_px(fb, x + 24, 186, "难度星级（本地挑战列表原文）", C_DIM, 20);
    tx_draw_px(fb, x + 24, 212, diff && diff[0] ? diff : "本地资料未收录", C_GOLD, 40);
    tx_draw_clip_px(fb, x + W * 42 / 100, 190, W - x - W * 42 / 100 - 40,
                    "来源：xc2-local「挑战战斗」页 · 挑战列表「名称 · 难易度」", C_TEXT, 19);
    tx_draw_clip_px(fb, x + W * 42 / 100, 220, W - x - W * 42 / 100 - 40,
                    "按原始文字显示；SPECIAL BATTLE 不换算星数。", C_DIM, 18);
    fb_round_rect(fb, x, 272, w, 88, 12, C18_INFO, C_LINE, 2);
    tx_draw_clip_px(fb, x + 18, 278, w - 36, "通用开启条件（本地挑战战斗页 · 概述原文要点）", C_GOLD, 19);
    tx_draw_clip_px(fb, x + 18, 300, w - 36, "1. 购买 Expansion Pass 并更新 1.5.0 版本", C_TEXT, 18);
    tx_draw_clip_px(fb, x + 18, 320, w - 36, "2. 领取「诺彭的挑战书」", C_TEXT, 18);
    tx_draw_clip_px(fb, x + 18, 340, w - 36, "3. 主线剧情第 4 章后，前往英维迪亚·卡拉姆遗迹解锁挑战战斗", C_TEXT, 18);
    fb_round_rect(fb, x, 374, w, 596, 14, C_PANEL2, C_LINE, 2);
    tx_draw_clip_px(fb, x + 24, 384, w - 48, "资料正文 · 按本地页面结构（不按波次分组）", C_GOLD, 24);
    int pages = xc2_special_detail_page_count(id, W);
    int page = sp->detail_page;
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    const char *p = raw;
    for (int i = 0; i < page && p; ++i) {
        const char *next = 0;
        tx_page(0, 0, 0, W - 96, 11, XC2_DETAIL_LINE_H, p, 0, &next);
        if (!next) { p = 0; break; }
        p = next;
    }
    if (p) tx_page(fb, 44, 430, W - 96, 11, XC2_DETAIL_LINE_H, p, C_TEXT, 0);
    int xx, yy, ww, hh;
    detail_prev_rect(&xx, &yy, &ww, &hh);
    draw_button_ext(fb, xx, yy, ww, hh, "上一页", 0, page > 0);
    detail_next_rect(&xx, &yy, &ww, &hh);
    xx += W - XC2_W;
    draw_button_ext(fb, xx, yy, ww, hh, "下一页", 0, page + 1 < pages);
    char pbuf[64];
    snprintf(pbuf, sizeof(pbuf), "第 %d/%d 页 · 不按波次拆分", page + 1, pages);
    tx_draw_center(fb, W / 2, 1002, 560, pbuf, C_TEXT);
}

static void render_detail_special(Xc2Fb *fb, const Xc2Spec *sp, const P4dEntry *de) {
    const char *raw = xm_entry_raw(sp->detail_id);
    if (de->bucket == 12) {
        ui_detail_flower(fb, sp, sp->detail_id, raw);
    } else if (de->bucket == 6) {
        if (de->filter == 2) ui_detail_weapon(fb, sp, sp->detail_id, raw);
        else ui_detail_item(fb, sp, sp->detail_id, raw);
    } else if (de->bucket == 11) {
        ui_detail_challenge(fb, sp, sp->detail_id, raw, de->sub);
    }
}

static void render_detail(Xc2Fb *fb, const Xc2Spec *sp) {
    int x, y, w, h;
    int W = xc2_ui_width(sp);
    int dx = W - XC2_W;
    int local_state = p4l_entry_state(sp->detail_id);
    int local_mode = local_state == P4L_OK;
    P4dEntry dent;
    int has_dent = p4d_entry_info(sp->detail_id, &dent);
    if (has_dent && (dent.bucket == 6 || dent.bucket == 11 || dent.bucket == 12)) {
        render_detail_special(fb, sp, &dent);
        return;
    }
    const char *blade_text = (local_mode && has_dent && dent.bucket == 1) ?
                             p4l_text(sp->detail_id) : 0;
    int blade_sections = blade_text ? xc2_blade_section_count(blade_text) : 0;
    int blade_local = blade_sections > 0;
    int blade_active = sp->detail_tab;
    if (blade_active < 0 || blade_active >= blade_sections) blade_active = 0;
    detail_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回", 0);
    Xc2EntryInfo info;
    int ok = xm_entry_info(sp->detail_id, &info);
    int ntab = xm_tab_count(sp->detail_id);
    char infobuf[128];
    if (local_mode && has_dent) {
        snprintf(infobuf, sizeof(infobuf), "%s · 本地资料",
                 dent.bucket == 1 ? "异刃详情" : (dent.bucket == 0 ? "任务详情" : "资料详情"));
        if (blade_local) snprintf(infobuf, sizeof(infobuf), "异刃详情 · xc2-local 分组资料");
    } else {
        snprintf(infobuf, sizeof(infobuf), "%s · %d栏目",
                 ok ? xm_entry_group(sp->detail_id) : "", ntab);
    }
    int iw = tx_width(infobuf);
    int mapjump_x, mapjump_y, mapjump_w, mapjump_h;
    detail_mapjump_rect(&mapjump_x, &mapjump_y, &mapjump_w, &mapjump_h);
    mapjump_x += dx;
    int mcount = xm_entry_map_count(sp->detail_id);
    int map_ok = has_dent && (dent.bucket == 2 || dent.bucket == 3 || dent.bucket == 4 ||
                              dent.bucket == 5 || dent.bucket == 9) && mcount > 0;
    ui_button_px(fb, mapjump_x, mapjump_y, mapjump_w, mapjump_h,
                 map_ok ? "在地图查看" : "暂无对应地图点位", 0, map_ok, map_ok ? 25 : 20);
    int info_x = mapjump_x - 12 - iw;
    if (info_x > 320) tx_draw(fb, info_x, 122, infobuf, C_DIM);
    int title_max = (info_x > 320 ? info_x : mapjump_x) - 140 - 12;
    tx_draw_clip(fb, 140, 120, title_max, xm_entry_name(sp->detail_id), C_TEXT);

    if (blade_local) {
        /* Real local bladeHtml h2 sections become clickable title tabs. */
        int off = sp->detail_tab_off;
        if (off < 0) off = 0;
        if (off >= blade_sections) off = blade_sections - 1;
        Xc2BladeTabHit bh[32];
        int bnh = xc2_blade_tabs_layout(blade_text, off, W, bh, 32);
        if (bnh > 0 && off + bnh > blade_sections) off = blade_sections - 1;
        xc2_blade_tab_left_rect(&x, &y, &w, &h);
        draw_button_ext(fb, x, y, w, h, "<", 0, off > 0);
        for (int k = 0; k < bnh; ++k) {
            char nm[64];
            xc2_blade_section_name(blade_text, bh[k].tab, nm, sizeof(nm));
            draw_button(fb, bh[k].x, bh[k].y, bh[k].w, bh[k].h, nm,
                        bh[k].tab == blade_active);
        }
        xc2_blade_tab_right_rect(W, &x, &y, &w, &h);
        draw_button_ext(fb, x, y, w, h, ">", 0, off + bnh < blade_sections);
    } else if (local_mode) {
        /* Local text is shaped as one readable document.  The inherited P1 tab
         * strip is intentionally replaced by a clear source/format bar. */
        fb_round_rect(fb, 16, 172, W - 32, 56, 10, C_PANEL, C_LINE, 2);
        const char *what = "本地资料 · 离线只读";
        if (has_dent && dent.bucket == 0) what = "任务详情 · 流程分组 / 图文资料 / 离线只读";
        else if (has_dent && dent.bucket == 1) what = "异刃详情 · 本地数据库已有分类与字段";
        tx_draw_clip(fb, 30, 182, W - 330, what, C_GOLD);
    } else {
        detail_tab_left_rect(&x, &y, &w, &h);
        draw_button_ext(fb, x, y, w, h, "<", 0, sp->detail_tab_off > 0);
        Xc2TabHit hits[48];
        int nh = xc2_detail_tabs_layout(sp->detail_id, sp->detail_tab_off, hits, 48);
        int more = 0;
        if (nh > 0) {
            int last = hits[nh - 1].tab;
            for (int t = last + 1; t < ntab; ++t) {
                int tw = tx_width(xm_tab_title(sp->detail_id, t)) + 24;
                if (tw < 72) tw = 72;
                if (hits[nh - 1].x + hits[nh - 1].w + 8 + tw <= DETAIL_TAB_X1) more = 1;
            }
        }
        for (int i = 0; i < nh; ++i)
            draw_button(fb, hits[i].x, hits[i].y, hits[i].w, hits[i].h,
                        xm_tab_title(sp->detail_id, hits[i].tab), hits[i].tab == sp->detail_tab);
        detail_tab_right_rect(&x, &y, &w, &h);
        x += dx;
        draw_button_ext(fb, x, y, w, h, ">", 0,
                        (sp->detail_tab_off < ntab - 1) && (nh > 0 || ntab > 0));
        (void)more;
    }
    if (!blade_local) {
        detail_raw_rect(&x, &y, &w, &h);
        x += dx;
        draw_button(fb, x, y, w, h, "原文", sp->detail_raw != 0);
        detail_spoiler_rect(&x, &y, &w, &h);
        x += dx;
        draw_button(fb, x, y, w, h, "剧透", sp->detail_reveal != 0);
    }
    (void)ok;

    fb_round_rect(fb, 16, 240, W - 32, 744, 12, C_PANEL, C_LINE, 2);
    int has_spoiler = 0;
    int dlen = xc2_detail_doc(sp, g_doc, XC2_DOC_CAP, &has_spoiler);
    (void)dlen;
    int docw = xc2_detail_doc_width(sp);
    int doclines = xc2_detail_doc_lines(sp);
    int local_active = (local_state == P4L_OK && !sp->detail_raw);
    P4lImageView local_img;
    int local_img_ok = 0;
    int gallery_n = local_active ? p4l_gallery_count(sp->detail_id) : 0;
    int img_idx = sp->detail_img;
    if (img_idx < 0) img_idx = 0;
    if (gallery_n > 0 && img_idx >= gallery_n) img_idx = gallery_n - 1;
    if (local_active && gallery_n > 0)
        local_img_ok = p4l_load_image_n(sp->detail_id, img_idx, &local_img) == P4L_OK;
    int docy = local_active ? 300 : 264;
    int pages = tx_page_count(g_doc, docw, doclines, XC2_DETAIL_LINE_H);
    int page = sp->detail_page;
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    const char *p = g_doc;
    for (int i = 0; i < page && p; ++i) {
        const char *next = 0;
        tx_page(0, 0, 0, docw, doclines, XC2_DETAIL_LINE_H, p, 0, &next);
        if (!next) {
            p = 0;
            break;
        }
        p = next;
    }
    if (p)
        tx_page(fb, 44, docy, docw, doclines, XC2_DETAIL_LINE_H, p, C_TEXT, 0);

    if (local_active) {
        if (blade_local) {
            char nm[64], heading[192];
            xc2_blade_section_name(blade_text, blade_active, nm, sizeof(nm));
            fb_round_rect(fb, 44, 246, W - 88, 42, 10, C_ACTIVE_BG, C_ACTIVE_BD, 1);
            snprintf(heading, sizeof(heading), "分区 %d/%d · %s", blade_active + 1,
                     blade_sections, nm);
            tx_draw_clip(fb, 56, 250, W - 260, heading, C_GOLD);
            tx_draw_clip(fb, W - 260, 254, 200, "点标题切换", C_DIM);
        } else {
            const char *notice;
            uint32_t nfg;
            int task_entry = has_dent && dent.bucket == 0;
            char imgnotice[96];
            if (local_img_ok) {
                if (task_entry && gallery_n > 1) {
                    snprintf(imgnotice, sizeof(imgnotice), "任务资料 · 已显示任务图片（图 %d/%d）",
                             img_idx + 1, gallery_n);
                    notice = imgnotice;
                } else if (task_entry) {
                    notice = "任务资料 · 已显示任务图片";
                } else {
                    notice = "xc2-local 本地资料 · 图片 CRC 校验通过";
                }
                nfg = C_OK;
            } else if (p4l_has_image(sp->detail_id)) {
                int ist = p4l_load_image(sp->detail_id, &local_img);
                char eb[160];
                if (task_entry)
                    snprintf(eb, sizeof(eb), "任务资料 · 图片不可用(%s)，已回退文字详情",
                             p4l_state_name(ist));
                else
                    snprintf(eb, sizeof(eb), "xc2-local 本地资料 · 图片不可用(%s)，已回退文字详情",
                             p4l_state_name(ist));
                notice = eb;
                nfg = C_WARN;
                fb_round_rect(fb, 44, 246, W - 88, 42, 10, 0x332B1E0Au, 0xFF765A26u, 1);
                tx_draw_clip(fb, 56, 250, W - 112, notice, nfg);
                notice = 0;
            } else {
                if (task_entry)
                    notice = "任务资料 · 本地数据库未收录图片，仅显示文字详情";
                else if (has_dent && dent.bucket == 1)
                    notice = "异刃本地资料 · 未收录图片，仅显示文字详情";
                else
                    notice = "xc2-local 本地资料 · 无对应图片，仅显示文字详情";
                nfg = C_DIM;
            }
            if (notice) {
                fb_round_rect(fb, 44, 246, W - 88, 42, 10, 0xFF102A2A, 0xFF2A6260, 1);
                tx_draw_clip(fb, 56, 250, W - 112, notice, nfg);
            }
        }
        if (local_img_ok) {
            int ix = W - 576;
            fb_round_rect(fb, ix, 304, 536, 352, 10, 0xFF0D2035, C_LINE, 2);
            fb_draw_rgba(fb, ix + 8, 312, 520, 293, local_img.rgba, local_img.w, local_img.h);
            if (gallery_n > 1) {
                char gbuf[48];
                draw_button_ext(fb, ix + 8, 612, 60, 40, "<", 0, img_idx > 0);
                draw_button_ext(fb, ix + 536 - 68, 612, 60, 40, ">", 0, img_idx < gallery_n - 1);
                snprintf(gbuf, sizeof(gbuf), "图 %d/%d", img_idx + 1, gallery_n);
                tx_draw_center(fb, ix + 268, 622, 140, gbuf, C_GOLD);
            } else {
                tx_draw_clip(fb, ix + 12, 622, 512, "任务图 1/1 · 400×225", C_DIM);
            }
        }
    }

    detail_prev_rect(&x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "上一页", 0, page > 0);
    detail_next_rect(&x, &y, &w, &h);
    x += dx;
    draw_button_ext(fb, x, y, w, h, "下一页", 0, page < pages - 1);
    char buf[96];
    snprintf(buf, sizeof(buf), "第 %d/%d 页", page + 1, pages);
    tx_draw_center(fb, W / 2, 1006, 300, buf, C_TEXT);
    (void)info;
}

/* --------------------------------------------------------------------------------------------- */
static const char *kb_row0 = "1234567890";
static const char *kb_row1 = "qwertyuiop";
static const char *kb_row2 = "asdfghjkl";
static const char *kb_row3 = "zxcvbnm";

static void render_keyboard(Xc2Fb *fb, const Xc2Spec *sp) {
    int x, y, w, h;
    kb_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回", 0);
    tx_draw_clip(fb, 140, 120, 1080, "搜索资料 · 拼音 / 名称 / 编号", C_TEXT);

    fb_round_rect(fb, 16, 176, 1208, 88, 12, 0xFF0C1829u, C_ACTIVE_BD, 2);
    int iw = tx_width(sp->input);
    if (sp->input[0]) {
        tx_draw_clip(fb, 36, 176 + 25, 1130, sp->input, C_TEXT);
        if (iw < 1130) fb_fill(fb, 36 + iw + 4, 188, 4, 52, C_GOLD);
    } else {
        tx_draw(fb, 36, 176 + 25, "请输入拼音首字母或全拼…", C_DIM);
    }

    fb_round_rect(fb, 16, 276, 1208, 258, 12, C_PANEL, C_LINE, 2);
    int ids[5];
    int total = 0;
    xm_search_page(sp->input, sp->book_edition, sp->book_group, 0, 5, ids, &total);
    char buf[96];
    snprintf(buf, sizeof(buf), "匹配 %d 条", total);
    tx_draw(fb, 32, 282, buf, C_GOLD);
    for (int i = 0; i < 5; ++i) {
        if (i >= total || ids[i] == 0) break;
        int ry = 322 + i * 42;
        const char *grp = xm_entry_group(ids[i]);
        int gw = tx_width(grp);
        tx_draw_clip(fb, 32, ry, 1000 - gw - 30, xm_entry_name(ids[i]), C_TEXT);
        if (gw > 0) tx_draw(fb, 1208 - 24 - gw, ry, grp, C_DIM);
    }
    if (total == 0 && sp->input[0])
        tx_draw(fb, 32, 326, "没有匹配条目，请修改关键词", C_DIM);

    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 10; ++col) {
            kb_key_rect(row, col, &x, &y, &w, &h);
            char ch[4] = {0, 0, 0, 0};
            const char *label = ch;
            int special = 0;
            if (row == 0)
                ch[0] = kb_row0[col];
            else if (row == 1)
                ch[0] = kb_row1[col];
            else if (row == 2) {
                if (col < 9)
                    ch[0] = kb_row2[col];
                else {
                    label = "退格";
                    special = 1;
                }
            } else {
                if (col < 7)
                    ch[0] = kb_row3[col];
                else if (col == 7) {
                    label = "清空";
                    special = 1;
                } else if (col == 8) {
                    label = "空格";
                    special = 1;
                } else {
                    label = "搜索";
                    special = 1;
                }
            }
            if (special && col == 9) {
                fb_round_rect(fb, x, y, w, h, 12, C_ACTIVE_BG, C_ACTIVE_BD, 2);
                tx_draw_center(fb, x + w / 2, y + (h - 38) / 2, w - 12, label, C_GOLD);
            } else if (special) {
                fb_round_rect(fb, x, y, w, h, 12, C_BTN, C_BTN_BD, 2);
                tx_draw_center(fb, x + w / 2, y + (h - 38) / 2, w - 8, label, C_TEXT);
            } else {
                fb_round_rect(fb, x, y, w, h, 12, 0xFF15253Au, 0xFF2D4A6Eu, 1);
                tx_draw_center(fb, x + w / 2, y + (h - 38) / 2, w - 12, label, C_TEXT);
            }
        }
    }
    tx_draw_clip(fb, 75, 952, 1100, "例如输入 zmc 搜索「捉迷藏」，201 搜索「宝箱 201」", C_DIM);
}

/* --------------------------------------------------------------------------------------------- */
static void render_region(Xc2Fb *fb, const Xc2Spec *sp) {
    int x, y, w, h;
    region_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回", 0);
    tx_draw_clip(fb, 150, 120, 800, "选择地区 · 手动切区", C_TEXT);
    for (int i = 0; i < 2; ++i) {
        region_ed_rect(i, &x, &y, &w, &h);
        draw_button(fb, x, y, w, h, xm_edition_name(i), sp->picker_edition == i);
    }
    int ed = sp->picker_edition;
    int n = xm_region_count(ed);
    if (n > 16) n = 16;
    for (int i = 0; i < n; ++i) {
        region_tile_rect(i, &x, &y, &w, &h);
        int active = (ed == sp->edition && i == sp->region);
        fb_round_rect(fb, x, y, w, h, 14, active ? C_ACTIVE_BG : C_PANEL2,
                      active ? C_ACTIVE_BD : C_LINE, 2);
        tx_draw_clip(fb, x + 16, y + 20, w - 32, xm_region_name(ed, i), active ? C_GOLD : C_TEXT);
        int floors = xm_region_map_count(ed, i);
        int points = 0;
        for (int f = 0; f < floors; ++f) points += xm_map_point_count(xm_map_id(ed, i, f), -1);
        char buf[96];
        snprintf(buf, sizeof(buf), "%d 张地图 · %d 点位", floors, points);
        tx_draw_clip(fb, x + 16, y + 86, w - 32, buf, C_DIM);
        tx_draw(fb, x + 16, y + 138, active ? "当前地区" : "点按选择", active ? C_GOLD : C_DIM);
    }
    if (n == 0)
        tx_draw_center(fb, 620, 400, 1100, "该版本没有可用地区", C_DIM);
}

static void render_floor(Xc2Fb *fb, const Xc2Spec *sp) {
    int x, y, w, h;
    floor_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回", 0);
    char buf[160];
    snprintf(buf, sizeof(buf), "%s · 选择楼层", xm_region_name(sp->edition, sp->region));
    tx_draw_clip(fb, 150, 120, 1040, buf, C_TEXT);
    int ed = sp->edition, r = sp->region;
    int n = xm_region_map_count(ed, r);
    for (int i = 0; i < 8; ++i) {
        int f = sp->floor_off + i;
        if (f < 0 || f >= n) continue;
        floor_tile_rect(i, &x, &y, &w, &h);
        int map = xm_map_id(ed, r, f);
        int active = f == sp->floor;
        fb_round_rect(fb, x, y, w, h, 14, active ? C_ACTIVE_BG : C_PANEL2,
                      active ? C_ACTIVE_BD : C_LINE, 2);
        tx_draw_clip(fb, x + 18, y + 14, w - 36, xm_region_map_label(ed, r, f), active ? C_GOLD : C_TEXT);
        snprintf(buf, sizeof(buf), "第 %d 层 · %d 点位%s", f + 1, xm_map_point_count(map, -1),
                 active ? " · 当前" : "");
        tx_draw_clip(fb, x + 18, y + 62, w - 36, buf, C_DIM);
    }
    int pages = (n + 7) / 8;
    if (pages < 1) pages = 1;
    int page = sp->floor_off / 8 + 1;
    floor_prev_rect(&x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "上页", 0, page > 1);
    floor_next_rect(&x, &y, &w, &h);
    draw_button_ext(fb, x, y, w, h, "下页", 0, page < pages);
    snprintf(buf, sizeof(buf), "第 %d/%d 页", page, pages);
    tx_draw_center(fb, 620, 1006, 300, buf, C_TEXT);
}

static void render_group(Xc2Fb *fb, const Xc2Spec *sp) {
    int x, y, w, h;
    group_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回", 0);
    tx_draw_clip(fb, 150, 120, 1000, "选择资料分类 · 15 类", C_TEXT);
    int ng = xm_group_count(sp->book_edition);
    int tiles = ng + 1;
    if (tiles > 16) tiles = 16;
    for (int i = 0; i < tiles; ++i) {
        int g = i - 1;
        group_tile_rect(i, &x, &y, &w, &h);
        int active = g == sp->book_group;
        fb_round_rect(fb, x, y, w, h, 14, active ? C_ACTIVE_BG : C_PANEL2,
                      active ? C_ACTIVE_BD : C_LINE, 2);
        const char *name = g >= 0 ? xm_group_name(sp->book_edition, g) : "全部";
        int total = 0;
        xm_search_page("", sp->book_edition, g, 0, 0, 0, &total);
        tx_draw_clip(fb, x + 16, y + 20, w - 32, name, active ? C_GOLD : C_TEXT);
        char buf[64];
        snprintf(buf, sizeof(buf), "%d 条", total);
        tx_draw(fb, x + 16, y + 92, buf, C_DIM);
    }
}

/* --------------------------------------------------------------------------------------------- */
void xc2_render_ui(uint8_t *buf, const Xc2Spec *sp) {
    Xc2Fb fb;
    fb.p = buf;
    fb.w = xc2_ui_width(sp);
    fb.h = XC2_H;
    fb_clear(&fb, C_BG);
    if (!sp) return;
    draw_header(&fb, sp);
    switch (sp->screen) {
        case SC_MAP: render_map_ui(&fb, sp); break;
        case SC_BOOK: render_book(&fb, sp); break;
        case SC_DETAIL: render_detail(&fb, sp); break;
        case SC_KEYBOARD: render_keyboard(&fb, sp); break;
        case SC_REGION: render_region(&fb, sp); break;
        case SC_FLOOR: render_floor(&fb, sp); break;
        case SC_GROUP: render_group(&fb, sp); break;
        case SC_HOME: render_home(&fb, sp); break;
        case SC_DOC: render_doc(&fb, sp); break;
        default: break;
    }
}
