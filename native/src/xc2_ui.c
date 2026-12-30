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

extern int snprintf(char *buf, size_t n, const char *fmt, ...);
extern size_t strlen(const char *s);
extern void *memset(void *dst, int c, size_t n);
extern void *memcpy(void *dst, const void *src, size_t n);
extern int strcmp(const char *a, const char *b);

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
    int x, y, w, h;
    doc_back_rect(&x, &y, &w, &h);
    draw_button(fb, x, y, w, h, "返回首页", 0);
    int b = sp->doc_bucket;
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
        const char *badge = rows[i].sub[0] ? rows[i].sub : "空字段";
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

static void render_detail(Xc2Fb *fb, const Xc2Spec *sp) {
    int x, y, w, h;
    int W = xc2_ui_width(sp);
    int dx = W - XC2_W;
    int local_state = p4l_entry_state(sp->detail_id);
    int local_mode = local_state == P4L_OK;
    P4dEntry dent;
    int has_dent = p4d_entry_info(sp->detail_id, &dent);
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
    draw_button_ext(fb, mapjump_x, mapjump_y, mapjump_w, mapjump_h, "看地图", 0, mcount > 0);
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
