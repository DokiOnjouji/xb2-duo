/* XC2-Duo P4 offline map-enhancement runtime. See xc2_p4map.h. */
#include "xc2_p4map.h"
#include "dsmod_module_abi.h"

extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *dst, int c, size_t n);
extern size_t strlen(const char *s);
extern int strcmp(const char *a, const char *b);
extern int memcmp(const void *a, const void *b, size_t n);
extern int snprintf(char *buf, size_t n, const char *fmt, ...);

#define P4M_CATALOG_PATH "file:map-enhancement/catalog.bin"
#define P4M_RASTER_PREFIX "file:map-enhancement/rasters/"
#define P4M_RASTER_SUFFIX ".rgba"
#define P4M_MAGIC "X2P4MAP1"
#define P4M_VERSION 1u

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
static float rdf32(const uint8_t *p) {
    uint32_t u = rd32(p);
    float f;
    memcpy(&f, &u, 4);
    return f;
}
static int finite_d(double v) { return v == v && (v - v) == 0.0; }
static int finite_f(float v) { return v == v && (v - v) == 0.0f; }

typedef struct {
    const EdenDsmodHostApi *host;
    int state; /* 0 untried, 1 parsed catalog, -1 malformed/missing */
    int count;
    int valid_count;
    int declared_count;
    int verify_state[P4M_WINDOW_COUNT]; /* tick only: -2 unknown, else validated file state */
    unsigned char raw[P4M_INDEX_MAX_BYTES];
} P4mCatalog;

static P4mCatalog g_tick_ix;
static P4mCatalog g_worker_ix;

typedef struct {
    int valid;
    int rec;
    uint32_t age;
} P4mSlot;
static P4mSlot g_slots[P4M_SLOT_COUNT];
static unsigned char g_pixels[P4M_SLOT_COUNT][(size_t)P4M_MAX_PIXELS * 4u];
static unsigned char g_check_pixels[(size_t)P4M_MAX_PIXELS * 4u];
static uint32_t g_age;
static int g_hits, g_misses, g_errors, g_loads;

static uint32_t g_crc_table[256];
static int g_crc_ready;
static void crc_init(void) {
    if (g_crc_ready) return;
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        g_crc_table[i] = c;
    }
    g_crc_ready = 1;
}
static uint32_t crc32_bytes(const unsigned char *p, uint32_t n) {
    uint32_t c = 0xFFFFFFFFu;
    crc_init();
    for (uint32_t i = 0; i < n; ++i) c = g_crc_table[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
    return ~c;
}

static const unsigned char *rec_ptr(const P4mCatalog *ix, int i) {
    return ix->raw + P4M_HEADER_BYTES + (uint32_t)i * P4M_REC_SIZE;
}
static int fixed_name_len(const unsigned char *p, int cap) {
    int n = 0;
    while (n < cap && p[n]) ++n;
    if (n <= 0 || n >= cap) return 0;
    for (int k = n; k < cap; ++k) if (p[k]) return 0;
    for (int k = 0; k < n; ++k) if (p[k] < 0x20 || p[k] > 0x7E) return 0;
    return n;
}

static int rec_valid(const P4mCatalog *ix, int i) {
    if (!ix || ix->state != 1 || i < 0 || i >= ix->count) return 0;
    const unsigned char *r = rec_ptr(ix, i);
    if (!fixed_name_len(r, 8) || !fixed_name_len(r + 8, 32) || !fixed_name_len(r + 128, 32))
        return 0;
    int raw_map = rd16(r + 40), fi = rd16(r + 42), fc = rd16(r + 44), ui = rd16(r + 46);
    int sw = rd16(r + 48), sh = rd16(r + 50), iw = rd16(r + 52), ih = rd16(r + 54);
    /* 3/6 are the retained base-game groups; 40/41 are DLC3 groups; 0 marks a static
     * P4.8 base window without a verified game raw-map binding. Lookup stays by map_id. */
    if (raw_map > 255 || fi < 1 || fc < 1 || fi > fc || ui > 95) return 0;
    if (sw < 8 || sh < 8 || sw > P4M_MAX_SIDE || sh > P4M_MAX_SIDE ||
        (long)sw * (long)sh > (long)P4M_MAX_PIXELS) return 0;
    float rx = rdf32(r + 56), ry = rdf32(r + 60), rw = rdf32(r + 64), rh = rdf32(r + 68);
    float lx = rdf32(r + 72), ux = rdf32(r + 76), lz = rdf32(r + 80), uz = rdf32(r + 84);
    if (!finite_f(rx) || !finite_f(ry) || !finite_f(rw) || !finite_f(rh) ||
        !finite_f(lx) || !finite_f(ux) || !finite_f(lz) || !finite_f(uz)) return 0;
    if (rx < 0.0f || ry < 0.0f || rw <= 0.0f || rh <= 0.0f ||
        rx + rw > (float)sw + 1e-3f || ry + rh > (float)sh + 1e-3f) return 0;
    if (!(lx < ux) || !(lz < uz)) return 0;
    for (int k = 0; k < 6; ++k) if (!finite_f(rdf32(r + 88 + k * 4))) return 0;
    float ex0 = rdf32(r + 88), ex1 = rdf32(r + 92), ey0 = rdf32(r + 96);
    float ey1 = rdf32(r + 100), ez0 = rdf32(r + 104), ez1 = rdf32(r + 108);
    if (ex0 > ex1 || ey0 > ey1 || ez0 > ez1 ||
        ex0 < lx - 1e-3f || ex1 > ux + 1e-3f || ez0 < lz - 1e-3f || ez1 > uz + 1e-3f) return 0;
    uint32_t bytes = rd32(r + 112), flags = rd32(r + 120), resv = rd32(r + 124);
    if (flags & ~1u || resv != 0) return 0;
    for (int k = 0; k < 32; ++k) if (r[160 + k]) return 0;
    if (flags & 1u) {
        if (iw < 8 || ih < 8 || iw > P4M_MAX_SIDE || ih > P4M_MAX_SIDE ||
            (long)iw * (long)ih > (long)P4M_MAX_PIXELS) return 0;
        if (bytes != (uint32_t)iw * (uint32_t)ih * 4u) return 0;
    } else if (iw != 0 || ih != 0 || bytes != 0) {
        return 0;
    }
    /* enforce uniqueness among earlier records */
    for (int k = 0; k < i; ++k) {
        const unsigned char *q = rec_ptr(ix, k);
        if (memcmp(q, r, 8) == 0 || memcmp(q + 8, r + 8, 32) == 0) return 0;
        if (rd16(q + 40) == (uint16_t)raw_map && memcmp(q + 128, r + 128, 32) == 0 &&
            rd16(q + 42) == (uint16_t)fi) return 0;
    }
    return 1;
}

static void catalog_load(P4mCatalog *ix, const EdenDsmodHostApi *host) {
    if (!ix || ix->state != 0) return;
    if (!host) return;
    ix->host = host;
    if (!host->read_romfs) {
        ix->state = -1;
        return;
    }
    size_t need = host->read_romfs(host->userdata, P4M_CATALOG_PATH, 0, 0, 0);
    if (need != (size_t)P4M_INDEX_MAX_BYTES) {
        ix->state = -1;
        return;
    }
    size_t got = host->read_romfs(host->userdata, P4M_CATALOG_PATH, 0, ix->raw, need);
    if (got != need) {
        ix->state = -1;
        return;
    }
    if (memcmp(ix->raw, P4M_MAGIC, 8) != 0 || rd32(ix->raw + 8) != P4M_VERSION ||
        rd32(ix->raw + 12) != P4M_REC_SIZE || rd32(ix->raw + 16) != P4M_WINDOW_COUNT ||
        rd32(ix->raw + 20) != P4M_INDEX_MAX_BYTES || rd32(ix->raw + 28) != 0) {
        ix->state = -1;
        return;
    }
    if (crc32_bytes(ix->raw + P4M_HEADER_BYTES, P4M_WINDOW_COUNT * P4M_REC_SIZE) !=
        rd32(ix->raw + 24)) {
        ix->state = -1;
        return;
    }
    ix->count = P4M_WINDOW_COUNT;
    ix->state = 1;
    for (int i = 0; i < P4M_WINDOW_COUNT; ++i) ix->verify_state[i] = -2;
    for (int i = 0; i < ix->count; ++i) {
        if (!rec_valid(ix, i)) {
            ix->state = -1;
            ix->valid_count = 0;
            ix->declared_count = 0;
            return;
        }
        ++ix->valid_count;
        if (rd32(rec_ptr(ix, i) + 120) & 1u) ++ix->declared_count;
    }
}

/* ---- P4.15 map-popup-only point details (collect materials / chest drops) ---- */
typedef struct {
    const EdenDsmodHostApi *host;
    int state; /* 0 untried, 1 valid, -1 malformed/missing */
    int count, item_count;
    int items_off, strings_off, total;
    unsigned char raw[P4M_POINT_DETAILS_MAX_BYTES];
} P4mPointTable;

static P4mPointTable g_tick_pts;
static P4mPointTable g_worker_pts;
static _Thread_local P4mPointTable *tl_pts;

static P4mPointTable *pts_cur(void) {
    return tl_pts ? tl_pts : &g_tick_pts;
}

static int pts_ref_ok(const P4mPointTable *t, uint32_t off, uint16_t len) {
    if (!t || t->strings_off < (int)P4M_POINT_DETAILS_HEADER ||
        t->strings_off > t->total)
        return 0;
    uint32_t slen = (uint32_t)(t->total - t->strings_off);
    if (off > slen || len > slen - off) return 0;
    uint32_t end = (uint32_t)t->strings_off + off + len;
    if (end >= (uint32_t)t->total || t->raw[end] != 0) return 0;
    for (uint32_t i = 0; i < len; ++i)
        if (t->raw[t->strings_off + off + i] == 0) return 0;
    return 1;
}

static void points_load(P4mPointTable *t, const EdenDsmodHostApi *host) {
    if (!t || t->state != 0 || !host) return;
    t->host = host;
    if (!host->read_romfs) {
        t->state = -1;
        return;
    }
    size_t need = host->read_romfs(host->userdata, P4M_POINT_DETAILS_PATH, 0, 0, 0);
    if (need < P4M_POINT_DETAILS_HEADER || need > P4M_POINT_DETAILS_MAX_BYTES) {
        t->state = -1;
        return;
    }
    size_t got = host->read_romfs(host->userdata, P4M_POINT_DETAILS_PATH, 0, t->raw, need);
    if (got != need) {
        t->state = -1;
        return;
    }
    unsigned char *b = t->raw;
    if (memcmp(b, "X2P4PNT1", 8) != 0 || rd32(b + 8) != P4M_POINT_DETAILS_VERSION ||
        rd32(b + 12) != P4M_POINT_DETAILS_REC || rd32(b + 16) != P4M_POINT_DETAILS_ITEM) {
        t->state = -1;
        return;
    }
    uint32_t n = rd32(b + 20), ni = rd32(b + 24);
    uint32_t roff = rd32(b + 28), ioff = rd32(b + 32), soff = rd32(b + 36);
    uint32_t total = rd32(b + 40), crc = rd32(b + 44);
    if (n == 0 || n > 4096 || ni > 20000 || total != need ||
        roff != P4M_POINT_DETAILS_HEADER ||
        ioff != roff + n * P4M_POINT_DETAILS_REC ||
        soff != ioff + ni * P4M_POINT_DETAILS_ITEM || soff > total ||
        crc32_bytes(b + P4M_POINT_DETAILS_HEADER, total - P4M_POINT_DETAILS_HEADER) != crc) {
        t->state = -1;
        return;
    }
    for (int k = 48; k < 64; ++k)
        if (b[k] != 0) {
            t->state = -1;
            return;
        }
    t->count = (int)n;
    t->item_count = (int)ni;
    t->items_off = (int)ioff;
    t->strings_off = (int)soff;
    t->total = (int)total;
    uint32_t prev_id = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const unsigned char *r = b + roff + i * P4M_POINT_DETAILS_REC;
        uint32_t eid = rd32(r), first = rd32(r + 16);
        int kind = r[4], status = r[5], flags = r[6];
        int mn = rd16(r + 8), mx = rd16(r + 10);
        uint32_t ic = rd16(r + 12);
        if (eid == 0 || eid <= prev_id || (kind != 1 && kind != 2) ||
            status < 0 || status > 2 || (flags & ~3) != 0 || r[7] != 0 ||
            mn > mx || first > ni ||
            ic > ni - first ||
            rd16(r + 14) != 0 ||
            !pts_ref_ok(t, rd32(r + 20), rd16(r + 24)) || rd16(r + 26) != 0 ||
            !pts_ref_ok(t, rd32(r + 28), rd16(r + 32)) || rd16(r + 34) != 0 ||
            !pts_ref_ok(t, rd32(r + 36), rd16(r + 40)) || rd16(r + 42) != 0 ||
            !pts_ref_ok(t, rd32(r + 44), rd16(r + 48)) || rd16(r + 50) != 0 ||
            !pts_ref_ok(t, rd32(r + 52), rd16(r + 56)) || rd16(r + 58) != 0 ||
            rd32(r + 60) != 0) {
            t->state = -1;
            return;
        }
        for (uint32_t k = 0; k < ic; ++k) {
            const unsigned char *it = b + ioff + (first + (uint32_t)k) * P4M_POINT_DETAILS_ITEM;
            if (rd16(it + 4) == 0 || !pts_ref_ok(t, rd32(it + 0), rd16(it + 4)) ||
                !pts_ref_ok(t, rd32(it + 8), rd16(it + 6)) ||
                !pts_ref_ok(t, rd32(it + 16), rd16(it + 12)) ||
                !pts_ref_ok(t, rd32(it + 20), rd16(it + 14))) {
                t->state = -1;
                return;
            }
        }
        prev_id = eid;
    }
    t->state = 1;
}

void p4m_tick_begin(const struct EdenDsmodHostApi *host) {
    if (host) catalog_load(&g_tick_ix, host);
    else if (g_tick_ix.host) catalog_load(&g_tick_ix, g_tick_ix.host);
    if (host) points_load(&g_tick_pts, host);
    else if (g_tick_pts.host) points_load(&g_tick_pts, g_tick_pts.host);
    tl_pts = &g_tick_pts;
}
void p4m_worker_begin(const struct EdenDsmodHostApi *host) {
    if (host) catalog_load(&g_worker_ix, host);
    else if (g_worker_ix.host) catalog_load(&g_worker_ix, g_worker_ix.host);
    if (host) points_load(&g_worker_pts, host);
    else if (g_worker_pts.host) points_load(&g_worker_pts, g_worker_pts.host);
    tl_pts = &g_worker_pts;
}

int p4m_point_details_state(void) {
    P4mPointTable *t = pts_cur();
    return t->state;
}
int p4m_point_details_count(void) {
    P4mPointTable *t = pts_cur();
    return t->state == 1 ? t->count : 0;
}

int p4m_point_detail(int entry_id, P4mPointDetail *out) {
    P4mPointTable *t = pts_cur();
    if (!out || t->state != 1 || entry_id <= 0) return 0;
    int lo = 0, hi = t->count;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        const unsigned char *r = t->raw + P4M_POINT_DETAILS_HEADER +
                                 (uint32_t)mid * P4M_POINT_DETAILS_REC;
        uint32_t eid = rd32(r);
        if ((int)eid == entry_id) {
            memset(out, 0, sizeof(*out));
            out->kind = r[4];
            out->status = r[5];
            out->min_qty = rd16(r + 8);
            out->max_qty = rd16(r + 10);
            out->item_count = rd16(r + 12);
            out->first_item = (int)rd32(r + 16);
            out->sub_len = rd16(r + 24);
            out->sub = (const char *)(t->raw + t->strings_off + rd32(r + 20));
            out->area_len = rd16(r + 32);
            out->area = (const char *)(t->raw + t->strings_off + rd32(r + 28));
            out->gold_len = rd16(r + 40);
            out->gold = (const char *)(t->raw + t->strings_off + rd32(r + 36));
            out->needs_len = rd16(r + 48);
            out->needs = (const char *)(t->raw + t->strings_off + rd32(r + 44));
            out->when_len = rd16(r + 56);
            out->when = (const char *)(t->raw + t->strings_off + rd32(r + 52));
            out->needs_present = (r[6] & 1) != 0;
            out->when_present = (r[6] & 2) != 0;
            return 1;
        }
        if (eid < (uint32_t)entry_id) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}

int p4m_point_item(const P4mPointDetail *detail, int index, P4mPointItemView *out) {
    P4mPointTable *t = pts_cur();
    if (!detail || !out || t->state != 1 || index < 0 || index >= detail->item_count) return 0;
    const unsigned char *it = t->raw + t->items_off +
                              (uint32_t)(detail->first_item + index) * P4M_POINT_DETAILS_ITEM;
    memset(out, 0, sizeof(*out));
    out->name_len = rd16(it + 4);
    out->name = (const char *)(t->raw + t->strings_off + rd32(it + 0));
    out->qty_len = rd16(it + 6);
    out->qty = (const char *)(t->raw + t->strings_off + rd32(it + 8));
    out->chance_len = rd16(it + 12);
    out->chance = (const char *)(t->raw + t->strings_off + rd32(it + 16));
    out->rarity_len = rd16(it + 14);
    out->rarity = (const char *)(t->raw + t->strings_off + rd32(it + 20));
    return 1;
}

int p4m_catalog_count(void) { return g_tick_ix.state == 1 ? g_tick_ix.valid_count : 0; }
int p4m_declared_image_count(void) { return g_tick_ix.state == 1 ? g_tick_ix.declared_count : 0; }

const char *p4m_state_name(int state) {
    switch (state) {
        case P4M_OK: return "OK";
        case P4M_NO_IMAGE: return "NO_IMAGE";
        case P4M_NO_CATALOG: return "NO_CATALOG";
        case P4M_BAD_CATALOG: return "BAD_CATALOG";
        case P4M_UNKNOWN_WINDOW: return "UNKNOWN_WINDOW";
        case P4M_BAD_SIZE: return "BAD_SIZE";
        case P4M_MISSING_IMAGE: return "MISSING_IMAGE";
        case P4M_BAD_CRC: return "BAD_CRC";
        case P4M_OUT_OF_BOUNDS: return "OUT_OF_BOUNDS";
        case P4M_BAD_PROJECTION: return "BAD_PROJECTION";
        case P4M_LOADING_WAIT: return "LOADING_WAIT";
        default: return "UNKNOWN";
    }
}

static int catalog_find(const P4mCatalog *ix, const char *map_id, int sw, int sh) {
    if (!ix || ix->state != 1) return -1;
    if (!map_id || sw <= 0 || sh <= 0) return -1;
    for (int i = 0; i < ix->count; ++i) {
        const unsigned char *r = rec_ptr(ix, i);
        if (strcmp((const char *)(r + 8), map_id) == 0)
            return (rd16(r + 48) == (uint16_t)sw && rd16(r + 50) == (uint16_t)sh) ? i : -1;
    }
    return -1;
}

int p4m_window_index(const char *map_id) {
    if (!map_id || g_tick_ix.state != 1) return -1;
    for (int i = 0; i < g_tick_ix.count; ++i)
        if (strcmp((const char *)(rec_ptr(&g_tick_ix, i) + 8), map_id) == 0) return i;
    return -1;
}
const char *p4m_window_id(int index) {
    if (g_tick_ix.state != 1 || index < 0 || index >= g_tick_ix.count) return 0;
    return (const char *)(rec_ptr(&g_tick_ix, index) + 0);
}
int p4m_window_meta(int index, P4mWindowMeta *out) {
    if (!out || g_tick_ix.state != 1 || index < 0 || index >= g_tick_ix.count) return 0;
    const unsigned char *r = rec_ptr(&g_tick_ix, index);
    memset(out, 0, sizeof(*out));
    out->raw_map_id = rd16(r + 40);
    out->floor_index = rd16(r + 42);
    out->floor_count = rd16(r + 44);
    out->ui_map_index = rd16(r + 46);
    out->source_w = rd16(r + 48);
    out->source_h = rd16(r + 50);
    out->image_w = rd16(r + 52);
    out->image_h = rd16(r + 54);
    out->declared_image = (rd32(r + 120) & 1u) ? 1 : 0;
    return 1;
}

int p4m_query_map(const char *map_id, int src_w, int src_h) {
    if (g_tick_ix.state == 0) return P4M_NO_CATALOG;
    if (g_tick_ix.state != 1) return P4M_BAD_CATALOG;
    int i = catalog_find(&g_tick_ix, map_id, src_w, src_h);
    if (i < 0) return P4M_UNKNOWN_WINDOW;
    const unsigned char *r = rec_ptr(&g_tick_ix, i);
    if (!(rd32(r + 120) & 1u)) return P4M_NO_IMAGE;
    if (g_tick_ix.verify_state[i] == -2 && g_tick_ix.host && g_tick_ix.host->read_romfs) {
        char path[128];
        snprintf(path, sizeof(path), "%s%s%s", P4M_RASTER_PREFIX,
                 (const char *)r, P4M_RASTER_SUFFIX);
        uint32_t bytes = rd32(r + 112);
        size_t need = g_tick_ix.host->read_romfs(g_tick_ix.host->userdata, path, 0, 0, 0);
        int st;
        if (need == 0) st = P4M_MISSING_IMAGE;
        else if (need != (size_t)bytes) st = P4M_BAD_SIZE;
        else if (g_tick_ix.host->read_romfs(g_tick_ix.host->userdata, path, 0,
                                            g_check_pixels, need) != need) st = P4M_BAD_SIZE;
        else if (crc32_bytes(g_check_pixels, bytes) != rd32(r + 116)) st = P4M_BAD_CRC;
        else st = P4M_OK;
        g_tick_ix.verify_state[i] = st;
    } else if (g_tick_ix.verify_state[i] == -2) {
        return P4M_BAD_CATALOG;
    }
    return g_tick_ix.verify_state[i];
}

int p4m_get_map(const char *map_id, int src_w, int src_h, P4mImageView *out) {
    if (!out) return P4M_NO_CATALOG;
    if (g_worker_ix.state == 0) return P4M_NO_CATALOG;
    if (g_worker_ix.state != 1) return P4M_BAD_CATALOG;
    int rec = catalog_find(&g_worker_ix, map_id, src_w, src_h);
    if (rec < 0) return P4M_UNKNOWN_WINDOW;
    const unsigned char *r = rec_ptr(&g_worker_ix, rec);
    int iw = rd16(r + 52), ih = rd16(r + 54);
    uint32_t flags = rd32(r + 120);
    if (!(flags & 1u) || iw <= 0 || ih <= 0) return P4M_NO_IMAGE;
    uint32_t bytes = rd32(r + 112), want_crc = rd32(r + 116);
    int slot = -1;
    for (int i = 0; i < P4M_SLOT_COUNT; ++i)
        if (g_slots[i].valid && g_slots[i].rec == rec) { slot = i; break; }
    if (slot >= 0) {
        ++g_hits;
        g_slots[slot].age = ++g_age;
    } else {
        ++g_misses;
        int victim = -1;
        for (int i = 0; i < P4M_SLOT_COUNT; ++i) {
            if (!g_slots[i].valid) { victim = i; break; }
            if (victim < 0 || g_slots[i].age < g_slots[victim].age) victim = i;
        }
        if (victim < 0) victim = 0;
        slot = victim;
        g_slots[slot].valid = 0;
        char path[128];
        snprintf(path, sizeof(path), "%s%s%s", P4M_RASTER_PREFIX,
                 (const char *)r, P4M_RASTER_SUFFIX);
        const EdenDsmodHostApi *host = g_worker_ix.host;
        if (!host || !host->read_romfs) return P4M_BAD_CATALOG;
        size_t need = host->read_romfs(host->userdata, path, 0, 0, 0);
        if (need == 0) { ++g_errors; return P4M_MISSING_IMAGE; }
        if (need != (size_t)bytes) { ++g_errors; return P4M_BAD_SIZE; }
        size_t got = host->read_romfs(host->userdata, path, 0, g_pixels[slot], need);
        if (got != need) { ++g_errors; return P4M_BAD_SIZE; }
        if (crc32_bytes(g_pixels[slot], bytes) != want_crc) { ++g_errors; return P4M_BAD_CRC; }
        g_slots[slot].valid = 1;
        g_slots[slot].rec = rec;
        g_slots[slot].age = ++g_age;
        ++g_loads;
    }
    memset(out, 0, sizeof(*out));
    out->rgba = g_pixels[slot];
    out->source_w = src_w;
    out->source_h = src_h;
    out->image_w = iw;
    out->image_h = ih;
    out->roi_x = rdf32(r + 56);
    out->roi_y = rdf32(r + 60);
    out->roi_w = rdf32(r + 64);
    out->roi_h = rdf32(r + 68);
    return P4M_OK;
}

int p4m_project_world(int window_index, double x, double y, double z, P4mProjection *out) {
    if (!out) return P4M_BAD_PROJECTION;
    if (g_tick_ix.state == 0) return P4M_NO_CATALOG;
    if (g_tick_ix.state != 1) return P4M_BAD_CATALOG;
    if (window_index < 0 || window_index >= g_tick_ix.count) return P4M_UNKNOWN_WINDOW;
    const unsigned char *r = rec_ptr(&g_tick_ix, window_index);
    uint32_t flags = rd32(r + 120);
    if (!(flags & 1u)) return P4M_NO_IMAGE;
    if (!finite_d(x) || !finite_d(y) || !finite_d(z)) return P4M_BAD_PROJECTION;
    double ex0 = (double)rdf32(r + 88), ex1 = (double)rdf32(r + 92);
    double ey0 = (double)rdf32(r + 96), ey1 = (double)rdf32(r + 100);
    double ez0 = (double)rdf32(r + 104), ez1 = (double)rdf32(r + 108);
    if (x < ex0 || x > ex1 || y < ey0 || y > ey1 || z < ez0 || z > ez1)
        return P4M_OUT_OF_BOUNDS;
    double lx = (double)rdf32(r + 72), ux = (double)rdf32(r + 76);
    double lz = (double)rdf32(r + 80), uz = (double)rdf32(r + 84);
    double dx = ux - lx, dz = uz - lz;
    if (!(dx > 0.0) || !(dz > 0.0)) return P4M_BAD_PROJECTION;
    int sw = rd16(r + 48), sh = rd16(r + 50), iw = rd16(r + 52), ih = rd16(r + 54);
    double sx = (x - lx) / dx * (double)sw;
    double sy = (z - lz) / dz * (double)sh;
    if (!finite_d(sx) || !finite_d(sy) || sx < -1e-6 || sy < -1e-6 ||
        sx > (double)sw + 1e-6 || sy > (double)sh + 1e-6) return P4M_OUT_OF_BOUNDS;
    if (sx < 0.0) sx = 0.0;
    if (sy < 0.0) sy = 0.0;
    double rx = (double)rdf32(r + 56), ry = (double)rdf32(r + 60);
    double rw = (double)rdf32(r + 64), rh = (double)rdf32(r + 68);
    if (!(rw > 0.0) || !(rh > 0.0) || !(iw > 0) || !(ih > 0)) return P4M_BAD_PROJECTION;
    memset(out, 0, sizeof(*out));
    out->source_x = sx;
    out->source_y = sy;
    out->image_x = (sx - rx) / rw * (double)iw;
    out->image_y = (sy - ry) / rh * (double)ih;
    out->percent_x = sx / (double)sw * 100.0;
    out->percent_y = sy / (double)sh * 100.0;
    if (!finite_d(out->image_x) || !finite_d(out->image_y) ||
        !finite_d(out->percent_x) || !finite_d(out->percent_y)) return P4M_BAD_PROJECTION;
    return P4M_OK;
}

void p4m_cache_stats(int *hits, int *misses, int *errors, int *loads, int *slots_loaded) {
    if (hits) *hits = g_hits;
    if (misses) *misses = g_misses;
    if (errors) *errors = g_errors;
    if (loads) *loads = g_loads;
    if (slots_loaded) {
        int n = 0;
        for (int i = 0; i < P4M_SLOT_COUNT; ++i) if (g_slots[i].valid) ++n;
        *slots_loaded = n;
    }
}
