/* XC2-Duo P1 model adapter over the data/font worker's header-only p1data.h / p1font.h.
 * See plugins-p1/DATA.md (data contract v1). The UI only talks to the xm_* functions declared in
 * xc2_model.h; this file converts ids <-> directory indices, source pixels <-> percentages,
 * edition-filtered (region,floor) -> global map index, and flattens detail nodes into text. */
#include "xc2_model.h"
#include "dsmod_module_abi.h"
#include "p1data.h"
#include "p1font.h"
#include "xc2_p4map.h"
#include "xc2_p4local.h"
#include "xc2_p4docs.h"
#include "xc2_chestmarks.h"

extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *dst, int c, size_t n);
extern int memcmp(const void *a, const void *b, size_t n);
extern size_t strlen(const char *s);
extern int strcmp(const char *a, const char *b);
extern int snprintf(char *buf, size_t n, const char *fmt, ...);

#define XM_MAX_REG 24
#define XM_MAX_RMAP 24
#define XM_TITLE_SLOTS 16
#define XM_TITLE_LEN 128
#define XM_RAW_BYTES (640 * 1024)
#define XM_BLOCK_BYTES (900 * 1024)
#define XM_ISSUE_BYTES 4096
#define XM_NODE_DEPTH_LIMIT 100000 /* guard against a malformed loop */

typedef struct {
    P1Store store;
    P1Font font;
    int ready;
    int font_ready;
    int maps_built;
    int region_n[2];
    int region_global[2][XM_MAX_REG];
    int region_mn[2][XM_MAX_REG];
    int region_maps[2][XM_MAX_REG][XM_MAX_RMAP];
    int cat_group[5];
    char raw_buf[XM_RAW_BYTES];
    char block_buf[XM_BLOCK_BYTES];
    char issue_buf[XM_ISSUE_BYTES];
    char title_ring[XM_TITLE_SLOTS][XM_TITLE_LEN];
    int title_slot;
    char version[24];
    int version_valid;
} ModelCtx;

static ModelCtx g_tick_ctx;
static ModelCtx g_worker_ctx;
static _Thread_local ModelCtx *tl_ctx = 0;

static ModelCtx *cur(void) { return tl_ctx ? tl_ctx : &g_tick_ctx; }

void *xm_font(void) {
    ModelCtx *c = cur();
    return c->font_ready ? (void *)&c->font : 0;
}

static void init_ctx(ModelCtx *c, const struct EdenDsmodHostApi *host) {
    if (!host) return;
    const EdenDsmodHostApi *h = (const EdenDsmodHostApi *)host;
    if (!c->ready) {
        if (p1_init(&c->store, h) == P1_OK) c->ready = 1;
    }
    if (c->ready) p1_set_host(&c->store, h);
    if (!c->font_ready) {
        /* p1font_advance()/glyph lookups expect the index to be loaded; load it explicitly so
         * the text layer never touches an uninitialised index (lazily reading 512 KiB). */
        if (p1font_init(&c->font, h) == 0 && p1font_load_index(&c->font) == 0) c->font_ready = 1;
    }
    if (c->font_ready) p1font_set_host(&c->font, h);
}

void xm_tick_begin(const struct EdenDsmodHostApi *host) {
    tl_ctx = &g_tick_ctx;
    init_ctx(&g_tick_ctx, host);
    p4m_tick_begin(host);
    xcm_tick_begin(host);
    p4l_begin(host);
    p4d_begin(host);
}
void xm_worker_begin(const struct EdenDsmodHostApi *host) {
    tl_ctx = &g_worker_ctx;
    init_ctx(&g_worker_ctx, host);
    p4m_worker_begin(host);
    xcm_worker_begin(host);
    p4l_begin(host);
    p4d_begin(host);
}

int xm_ready(void) { return cur()->ready; }

const char *xm_version(void) {
    ModelCtx *c = cur();
    if (!c->version_valid) {
        uint32_t v = p1_data_version(&c->store);
        snprintf(c->version, sizeof(c->version), "%u.%u.%u", (unsigned)((v >> 16) & 255),
                 (unsigned)((v >> 8) & 255), (unsigned)(v & 255));
        c->version_valid = 1;
    }
    return c->version;
}

static const char *strp(P1Str s) { return s.p ? s.p : ""; }

const char *xm_edition_name(int ed) {
    ModelCtx *c = cur();
    if (!c->ready) return ed == 1 ? "伊拉" : "本体";
    return strp(p1_edition_name(&c->store, ed));
}
int xm_category_count(void) { return 5; }
const char *xm_category_name(int cat) {
    if (cat < 0 || cat >= 5) return "";
    return strp(p1_map_category_name(cat));
}
int xm_group_count(int ed) {
    (void)ed;
    ModelCtx *c = cur();
    if (!c->ready) return 0;
    return p1_group_count(&c->store);
}
const char *xm_group_name(int ed, int g) {
    (void)ed;
    ModelCtx *c = cur();
    if (!c->ready) return "";
    return strp(p1_group_name(&c->store, g));
}

/* ---- P4.10 map filter options (real local database values only) ----------------------------
 * Enemy: only the two subtypes allowed on the map; 任务敌人/剧情敌人/打捞敌人 are
 * excluded before any map point/list/summary is produced.  NPC is deliberately a
 * single top-level layer (some NPCs move with map/scene, so area subfiltering would
 * mislead).  Collect uses six real sub values, one explicit empty-sub bucket, and
 * (P4.11) one independent chest option. */
static const char *const XM_ENEMY_SUBS[2] = {"普通敌人", "珍稀种"};
static const char *const XM_COLLECT_SUBS[6] = {
    "植物学", "矿物学", "昆虫学", "森林学", "鱼类学", "农学"
};
#define XM_COLLECT_CHEST_INDEX 7

int xm_filter_option_count(int filter) {
    if (filter == 1) return 2;
    if (filter == 3) return 8;
    return 0;
}
const char *xm_filter_option_label(int filter, int index) {
    if (index < 0 || index >= xm_filter_option_count(filter)) return "";
    if (filter == 1) return XM_ENEMY_SUBS[index];
    if (filter == 3) {
        if (index < 6) return XM_COLLECT_SUBS[index];
        if (index == 6) return "未标注（数据库 sub 为空）";
        return "宝箱";
    }
    return "";
}
uint32_t xm_filter_option_bit(int filter, int index) {
    if (index < 0 || index >= xm_filter_option_count(filter)) return 0;
    return 1u << index;
}
uint32_t xm_filter_default_mask(int filter) {
    uint32_t mask = 0;
    int n = xm_filter_option_count(filter);
    for (int i = 0; i < n; ++i) mask |= xm_filter_option_bit(filter, i);
    return mask;
}
int xm_filter_mask_count(int filter, uint32_t mask) {
    int n = xm_filter_option_count(filter);
    int count = 0;
    for (int i = 0; i < n; ++i)
        if (mask & xm_filter_option_bit(filter, i)) ++count;
    return count;
}

/* ---- maps/regions -------------------------------------------------------------------------- */
static void ensure_maps(ModelCtx *c) {
    if (c->maps_built) return;
    c->maps_built = 1;
    for (int ed = 0; ed < 2; ++ed) {
        c->region_n[ed] = 0;
        for (int r = 0; r < XM_MAX_REG; ++r) {
            c->region_global[ed][r] = -1;
            c->region_mn[ed][r] = 0;
        }
    }
    for (int i = 0; i < 5; ++i) c->cat_group[i] = -1;
    if (!c->ready) return;
    P1Store *st = &c->store;
    for (int cat = 0; cat < 5; ++cat) {
        P1Str cn = p1_map_category_name(cat);
        int ng = p1_group_count(st);
        for (int g = 0; g < ng && g < 32; ++g) {
            P1Str gn = p1_group_name(st, g);
            if (gn.n == cn.n && gn.p && cn.p) {
                int same = 1;
                for (uint32_t k = 0; k < cn.n; ++k)
                    if (gn.p[k] != cn.p[k]) same = 0;
                if (same) {
                    c->cat_group[cat] = g;
                    break;
                }
            }
        }
    }
    int nm = p1_map_count(st);
    for (int map = 0; map < nm; ++map) {
        P1MapView mv;
        if (!p1_map_at(st, map, &mv)) continue;
        int ed = mv.edition == 1 ? 1 : 0;
        int slot = -1;
        for (int r = 0; r < c->region_n[ed]; ++r)
            if (c->region_global[ed][r] == (int)mv.region) {
                slot = r;
                break;
            }
        if (slot < 0) {
            if (c->region_n[ed] >= XM_MAX_REG) continue;
            slot = c->region_n[ed]++;
            c->region_global[ed][slot] = (int)mv.region;
            c->region_mn[ed][slot] = 0;
        }
        if (c->region_mn[ed][slot] < XM_MAX_RMAP)
            c->region_maps[ed][slot][c->region_mn[ed][slot]++] = map;
    }
}

int xm_region_count(int ed) {
    ModelCtx *c = cur();
    ensure_maps(c);
    return (ed == 0 || ed == 1) ? c->region_n[ed] : 0;
}
const char *xm_region_name(int ed, int r) {
    ModelCtx *c = cur();
    ensure_maps(c);
    if (ed < 0 || ed > 1 || r < 0 || r >= c->region_n[ed]) return "";
    if (!c->ready) return "";
    return strp(p1_map_region_name(&c->store, c->region_global[ed][r]));
}
int xm_region_map_count(int ed, int r) {
    ModelCtx *c = cur();
    ensure_maps(c);
    if (ed < 0 || ed > 1 || r < 0 || r >= c->region_n[ed]) return 0;
    return c->region_mn[ed][r];
}
int xm_map_id(int ed, int r, int f) {
    ModelCtx *c = cur();
    ensure_maps(c);
    if (ed < 0 || ed > 1 || r < 0 || r >= c->region_n[ed]) return -1;
    if (f < 0 || f >= c->region_mn[ed][r]) return -1;
    return c->region_maps[ed][r][f];
}
const char *xm_region_map_label(int ed, int r, int f) {
    int map = xm_map_id(ed, r, f);
    if (map < 0) return "";
    ModelCtx *c = cur();
    P1MapView mv;
    if (!p1_map_at(&c->store, map, &mv)) return "";
    if (mv.area.n > 0 && mv.area.p) return mv.area.p;
    return strp(mv.title);
}
const char *xm_map_title(int map) {
    ModelCtx *c = cur();
    P1MapView mv;
    if (!c->ready || !p1_map_at(&c->store, map, &mv)) return "";
    return strp(mv.title);
}
int xm_map_edition(int map) {
    ModelCtx *c = cur();
    P1MapView mv;
    if (!c->ready || !p1_map_at(&c->store, map, &mv)) return 0;
    return mv.edition == 1 ? 1 : 0;
}
int xm_map_region(int map) {
    ModelCtx *c = cur();
    ensure_maps(c);
    P1MapView mv;
    if (!c->ready || !p1_map_at(&c->store, map, &mv)) return 0;
    int ed = mv.edition == 1 ? 1 : 0;
    for (int r = 0; r < c->region_n[ed]; ++r)
        if (c->region_global[ed][r] == (int)mv.region) return r;
    return 0;
}
int xm_map_floor(int map) {
    ModelCtx *c = cur();
    int ed = xm_map_edition(map);
    int r = xm_map_region(map);
    ensure_maps(c);
    if (ed >= 0 && ed <= 1 && r >= 0 && r < c->region_n[ed])
        for (int f = 0; f < c->region_mn[ed][r]; ++f)
            if (c->region_maps[ed][r][f] == map) return f;
    return 0;
}
const char *xm_map_key(int map) {
    ModelCtx *c = cur();
    P1MapView mv;
    if (!c->ready || !p1_map_at(&c->store, map, &mv)) return "";
    return strp(mv.id);
}
int xm_map_width(int map) {
    ModelCtx *c = cur();
    P1MapView mv;
    if (!c->ready || !p1_map_at(&c->store, map, &mv)) return 0;
    return (int)mv.width;
}
int xm_map_height(int map) {
    ModelCtx *c = cur();
    P1MapView mv;
    if (!c->ready || !p1_map_at(&c->store, map, &mv)) return 0;
    return (int)mv.height;
}
int xm_map_bounds(int map, double *lower_x, double *upper_x, double *lower_z, double *upper_z) {
    ModelCtx *c = cur();
    P1MapView mv;
    if (!c->ready || !p1_map_at(&c->store, map, &mv)) return 0;
    if (lower_x) *lower_x = (double)mv.lowerX;
    if (upper_x) *upper_x = (double)mv.upperX;
    if (lower_z) *lower_z = (double)mv.lowerZ;
    if (upper_z) *upper_z = (double)mv.upperZ;
    return 1;
}

/* ---- points -------------------------------------------------------------------------------- */
static int group_to_cat(ModelCtx *c, int group) {
    for (int i = 0; i < 5; ++i)
        if (c->cat_group[i] == group) return i;
    return -1;
}

static int fill_point(ModelCtx *c, int map, int gp, int filter, Xc2PointInfo *out) {
    P1PointView pv;
    P1MapView mv;
    if (!p1_point_at(&c->store, gp, &pv)) return 0;
    if (!p1_map_at(&c->store, map, &mv)) return 0;
    int cat = -1;
    if (filter >= 0 && filter < 5 && (pv.category_mask & (1 << filter))) cat = filter;
    if (cat < 0)
        for (int i = 0; i < 5; ++i)
            if (pv.category_mask & (1 << i)) {
                cat = i;
                break;
            }
    if (cat < 0) cat = 0;
    int eid = 0;
    int n = p1_point_entry_count(&c->store, gp);
    int want_group = c->cat_group[cat];
    for (int k = 0; k < n; ++k) {
        int idx = p1_point_entry(&c->store, gp, k);
        P1Entry e;
        if (!p1_entry_at(&c->store, idx, &e)) continue;
        if ((int)e.group == want_group) {
            eid = (int)e.id;
            break;
        }
    }
    if (!eid && n > 0) {
        int idx = p1_point_entry(&c->store, gp, 0);
        P1Entry e;
        if (p1_entry_at(&c->store, idx, &e)) {
            eid = (int)e.id;
            int c2 = group_to_cat(c, (int)e.group);
            if (c2 >= 0) cat = c2;
        }
    }
    /* Data contract v1.0.0 (p1data_build.py, actual p1maps.bin): P1PointView.x/y are the
     * original maps.json percentage coordinates (0..100), NOT source pixels even though the
     * header comment calls them pixels. Keep them as percentages (the UI draws x%,y%). */
    out->x = pv.x;
    out->y = pv.y;
    out->pid = gp;
    out->entry_id = eid;
    out->category = cat;
    out->entry_count = (int)pv.entry_count;
    return 1;
}

/* Map layer toggle (P4.3 bug B): `filter` is now a layer index, not a single
 * category.  0=全部 1=敌人/打捞点 2=NPC 3=采集/宝箱 4=清空.  Each layer is a
 * bitmask over the five real local categories (敌人/NPC/采集点/宝箱/打捞点). */
static const int XM_LAYER_MASKS[5] = {0x1F, 0x11, 0x02, 0x0C, 0x00};

static inline int xm_layer_mask(int filter) {
    return (filter >= 0 && filter < 5) ? XM_LAYER_MASKS[filter] : 0x1F;
}

int xm_map_point_count(int map, int filter) {
    ModelCtx *c = cur();
    if (!c->ready) return 0;
    int mask = xm_layer_mask(filter);
    if (mask == 0) return 0;
    if (mask == 0x1F) return p1_map_point_count(&c->store, map);
    int n = p1_map_point_count(&c->store, map);
    int count = 0;
    for (int i = 0; i < n; ++i) {
        int gp = p1_map_point(&c->store, map, i);
        P1PointView pv;
        if (gp >= 0 && p1_point_at(&c->store, gp, &pv) && (pv.category_mask & mask))
            ++count;
    }
    return count;
}
int xm_map_point_filtered(int map, int filter, int idx, Xc2PointInfo *out) {
    ModelCtx *c = cur();
    if (!c->ready || !out || idx < 0) return 0;
    int mask = xm_layer_mask(filter);
    if (mask == 0) return 0;
    int n = p1_map_point_count(&c->store, map);
    int seen = 0;
    for (int i = 0; i < n; ++i) {
        int gp = p1_map_point(&c->store, map, i);
        if (gp < 0) continue;
        if (mask != 0x1F) {
            P1PointView pv;
            if (!p1_point_at(&c->store, gp, &pv)) continue;
            if (!(pv.category_mask & mask)) continue;
        }
        if (seen++ == idx) return fill_point(c, map, gp, -1, out);
    }
    return 0;
}
int xm_point_get(int map, int pid, Xc2PointInfo *out) {
    ModelCtx *c = cur();
    if (!c->ready || !out) return 0;
    if (p1_point_map(&c->store, pid) != map) return 0;
    return fill_point(c, map, pid, -1, out);
}
int xm_point_entries(int map, int pid, int *ids, int max) {
    ModelCtx *c = cur();
    if (!c->ready || !ids || max <= 0) return 0;
    if (p1_point_map(&c->store, pid) != map) return 0;
    int n = p1_point_entry_count(&c->store, pid);
    int written = 0;
    for (int k = 0; k < n && written < max; ++k) {
        int idx = p1_point_entry(&c->store, pid, k);
        P1Entry e;
        if (p1_entry_at(&c->store, idx, &e)) ids[written++] = (int)e.id;
    }
    return written;
}

/* ---- P4.10 map-only filter predicate and selection ---------------------------------------- */
static int pstr_is(P1Str s, const char *lit) {
    size_t n = strlen(lit);
    return s.p && s.n == n && memcmp(s.p, lit, n) == 0;
}
static int map_collect_bit(P1Str sub) {
    if (!sub.p || sub.n == 0) return 6;
    for (int i = 0; i < 6; ++i)
        if (pstr_is(sub, XM_COLLECT_SUBS[i])) return i;
    return -1;
}
static int map_enemy_bit(P1Str sub) {
    if (pstr_is(sub, XM_ENEMY_SUBS[0])) return 0;
    if (pstr_is(sub, XM_ENEMY_SUBS[1])) return 1;
    return -1;
}
/* Returns 1 when this entry belongs to the visible map set for the given context.
 * Enemy subtypes outside the two approved values are never returned, even for
 * filter=0 全部. */
static int map_entry_visible(ModelCtx *c, const P1Entry *e, const XmMapFilter *f) {
    if (!c || !e || !f || f->filter < 0 || f->filter > 4) return 0;
    int cat = group_to_cat(c, (int)e->group);
    if (cat < 0) return 0;
    switch (cat) {
        case 0: {
            int bit = map_enemy_bit(e->sub);
            if (bit < 0) return 0; /* 任务敌人/剧情敌人/打捞敌人 and unknown sub */
            if (f->filter == 0) return 1; /* 全部 ignores subtype selection, not scope */
            return f->filter == 1 && ((f->enemy_mask >> bit) & 1u);
        }
        case 1:
            /* NPC is one top-level layer only; no area/npc subtype subfilter. */
            return f->filter == 0 || f->filter == 2;
        case 2: {
            int bit = map_collect_bit(e->sub);
            if (bit < 0) return 0;
            if (f->filter == 0) return 1;
            return f->filter == 3 && ((f->collect_mask >> bit) & 1u);
        }
        case 3:
            /* Chest is an independent P4.11 option in the 采集/宝箱 layer.  It
             * keeps its top-level layer and is ignored by 全部, like every
             * other subtype mask. */
            if (f->filter == 0) return 1;
            return f->filter == 3 &&
                   ((f->collect_mask >> XM_COLLECT_CHEST_INDEX) & 1u);
        case 4:
            return f->filter == 0 || f->filter == 1; /* salvage is a companion, never subfiltered */
        default:
            return 0;
    }
}
static int fill_point_map_filtered(ModelCtx *c, int map, int gp, const XmMapFilter *f,
                                   Xc2PointInfo *out) {
    P1PointView pv;
    if (!p1_point_at(&c->store, gp, &pv)) return 0;
    int n = p1_point_entry_count(&c->store, gp);
    int visible = 0;
    for (int k = 0; k < n; ++k) {
        int idx = p1_point_entry(&c->store, gp, k);
        P1Entry e;
        if (p1_entry_at(&c->store, idx, &e) && map_entry_visible(c, &e, f)) ++visible;
    }
    if (visible <= 0) return 0;
    int chosen_eid = 0, chosen_cat = -1;
    for (int cat = 0; cat < 5 && !chosen_eid; ++cat) {
        int want_group = c->cat_group[cat];
        if (want_group < 0) continue;
        for (int k = 0; k < n; ++k) {
            int idx = p1_point_entry(&c->store, gp, k);
            P1Entry e;
            if (!p1_entry_at(&c->store, idx, &e)) continue;
            if ((int)e.group != want_group) continue;
            if (!map_entry_visible(c, &e, f)) continue;
            chosen_eid = (int)e.id;
            chosen_cat = cat;
            break;
        }
    }
    if (!chosen_eid) return 0;
    if (!out) return 1;
    out->x = pv.x;
    out->y = pv.y;
    out->pid = gp;
    out->entry_id = chosen_eid;
    out->category = chosen_cat;
    out->entry_count = visible;
    return 1;
}
int xm_map_point_count_ex(int map, const XmMapFilter *f) {
    ModelCtx *c = cur();
    if (!c->ready || !f || f->filter < 0 || f->filter > 4 || f->filter == 4) return 0;
    int n = p1_map_point_count(&c->store, map);
    int count = 0;
    for (int i = 0; i < n; ++i) {
        int gp = p1_map_point(&c->store, map, i);
        if (gp >= 0 && fill_point_map_filtered(c, map, gp, f, 0)) ++count;
    }
    return count;
}
int xm_map_point_filtered_ex(int map, const XmMapFilter *f, int idx, Xc2PointInfo *out) {
    ModelCtx *c = cur();
    if (!c->ready || !f || !out || idx < 0 || f->filter < 0 || f->filter > 4 ||
        f->filter == 4) return 0;
    int n = p1_map_point_count(&c->store, map);
    int seen = 0;
    for (int i = 0; i < n; ++i) {
        int gp = p1_map_point(&c->store, map, i);
        if (gp < 0) continue;
        Xc2PointInfo pi;
        if (!fill_point_map_filtered(c, map, gp, f, &pi)) continue;
        if (seen++ == idx) {
            *out = pi;
            return 1;
        }
    }
    return 0;
}
int xm_point_get_ex(int map, int pid, const XmMapFilter *f, Xc2PointInfo *out) {
    ModelCtx *c = cur();
    if (!c->ready || !f || !out || f->filter < 0 || f->filter > 4 || f->filter == 4) return 0;
    if (p1_point_map(&c->store, pid) != map) return 0;
    return fill_point_map_filtered(c, map, pid, f, out);
}
int xm_point_entries_ex(int map, int pid, const XmMapFilter *f, int *ids, int max) {
    ModelCtx *c = cur();
    if (!c->ready || !f || !ids || max <= 0 || f->filter < 0 || f->filter > 4 ||
        f->filter == 4) return 0;
    if (p1_point_map(&c->store, pid) != map) return 0;
    int n = p1_point_entry_count(&c->store, pid);
    int written = 0;
    for (int k = 0; k < n && written < max; ++k) {
        int idx = p1_point_entry(&c->store, pid, k);
        P1Entry e;
        if (p1_entry_at(&c->store, idx, &e) && map_entry_visible(c, &e, f))
            ids[written++] = (int)e.id;
    }
    return written;
}

int xm_point_chest_entries(int map, int pid, int *ids, int max) {
    ModelCtx *c = cur();
    if (!c->ready || map < 0 || pid < 0) return 0;
    if (p1_point_map(&c->store, pid) != map) return 0;
    int n = p1_point_entry_count(&c->store, pid);
    int count = 0;
    for (int k = 0; k < n; ++k) {
        int idx = p1_point_entry(&c->store, pid, k);
        P1Entry e;
        if (!p1_entry_at(&c->store, idx, &e)) continue;
        const char *group = xm_entry_group((int)e.id);
        if (group && strcmp(group, "宝箱") == 0) {
            if (ids && max > 0 && count < max) ids[count] = (int)e.id;
            ++count;
        }
    }
    return count;
}

int xm_point_chest_count(int map, int pid) {
    return xm_point_chest_entries(map, pid, 0, 0);
}

static int map_entry_category(int entry_id) {
    const char *grp = xm_entry_group(entry_id);
    if (!grp || !grp[0]) return -1;
    for (int cat = 0; cat < 5; ++cat) {
        const char *name = xm_category_name(cat);
        if (name && strcmp(grp, name) == 0) return cat;
    }
    return -1;
}

int xm_map_cell_entries_grid_ex(int map, int grid, int cx, int cy,
                                const XmMapFilter *f, XmMapCellEntry *out, int max,
                                int *total_entries, int *total_points) {
    ModelCtx *c = cur();
    if (total_entries) *total_entries = 0;
    if (total_points) *total_points = 0;
    if (!c->ready || !f || (!out && max > 0) || grid < 1 || grid > 128 ||
        cx < 0 || cx >= grid || cy < 0 || cy >= grid)
        return 0;
    if (max < 0) max = 0;
    int written = 0;
    int n = xm_map_point_count_ex(map, f);
    for (int i = 0; i < n; ++i) {
        Xc2PointInfo pi;
        if (!xm_map_point_filtered_ex(map, f, i, &pi)) continue;
        int pcx = (int)(pi.x / 100.0f * (float)grid);
        int pcy = (int)(pi.y / 100.0f * (float)grid);
        if (pcx < 0) pcx = 0;
        if (pcy < 0) pcy = 0;
        if (pcx >= grid) pcx = grid - 1;
        if (pcy >= grid) pcy = grid - 1;
        if (pcx != cx || pcy != cy) continue;
        int ids[32];
        int ne = xm_point_entries_ex(map, pi.pid, f, ids, 32);
        if (ne <= 0) continue;
        if (total_points) (*total_points)++;
        for (int k = 0; k < ne; ++k) {
            int cat = map_entry_category(ids[k]);
            if (cat < 0) continue;
            if (total_entries) (*total_entries)++;
            if (out && written < max) {
                out[written].pid = pi.pid;
                out[written].entry_id = ids[k];
                out[written].category = cat;
                written++;
            }
        }
    }
    /* Deterministic list order: category ascending, then point id, then entry id. */
    for (int i = 1; i < written; ++i) {
        XmMapCellEntry cur_e = out[i];
        int j = i - 1;
        while (j >= 0) {
            XmMapCellEntry *prev = &out[j];
            int after = (prev->category > cur_e.category) ||
                        (prev->category == cur_e.category && prev->pid > cur_e.pid) ||
                        (prev->category == cur_e.category && prev->pid == cur_e.pid &&
                         prev->entry_id > cur_e.entry_id);
            if (!after) break;
            out[j + 1] = *prev;
            --j;
        }
        out[j + 1] = cur_e;
    }
    return written;
}

int xm_map_cell_entries_ex(int map, int cx, int cy, const XmMapFilter *f,
                           XmMapCellEntry *out, int max,
                           int *total_entries, int *total_points) {
    return xm_map_cell_entries_grid_ex(map, 16, cx, cy, f, out, max,
                                       total_entries, total_points);
}

/* ---- entries/detail ------------------------------------------------------------------------ */
static int find_idx(ModelCtx *c, int id) {
    if (!c->ready || id <= 0) return -1;
    return p1_entry_index_by_id(&c->store, (uint32_t)id);
}
static int owner_index_of(ModelCtx *c, int idx) {
    P1Entry e;
    if (!p1_entry_at(&c->store, idx, &e)) return idx;
    if (e.kind == 2 && e.owner_index != 0xFFFFFFFFu) return (int)e.owner_index;
    return idx;
}
static int load_detail_idx(ModelCtx *c, int idx) {
    if (idx < 0) return 0;
    if (p1_detail_loaded(&c->store) == idx) return 1;
    return p1_detail_load(&c->store, idx) == P1_OK;
}

int xm_entry_info(int id, Xc2EntryInfo *out) {
    ModelCtx *c = cur();
    if (!out) return 0;
    int idx = find_idx(c, id);
    if (idx < 0) return 0;
    P1Entry e;
    if (!p1_entry_at(&c->store, idx, &e)) return 0;
    memset(out, 0, sizeof(*out));
    out->id = (int)e.id;
    out->edition = e.edition == 1 ? 1 : 0;
    out->is_subpage = e.kind == 2 ? 1 : 0;
    out->owner_id = (int)e.id;
    out->target_tab = -1;
    if (e.kind == 2 && e.owner_index != 0xFFFFFFFFu) {
        P1Entry o;
        if (p1_entry_at(&c->store, (int)e.owner_index, &o)) out->owner_id = (int)o.id;
        out->target_tab = (int)e.initial_tab;
    }
    out->has_spoiler = (int)e.has_spoiler;
    out->has_issue = 0;
    out->is_blade = e.kind == 1 ? 1 : 0;
    return 1;
}
const char *xm_entry_name(int id) {
    ModelCtx *c = cur();
    int idx = find_idx(c, id);
    if (idx < 0) return "";
    P1Entry e;
    if (!p1_entry_at(&c->store, idx, &e)) return "";
    return strp(e.name);
}
const char *xm_entry_group(int id) {
    ModelCtx *c = cur();
    int idx = find_idx(c, id);
    if (idx < 0) return "";
    P1Entry e;
    if (!p1_entry_at(&c->store, idx, &e)) return "";
    return strp(p1_group_name(&c->store, e.group));
}
const char *xm_entry_issue(int id) {
    ModelCtx *c = cur();
    int idx = find_idx(c, id);
    if (!load_detail_idx(c, idx)) return "";
    P1Str s = p1_detail_issue(&c->store);
    uint32_t n = s.n;
    if (n >= XM_ISSUE_BYTES) n = XM_ISSUE_BYTES - 1;
    if (s.p && n) memcpy(c->issue_buf, s.p, n);
    c->issue_buf[n] = 0;
    return c->issue_buf;
}
const char *xm_entry_source(int id) {
    ModelCtx *c = cur();
    int idx = find_idx(c, id);
    if (!load_detail_idx(c, idx)) return "";
    P1Str s = p1_detail_source(&c->store);
    uint32_t n = s.n;
    if (n >= XM_ISSUE_BYTES) n = XM_ISSUE_BYTES - 1;
    if (s.p && n) memcpy(c->issue_buf + XM_ISSUE_BYTES / 2, s.p, n);
    c->issue_buf[XM_ISSUE_BYTES / 2 + n] = 0;
    return c->issue_buf + XM_ISSUE_BYTES / 2;
}
const char *xm_entry_raw(int id) {
    ModelCtx *c = cur();
    int idx = find_idx(c, id);
    if (!load_detail_idx(c, idx)) return "";
    P1Str s = p1_detail_raw(&c->store);
    uint32_t n = s.n;
    if (n >= XM_RAW_BYTES) n = XM_RAW_BYTES - 1;
    if (s.p && n) memcpy(c->raw_buf, s.p, n);
    c->raw_buf[n] = 0;
    return c->raw_buf;
}

int xm_tab_count(int id) {
    ModelCtx *c = cur();
    int idx = find_idx(c, id);
    if (idx < 0) return 0;
    idx = owner_index_of(c, idx);
    if (!load_detail_idx(c, idx)) return 0;
    return p1_tab_count(&c->store);
}
static const char *copy_title(ModelCtx *c, P1Str s) {
    c->title_slot = (c->title_slot + 1) % XM_TITLE_SLOTS;
    char *dst = c->title_ring[c->title_slot];
    uint32_t n = s.n;
    if (!s.p) n = 0;
    if (n >= XM_TITLE_LEN) n = XM_TITLE_LEN - 1;
    if (n) memcpy(dst, s.p, n);
    dst[n] = 0;
    return dst;
}
const char *xm_tab_title(int id, int tab) {
    ModelCtx *c = cur();
    int idx = find_idx(c, id);
    if (idx < 0) return "";
    idx = owner_index_of(c, idx);
    if (!load_detail_idx(c, idx)) return "";
    P1TabView tv;
    if (!p1_tab(&c->store, tab, &tv)) return "";
    return copy_title(c, tv.title);
}
int xm_tab_block_count(int id, int tab) {
    ModelCtx *c = cur();
    int idx = find_idx(c, id);
    if (idx < 0) return 0;
    idx = owner_index_of(c, idx);
    if (!load_detail_idx(c, idx)) return 0;
    P1TabView tv;
    if (!p1_tab(&c->store, tab, &tv)) return 0;
    return (int)tv.block_count;
}
static void bappend(ModelCtx *c, int *len, const char *s, uint32_t n) {
    if (!s) return;
    int cap = XM_BLOCK_BYTES;
    for (uint32_t i = 0; i < n && *len < cap - 1; ++i) {
        char ch = s[i];
        if (ch == '\r') continue;
        c->block_buf[(*len)++] = ch;
    }
    c->block_buf[*len] = 0;
}
static void bappend_cstr(ModelCtx *c, int *len, const char *s) {
    bappend(c, len, s, (uint32_t)strlen(s));
}
int xm_tab_block(int id, int tab, int block, Xc2Block *out) {
    ModelCtx *c = cur();
    if (!out) return 0;
    int idx = find_idx(c, id);
    if (idx < 0) return 0;
    idx = owner_index_of(c, idx);
    if (!load_detail_idx(c, idx)) return 0;
    P1BlockView bv;
    if (!p1_block(&c->store, tab, block, &bv)) return 0;
    int len = 0;
    c->block_buf[0] = 0;
    for (int n = 0; n < (int)bv.node_count; ++n) {
        P1NodeView nv;
        if (!p1_node(&c->store, tab, block, n, &nv)) continue;
        if (nv.kind == P1_NODE_PARA) {
            bappend(c, &len, nv.text.p, nv.text.n);
            bappend_cstr(c, &len, "\n\n");
        } else if (nv.kind == P1_NODE_TABLE) {
            if (nv.caption.n > 0) {
                bappend_cstr(c, &len, "【");
                bappend(c, &len, nv.caption.p, nv.caption.n);
                bappend_cstr(c, &len, "】\n");
            }
            for (int r = 0; r < (int)nv.count; ++r) {
                P1RowView rv;
                if (!p1_row(&c->store, tab, block, n, r, &rv)) continue;
                for (int cell = 0; cell < (int)rv.cell_count; ++cell) {
                    P1Str cv = p1_cell(&c->store, tab, block, n, r, cell);
                    bappend(c, &len, cv.p, cv.n);
                    if (cell + 1 < (int)rv.cell_count) bappend_cstr(c, &len, "  |  ");
                }
                bappend_cstr(c, &len, "\n");
            }
            bappend_cstr(c, &len, "\n");
        } else if (nv.kind == P1_NODE_LIST) {
            for (int it = 0; it < (int)nv.count; ++it) {
                P1Str item = p1_list_item(&c->store, tab, block, n, it);
                char prefix[16];
                if (nv.ordered)
                    snprintf(prefix, sizeof(prefix), "%d. ", it + 1);
                else
                    snprintf(prefix, sizeof(prefix), "· ");
                bappend_cstr(c, &len, prefix);
                bappend(c, &len, item.p, item.n);
                bappend_cstr(c, &len, "\n");
            }
            bappend_cstr(c, &len, "\n");
        }
        if (len >= XM_BLOCK_BYTES - 16) break;
    }
    out->title = bv.title.n > 0 ? copy_title(c, bv.title) : "";
    out->text = c->block_buf;
    out->spoiler = (bv.flags & P1_BLK_SPOILER) ? 1 : 0;
    out->fold = (bv.flags & P1_BLK_FOLD) ? 1 : 0;
    out->wide = (bv.flags & P1_BLK_WIDE) ? 1 : 0;
    return 1;
}

/* Docs result surfaces (search results, live preview, group counts and the
 * detail boundary) require the same visible-record membership as
 * local-enhancement/doc-index.bin.  That index is built from the xc2-local
 * guide-catalog hidden rule (93 base + 8 Torna), so this keeps every path
 * consistent with the docs home/category filters without duplicating IDs.
 * p4d_entry_info() returns 0 when the index is unavailable, so callers fail
 * closed rather than falling back to raw P1 records. */
int xm_doc_entry_visible(int id) {
    P4dEntry de;
    return p4d_entry_info(id, &de) == 1;
}

int xm_search_page(const char *query, int ed, int group, int offset, int limit, int *ids,
                   int *total) {
    ModelCtx *c = cur();
    if (total) *total = 0;
    if (!c->ready) return 0;
    P1Query q;
    p1_query_init(&q, &c->store, ed, group, -1, P1_SORT_SOURCE);
    p1_query_set_text(&q, query ? query : "");
    if (offset < 0) offset = 0;
    if (limit < 0) limit = 0;
    int written = 0;
    int seen = 0;
    int idx = -1;
    while ((idx = p1_query_next(&q)) >= 0) {
        P1Entry e;
        if (!p1_entry_at(&c->store, idx, &e)) continue;
        if (!xm_doc_entry_visible((int)e.id)) continue;
        if (seen >= offset && ids && written < limit)
            ids[written++] = (int)e.id;
        ++seen;
    }
    if (total) *total = seen;
    return written;
}

int xm_entry_map_count(int entry_id) {
    ModelCtx *c = cur();
    int idx = find_idx(c, entry_id);
    if (idx < 0) return 0;
    return p1_entry_point_count(&c->store, idx);
}
int xm_entry_map_point(int entry_id, int i, int *map, float *x, float *y) {
    ModelCtx *c = cur();
    int idx = find_idx(c, entry_id);
    if (idx < 0) return 0;
    int gp = p1_entry_point(&c->store, idx, i);
    if (gp < 0) return 0;
    int m = p1_point_map(&c->store, gp);
    P1MapView mv;
    P1PointView pv;
    if (m < 0 || !p1_map_at(&c->store, m, &mv) || !p1_point_at(&c->store, gp, &pv)) return 0;
    if (map) *map = m;
    if (x) *x = pv.x;
    if (y) *y = pv.y;
    return 1;
}
