/* P4.18 docs-side chest cluster helpers.  Read-only offline data. */
#include "xc2_docs18.h"
#include "xc2_model.h"
#include "xc2_p4docs.h"
#include "xc2_p4map.h"
#include "xc2_text.h"
#include <stdint.h>

extern void *memset(void *dst, int c, size_t n);
extern void *memcpy(void *dst, const void *src, size_t n);
extern int snprintf(char *buf, size_t n, const char *fmt, ...);
extern int strcmp(const char *a, const char *b);
extern size_t strlen(const char *s);

static int d18_utf8_len(unsigned char c) {
    return c < 0x80u ? 1 : (c < 0xE0u ? 2 : (c < 0xF0u ? 3 : 4));
}

int d18_wrap_count_px(const char *text, int maxw, int px) {
    const unsigned char *p = (const unsigned char *)(text ? text : "");
    char buf[512];
    int lines = 0;
    if (maxw <= 0 || px <= 0) return 1;
    while (*p) {
        if (*p == '\r') { ++p; continue; }
        if (*p == '\n') { ++p; ++lines; continue; }
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) break;
        if (*p == '\n' || *p == '\r') continue;
        const unsigned char *start = p, *q = p;
        int len = 0;
        while (*q && *q != '\n' && *q != '\r') {
            int n = d18_utf8_len(*q);
            if ((size_t)len + (size_t)n >= sizeof(buf)) break;
            memcpy(buf, start, (size_t)len);
            memcpy(buf + len, q, (size_t)n);
            buf[len + n] = 0;
            if (len > 0 && tx_width_px(buf, px) > maxw) break;
            len += n;
            q += n;
        }
        if (q == start) {
            int n = d18_utf8_len(*p);
            if (n > (int)sizeof(buf) - 1) n = 1;
            q = start + n;
        }
        ++lines;
        p = q;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p == '\r') ++p;
        if (*p == '\n') ++p;
    }
    return lines > 0 ? lines : 1;
}

int d18_chest_detail_body_h(int entry_id, int ui_w) {
    int tw = ui_w - 120 - 48;
    int c1 = tw * 31 / 100, c2 = tw * 46 / 100, c3 = tw * 70 / 100, c4 = tw * 85 / 100;
    P4mPointDetail d;
    int has = p4m_point_detail(entry_id, &d) && d.kind == 2;
    int n = 0, sum = 0;
    char sk[512], wn[256];
    if (!has) {
        snprintf(sk, sizeof(sk), "本地资料未收录");
        snprintf(wn, sizeof(wn), "本地资料未收录");
    } else {
        if (!d.needs_present) snprintf(sk, sizeof(sk), "本地资料未收录");
        else if (d.needs_len == 0 || !d.needs) snprintf(sk, sizeof(sk), "无");
        else snprintf(sk, sizeof(sk), "%.*s", (int)d.needs_len, d.needs);
        if (!d.when_present) snprintf(wn, sizeof(wn), "本地资料未收录");
        else if (d.when_len == 0 || !d.when) snprintf(wn, sizeof(wn), "无");
        else snprintf(wn, sizeof(wn), "%.*s", (int)d.when_len, d.when);
        n = d.item_count > 8 ? 8 : d.item_count;
        for (int i = 0; i < n; ++i) {
            P4mPointItemView it;
            if (!p4m_point_item(&d, i, &it)) { n = i; break; }
            sum += d18_wrap_count_px(it.name, c1 - 20, 26) > 1 ? 82 : 56;
        }
    }
    if (n <= 0) sum = 56;
    int sl = d18_wrap_count_px(sk, c3 - c2 - 20, 26);
    int wl = d18_wrap_count_px(wn, c4 - c3 - 20, 26);
    int need = (sl > wl ? sl : wl) * 30 + 24;
    return sum > need ? sum : need;
}

int d18_cell_of(float x, float y, int *cx, int *cy) {
    int ix = (int)(x / 100.0f * 16.0f);
    int iy = (int)(y / 100.0f * 16.0f);
    if (ix < 0) ix = 0;
    if (iy < 0) iy = 0;
    if (ix >= 16) ix = 15;
    if (iy >= 16) iy = 15;
    if (cx) *cx = ix;
    if (cy) *cy = iy;
    return 1;
}

int d18_chest_cluster(int map, int cx, int cy, D18ChestRef *out, int max) {
    XmMapFilter f;
    XmMapCellEntry ce[256];
    int total_entries = 0, total_points = 0;
    memset(&f, 0, sizeof(f));
    f.filter = 0; /* "全部": all offline categories, independent of user map filters */
    if (map < 0 || cx < 0 || cx >= 16 || cy < 0 || cy >= 16) return 0;
    int got = xm_map_cell_entries_grid_ex(map, 16, cx, cy, &f, ce, 256,
                                          &total_entries, &total_points);
    int n = 0;
    for (int i = 0; i < got && i < 256; ++i) {
        if (ce[i].category != 3) continue; /* P1 map category 3 = 宝箱 */
        if (out && n < max) {
            out[n].pid = ce[i].pid;
            out[n].entry_id = ce[i].entry_id;
        }
        ++n;
    }
    return n;
}

int d18_find_chest_cluster(int entry_id, int *map, int *cx, int *cy) {
    int first_map = -1, first_cx = 0, first_cy = 0;
    int n = xm_entry_map_count(entry_id);
    for (int i = 0; i < n; ++i) {
        int m = -1;
        float x = 0.0f, y = 0.0f;
        if (!xm_entry_map_point(entry_id, i, &m, &x, &y)) continue;
        int cxi = 0, cyi = 0;
        d18_cell_of(x, y, &cxi, &cyi);
        if (first_map < 0) {
            first_map = m;
            first_cx = cxi;
            first_cy = cyi;
        }
        if (d18_chest_cluster(m, cxi, cyi, 0, 0) >= 2) {
            if (map) *map = m;
            if (cx) *cx = cxi;
            if (cy) *cy = cyi;
            return 1;
        }
    }
    if (first_map >= 0) {
        if (map) *map = first_map;
        if (cx) *cx = first_cx;
        if (cy) *cy = first_cy;
        return 1;
    }
    return 0;
}

static int d18_bucket_ok(int bucket) {
    return bucket == 2 || bucket == 3 || bucket == 4 || bucket == 5 || bucket == 9;
}

static int d18_entry_in_group(const P4dEntry *e, int bucket, int area_group) {
    if (!e || e->bucket != bucket || area_group < 0) return 0;
    const char *gn = p4d_area_group_name(bucket, area_group);
    if (!gn || !gn[0]) return 0;
    if (strcmp(gn, "未标注地区") == 0) return e->area[0] == 0;
    return strcmp(e->area, gn) == 0;
}

int d18_map_point_doc_entries(int map, int pid, int bucket, int area_group,
                              int *ids, int max) {
    int raw[64];
    int n = xm_point_entries(map, pid, raw, 64);
    int w = 0;
    if (!d18_bucket_ok(bucket)) return 0;
    for (int i = 0; i < n; ++i) {
        P4dEntry e;
        if (!p4d_entry_info(raw[i], &e) || !d18_entry_in_group(&e, bucket, area_group))
            continue;
        if (ids && w < max) ids[w] = raw[i];
        ++w;
    }
    return w;
}

int d18_map_point_match(int map, int pid, int bucket, int area_group,
                        int *entry_count, int *first_entry) {
    int ids[64];
    int n = d18_map_point_doc_entries(map, pid, bucket, area_group, ids, 64);
    if (entry_count) *entry_count = n;
    if (first_entry) *first_entry = n > 0 ? ids[0] : 0;
    return n > 0;
}

int d18_map_has_target(int map, int target_id) {
    if (map < 0 || target_id <= 0) return 0;
    int n = xm_map_point_count(map, 0);
    for (int i = 0; i < n; ++i) {
        Xc2PointInfo p;
        if (!xm_map_point_filtered(map, 0, i, &p)) continue;
        int ids[64];
        int ne = xm_point_entries(map, p.pid, ids, 64);
        for (int k = 0; k < ne; ++k)
            if (ids[k] == target_id) return 1;
    }
    return 0;
}

int d18_maps_for_region(int bucket, int area_group, int edition,
                        int *maps, int *points, int *entries, int max) {
    int count = 0;
    if (!d18_bucket_ok(bucket) || area_group < 0 || area_group >= 64) return 0;
    for (int ed = 0; ed < 2; ++ed) {
        if (edition >= 0 && ed != edition) continue;
        int nr = xm_region_count(ed);
        for (int r = 0; r < nr; ++r) {
            int nm = xm_region_map_count(ed, r);
            for (int f = 0; f < nm; ++f) {
                int map = xm_map_id(ed, r, f);
                if (map < 0) continue;
                int np = 0, ne = 0;
                int npt = xm_map_point_count(map, 0);
                for (int pi = 0; pi < npt; ++pi) {
                    Xc2PointInfo p;
                    if (!xm_map_point_filtered(map, 0, pi, &p)) continue;
                    int c = 0;
                    if (d18_map_point_match(map, p.pid, bucket, area_group, &c, 0)) {
                        ++np;
                        ne += c;
                    }
                }
                if (np > 0) {
                    if (count < max && maps) {
                        maps[count] = map;
                        if (points) points[count] = np;
                        if (entries) entries[count] = ne;
                    }
                    ++count;
                }
            }
        }
    }
    return count;
}

int d18_region_visible_groups(int bucket, int *out, int max) {
    if (!d18_bucket_ok(bucket) || p4d_state() != 1) return 0;
    int ng = p4d_area_group_count(bucket);
    if (ng > 64) ng = 64;
    unsigned char seen[64];
    memset(seen, 0, sizeof(seen));
    for (int ed = 0; ed < 2; ++ed) {
        int nr = xm_region_count(ed);
        for (int r = 0; r < nr; ++r) {
            int nm = xm_region_map_count(ed, r);
            for (int f = 0; f < nm; ++f) {
                int map = xm_map_id(ed, r, f);
                if (map < 0) continue;
                int np = xm_map_point_count(map, 0);
                for (int pi = 0; pi < np; ++pi) {
                    Xc2PointInfo p;
                    if (!xm_map_point_filtered(map, 0, pi, &p)) continue;
                    int ids[64];
                    int ne = xm_point_entries(map, p.pid, ids, 64);
                    for (int k = 0; k < ne; ++k) {
                        P4dEntry e;
                        if (!p4d_entry_info(ids[k], &e) || e.bucket != bucket) continue;
                        for (int g = 0; g < ng; ++g) {
                            if (d18_entry_in_group(&e, bucket, g)) {
                                seen[g] = 1;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
    int c = 0;
    for (int g = 0; g < ng; ++g) {
        if (!seen[g]) continue;
        if (out && c < max) out[c] = g;
        ++c;
    }
    return c;
}

int d18_region_visible_count(int bucket) {
    return d18_region_visible_groups(bucket, 0, 0);
}

int d18_region_visible_group(int bucket, int visible_index) {
    int groups[64];
    int n = d18_region_visible_groups(bucket, groups, 64);
    if (visible_index < 0 || visible_index >= n) return -1;
    return groups[visible_index];
}

int d18_entry_area_group(int entry_id) {
    P4dEntry e;
    if (!p4d_entry_info(entry_id, &e) || !d18_bucket_ok(e.bucket)) return -1;
    int n = p4d_area_group_count(e.bucket);
    for (int g = 0; g < n; ++g)
        if (d18_entry_in_group(&e, e.bucket, g)) return g;
    return -1;
}

void d18_map_content_rect(int map, int panel_x, int panel_y, int panel_w, int panel_h,
                          int *cx, int *cy, int *cw, int *ch) {
    int mw = xm_map_width(map), mh = xm_map_height(map);
    if (mw <= 0 || mh <= 0 || panel_w <= 0 || panel_h <= 0) {
        if (cx) *cx = panel_x;
        if (cy) *cy = panel_y;
        if (cw) *cw = panel_w > 0 ? panel_w : 0;
        if (ch) *ch = panel_h > 0 ? panel_h : 0;
        return;
    }
    int w = panel_w, h = panel_h;
    if ((long long)mw * panel_h > (long long)panel_w * mh) {
        h = (int)((long long)panel_w * mh / mw);
    } else {
        w = (int)((long long)panel_h * mw / mh);
    }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (cx) *cx = panel_x + (panel_w - w) / 2;
    if (cy) *cy = panel_y + (panel_h - h) / 2;
    if (cw) *cw = w;
    if (ch) *ch = h;
}
