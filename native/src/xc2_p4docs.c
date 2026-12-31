/* XC2-Duo P4.3 documentation browse index reader.  See xc2_p4docs.h. */
#include "xc2_p4docs.h"
#include "dsmod_module_abi.h"

extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *dst, int c, size_t n);
extern size_t strlen(const char *s);
extern int memcmp(const void *a, const void *b, size_t n);
extern int strcmp(const char *a, const char *b);

#define P4D_PATH "file:local-enhancement/doc-index.bin"
#define P4D_HEADER_SIZE 44u
#define P4D_BUCKET_SIZE 24u
#define P4D_FILTER_SIZE 16u
#define P4D_RECORD_SIZE 32u
#define P4D_SALVAGE_PATH "file:local-enhancement/salvage-tables.bin"
#define P4D_SALVAGE_HEADER 64u
#define P4D_SALVAGE_ENTRY 16u
#define P4D_SALVAGE_PAGE 48u
#define P4D_SALVAGE_CELL 8u

static unsigned char g_doc[P4D_MAX_BYTES + 4u];
static unsigned char g_doc_check[P4D_MAX_BYTES + 4u];
static size_t g_doc_len;
static int g_doc_state; /* 0 untried, 1 valid, -1 bad/missing */
static uint32_t g_rec_off;
static uint32_t g_str_off;
static uint32_t g_bucket_n;
static uint32_t g_records_n;
static uint32_t g_filters_n;
static uint32_t g_crc_table[256];
static int g_crc_ready;
#define P4D_IDHASH_SIZE 32768u
static uint32_t g_idhash[P4D_IDHASH_SIZE];

/* P4.18 salvage source tables.  Kept separate from the browse index so the
 * original doc-index format and all of its offsets stay unchanged. */
static unsigned char g_salvage[P4D_SALVAGE_MAX_BYTES + 4u];
static size_t g_salvage_len;
static int g_salvage_state; /* 0 untried, 1 valid, -1 bad/missing */
static uint32_t g_salvage_entry_n;
static uint32_t g_salvage_page_n;
static uint32_t g_salvage_cell_n;
static uint32_t g_salvage_entry_off;
static uint32_t g_salvage_page_off;
static uint32_t g_salvage_cell_off;
static uint32_t g_salvage_str_off;

#define P4D_AREA_GROUP_MAX 64
typedef struct {
    int bucket;
    const char *key;   /* raw source area; empty string for unlabelled */
    const char *name;  /* display name, literal for unlabelled */
    int total;
    int kind[2];       /* bucket 2: [0]=普通(非稀有), [1]=稀有(珍稀种) */
    int first;         /* source record order, stable tiebreak */
} P4dAreaGroup;
static P4dAreaGroup g_area[P4D_AREA_GROUP_MAX];
static int g_area_n;
static int g_area_start[P4D_BUCKET_COUNT];
static int g_area_n_bucket[P4D_BUCKET_COUNT];

static uint16_t rd16(const unsigned char *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t rd32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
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

static const unsigned char *bucket_at(uint32_t b) {
    return g_doc + P4D_HEADER_SIZE + b * P4D_BUCKET_SIZE;
}
static const unsigned char *filter_at(uint32_t f) {
    return g_doc + P4D_HEADER_SIZE + g_bucket_n * P4D_BUCKET_SIZE + f * P4D_FILTER_SIZE;
}
static const unsigned char *record_at(uint32_t i) {
    return g_doc + g_rec_off + i * P4D_RECORD_SIZE;
}
static int idhash_find(int id) {
    if (id <= 0 || g_doc_state != 1) return -1;
    uint32_t h = ((uint32_t)id * 2654435761u) & (P4D_IDHASH_SIZE - 1u);
    for (uint32_t n = 0; n < P4D_IDHASH_SIZE; ++n) {
        uint32_t idx = g_idhash[h];
        if (idx == 0xFFFFFFFFu) return -1;
        if ((int)rd32(record_at(idx)) == id) return (int)idx;
        h = (h + 1u) & (P4D_IDHASH_SIZE - 1u);
    }
    return -1;
}
static int pool_str_ok(uint32_t off, uint32_t len) {
    if (g_str_off >= g_doc_len || off >= g_doc_len - g_str_off)
        return 0;
    uint64_t end = (uint64_t)g_str_off + (uint64_t)off + (uint64_t)len;
    if (end >= g_doc_len) return 0;
    return g_doc[end] == 0;
}
static const char *pool_str(uint32_t off, uint32_t len) {
    if (!pool_str_ok(off, len)) return "";
    return (const char *)(g_doc + g_str_off + off);
}

static const unsigned char *salvage_entry_at(uint32_t i) {
    return g_salvage + g_salvage_entry_off + i * P4D_SALVAGE_ENTRY;
}
static const unsigned char *salvage_page_at(uint32_t i) {
    return g_salvage + g_salvage_page_off + i * P4D_SALVAGE_PAGE;
}
static const unsigned char *salvage_cell_at(uint32_t i) {
    return g_salvage + g_salvage_cell_off + i * P4D_SALVAGE_CELL;
}
static int salvage_pool_ok(uint32_t off, uint32_t len) {
    if (g_salvage_state != 1 || g_salvage_str_off >= g_salvage_len) return 0;
    if (off >= g_salvage_len - g_salvage_str_off) return 0;
    uint64_t end = (uint64_t)g_salvage_str_off + (uint64_t)off + (uint64_t)len;
    if (end >= g_salvage_len) return 0;
    return g_salvage[end] == 0;
}
static const char *salvage_pool_str(uint32_t off, uint32_t len) {
    if (!salvage_pool_ok(off, len)) return "";
    return (const char *)(g_salvage + g_salvage_str_off + off);
}

static void salvage_load(const struct EdenDsmodHostApi *host) {
    if (g_salvage_state) return;
    if (!host || !host->read_romfs) {
        g_salvage_state = -1;
        return;
    }
    size_t need = host->read_romfs(host->userdata, P4D_SALVAGE_PATH, 0, 0, 0);
    if (need < P4D_SALVAGE_HEADER || need > P4D_SALVAGE_MAX_BYTES) {
        g_salvage_state = -1;
        return;
    }
    unsigned char hdr[P4D_SALVAGE_HEADER];
    if (host->read_romfs(host->userdata, P4D_SALVAGE_PATH, 0, hdr,
                         P4D_SALVAGE_HEADER) != P4D_SALVAGE_HEADER) {
        g_salvage_state = -1;
        return;
    }
    uint32_t version = rd32(hdr + 8), entries = rd32(hdr + 12), pages = rd32(hdr + 16);
    uint32_t cells = rd32(hdr + 20), str_bytes = rd32(hdr + 24);
    uint32_t entry_off = rd32(hdr + 28), page_off = rd32(hdr + 32);
    uint32_t cell_off = rd32(hdr + 36), str_off = rd32(hdr + 40);
    uint32_t total = rd32(hdr + 44), crc_want = rd32(hdr + 48);
    int reserved_zero = 1;
    for (int i = 52; i < 64; ++i) if (hdr[i] != 0) reserved_zero = 0;
    if (memcmp(hdr, "X2P4SLG1", 8) != 0 || version != 1u || !reserved_zero ||
        entries == 0 || entries > 64 || pages == 0 || pages > 4096 ||
        cells == 0 || cells > 32768 || str_bytes == 0 ||
        entry_off != P4D_SALVAGE_HEADER ||
        page_off != entry_off + entries * P4D_SALVAGE_ENTRY ||
        cell_off != page_off + pages * P4D_SALVAGE_PAGE ||
        str_off != cell_off + cells * P4D_SALVAGE_CELL ||
        (uint64_t)str_off + (uint64_t)str_bytes != total || total != need) {
        g_salvage_state = -1;
        return;
    }
    if (host->read_romfs(host->userdata, P4D_SALVAGE_PATH, 0, g_salvage, need) != need) {
        g_salvage_state = -1;
        return;
    }
    if (memcmp(g_salvage, hdr, P4D_SALVAGE_HEADER) != 0 ||
        crc32_bytes(g_salvage + P4D_SALVAGE_HEADER,
                    (uint32_t)need - P4D_SALVAGE_HEADER) != crc_want) {
        g_salvage_state = -1;
        return;
    }
    g_salvage_len = need;
    g_salvage_entry_n = entries;
    g_salvage_page_n = pages;
    g_salvage_cell_n = cells;
    g_salvage_entry_off = entry_off;
    g_salvage_page_off = page_off;
    g_salvage_cell_off = cell_off;
    g_salvage_str_off = str_off;
    g_salvage_state = 1;
    for (uint32_t i = 0; i < entries; ++i) {
        const unsigned char *e = salvage_entry_at(i);
        uint32_t id = rd32(e), first = rd32(e + 4), count = rd32(e + 8);
        if (id == 0 || (uint64_t)first + (uint64_t)count > pages) {
            g_salvage_state = -1;
            return;
        }
    }
    for (uint32_t i = 0; i < pages; ++i) {
        const unsigned char *p = salvage_page_at(i);
        uint32_t first_cell = rd32(p), rows = rd32(p + 4);
        uint32_t cols = rd16(p + 8);
        if (rows == 0 || rows > 64 || (cols != 2u && cols != 4u && cols != 6u) ||
            (uint64_t)first_cell + (uint64_t)rows * cols > cells) {
            g_salvage_state = -1;
            return;
        }
        for (uint32_t k = 0; k < 4; ++k) {
            if (!salvage_pool_ok(rd32(p + 12 + k * 8), rd32(p + 16 + k * 8))) {
                g_salvage_state = -1;
                return;
            }
        }
    }
    for (uint32_t i = 0; i < cells; ++i) {
        const unsigned char *c = salvage_cell_at(i);
        if (!salvage_pool_ok(rd32(c), rd32(c + 4))) {
            g_salvage_state = -1;
            return;
        }
    }
}

static int area_group_before(const P4dAreaGroup *a, const P4dAreaGroup *b) {
    int au = a->key[0] == 0, bu = b->key[0] == 0;
    if (au != bu) return au < bu;
    if (a->total != b->total) return a->total > b->total;
    return a->first < b->first;
}

static void build_area_groups(void) {
    memset(g_area_start, 0, sizeof(g_area_start));
    memset(g_area_n_bucket, 0, sizeof(g_area_n_bucket));
    g_area_n = 0;
    static const int area_buckets[] = {2, 3, 4, 5, 9};
    for (unsigned ab = 0; ab < sizeof(area_buckets) / sizeof(area_buckets[0]); ++ab) {
        int bucket = area_buckets[ab];
        int base = g_area_n;
        g_area_start[bucket] = base;
        for (uint32_t i = 0; i < g_records_n; ++i) {
            const unsigned char *r = record_at(i);
            if ((int)rd16(r + 4) != bucket) continue;
            const char *area = pool_str(rd32(r + 16), rd16(r + 24));
            const char *sub = pool_str(rd32(r + 12), rd16(r + 22));
            int k = -1;
            for (int j = base; j < g_area_n; ++j)
                if (strcmp(g_area[j].key, area) == 0) { k = j; break; }
            if (k < 0) {
                if (g_area_n >= P4D_AREA_GROUP_MAX) {
                    g_area_n = base;
                    break;
                }
                k = g_area_n++;
                g_area[k].bucket = bucket;
                g_area[k].key = area;
                g_area[k].name = area[0] ? area : "未标注地区";
                g_area[k].total = 0;
                g_area[k].kind[0] = g_area[k].kind[1] = 0;
                g_area[k].first = (int)i;
            }
            g_area[k].total++;
            if (bucket == 2)
                g_area[k].kind[strcmp(sub, "珍稀种") == 0 ? 1 : 0]++;
        }
        g_area_n_bucket[bucket] = g_area_n - base;
        /* Count descending, source order tiebreak, unlabelled group last. */
        for (int i = base + 1; i < g_area_n; ++i) {
            P4dAreaGroup v = g_area[i];
            int j = i - 1;
            while (j >= base && area_group_before(&v, &g_area[j])) {
                g_area[j + 1] = g_area[j];
                --j;
            }
            g_area[j + 1] = v;
        }
    }
}

static int area_group_index(int bucket, int group) {
    if (bucket < 0 || bucket >= P4D_BUCKET_COUNT || group < 0 ||
        group >= g_area_n_bucket[bucket]) return -1;
    return g_area_start[bucket] + group;
}

void p4d_begin(const struct EdenDsmodHostApi *host) {
    if (g_doc_state) return;
    if (!host || !host->read_romfs) {
        g_doc_state = -1;
        return;
    }
    size_t need = host->read_romfs(host->userdata, P4D_PATH, 0, 0, 0);
    if (need < P4D_HEADER_SIZE + P4D_BUCKET_COUNT * P4D_BUCKET_SIZE ||
        need > P4D_MAX_BYTES) {
        g_doc_state = -1;
        return;
    }
    if (host->read_romfs(host->userdata, P4D_PATH, 0, g_doc_check, need) != need) {
        g_doc_state = -1;
        return;
    }
    if (memcmp(g_doc_check, "X2P4DOC1", 8) != 0 || rd32(g_doc_check + 8) != 1u ||
        rd32(g_doc_check + 12) != P4D_BUCKET_COUNT || rd32(g_doc_check + 16) == 0 ||
        rd32(g_doc_check + 16) > 20000 || rd32(g_doc_check + 20) != need ||
        rd32(g_doc_check + 36) != P4D_RECORD_SIZE || rd32(g_doc_check + 40) != 0) {
        g_doc_state = -1;
        return;
    }
    uint32_t crc_want = rd32(g_doc_check + 24);
    uint32_t records_off = rd32(g_doc_check + 28);
    uint32_t strings_off = rd32(g_doc_check + 32);
    uint32_t records_n = rd32(g_doc_check + 16);
    uint32_t filter_n = 0;
    if (records_off < P4D_HEADER_SIZE + P4D_BUCKET_COUNT * P4D_BUCKET_SIZE ||
        strings_off < records_off || (uint64_t)records_off + (uint64_t)records_n * P4D_RECORD_SIZE > strings_off ||
        strings_off >= need) {
        g_doc_state = -1;
        return;
    }
    /* Filter table sits between bucket table and record table, 16 bytes each. */
    filter_n = (records_off - (P4D_HEADER_SIZE + P4D_BUCKET_COUNT * P4D_BUCKET_SIZE)) /
               P4D_FILTER_SIZE;
    if ((P4D_HEADER_SIZE + P4D_BUCKET_COUNT * P4D_BUCKET_SIZE + filter_n * P4D_FILTER_SIZE) !=
        records_off || filter_n == 0) {
        g_doc_state = -1;
        return;
    }
    if (crc32_bytes(g_doc_check + P4D_HEADER_SIZE, (uint32_t)need - P4D_HEADER_SIZE) !=
        crc_want) {
        g_doc_state = -1;
        return;
    }
    memcpy(g_doc, g_doc_check, need);
    g_doc_len = need;
    g_rec_off = records_off;
    g_str_off = strings_off;
    g_bucket_n = P4D_BUCKET_COUNT;
    g_records_n = records_n;
    g_filters_n = filter_n;
    for (uint32_t b = 0; b < g_bucket_n; ++b) {
        const unsigned char *rec = bucket_at(b);
        uint32_t name_off = rd32(rec), name_len = rd32(rec + 4);
        uint32_t fb = rd32(rec + 8), fc = rd32(rec + 12), total = rd32(rec + 16);
        if (!pool_str_ok(name_off, name_len) || fb + fc > filter_n || fc == 0) {
            g_doc_state = -1;
            return;
        }
        (void)total;
    }
    for (uint32_t f = 0; f < filter_n; ++f) {
        const unsigned char *rec = filter_at(f);
        uint32_t lo = rd32(rec), ll = rd32(rec + 4), count = rd32(rec + 8), b = rd32(rec + 12);
        if (!pool_str_ok(lo, ll) || b >= g_bucket_n) {
            g_doc_state = -1;
            return;
        }
        (void)count;
    }
    for (uint32_t i = 0; i < records_n; ++i) {
        const unsigned char *r = record_at(i);
        uint32_t id = rd32(r), no = rd32(r + 8), so = rd32(r + 12), ao = rd32(r + 16);
        uint16_t b = rd16(r + 4), f = rd16(r + 6);
        uint16_t nl = rd16(r + 20), sl = rd16(r + 22), al = rd16(r + 24), flags = rd16(r + 26);
        if (!id || b >= g_bucket_n || flags != 0 || rd32(r + 28) != 0) {
            g_doc_state = -1;
            return;
        }
        if (f >= rd32(bucket_at(b) + 12)) {
            g_doc_state = -1;
            return;
        }
        if (!pool_str_ok(no, nl) || !pool_str_ok(so, sl) || !pool_str_ok(ao, al)) {
            g_doc_state = -1;
            return;
        }
    }
    memset(g_idhash, 0xFF, sizeof(g_idhash));
    for (uint32_t i = 0; i < g_records_n; ++i) {
        uint32_t id = rd32(record_at(i));
        uint32_t h = (id * 2654435761u) & (P4D_IDHASH_SIZE - 1u);
        while (g_idhash[h] != 0xFFFFFFFFu) h = (h + 1u) & (P4D_IDHASH_SIZE - 1u);
        g_idhash[h] = i;
    }
    build_area_groups();
    g_doc_state = 1;
    salvage_load(host);
}
int p4d_state(void) { return g_doc_state; }
int p4d_record_count(void) { return g_doc_state == 1 ? (int)g_records_n : 0; }
int p4d_bucket_count(void) { return g_doc_state == 1 ? (int)g_bucket_n : 0; }
const char *p4d_bucket_name(int bucket) {
    if (g_doc_state != 1 || bucket < 0 || bucket >= (int)g_bucket_n) return "";
    const unsigned char *r = bucket_at((uint32_t)bucket);
    return pool_str(rd32(r), rd32(r + 4));
}
int p4d_bucket_total(int bucket) {
    if (g_doc_state != 1 || bucket < 0 || bucket >= (int)g_bucket_n) return 0;
    return (int)rd32(bucket_at((uint32_t)bucket) + 16);
}
int p4d_filter_count(int bucket) {
    if (g_doc_state != 1 || bucket < 0 || bucket >= (int)g_bucket_n) return 0;
    return (int)rd32(bucket_at((uint32_t)bucket) + 12);
}
const char *p4d_filter_label(int bucket, int filter) {
    if (g_doc_state != 1 || bucket < 0 || bucket >= (int)g_bucket_n) return "";
    const unsigned char *b = bucket_at((uint32_t)bucket);
    uint32_t base = rd32(b + 8), n = rd32(b + 12);
    if (filter < 0 || (uint32_t)filter >= n) return "";
    const unsigned char *f = filter_at(base + (uint32_t)filter);
    return pool_str(rd32(f), rd32(f + 4));
}
int p4d_filter_total(int bucket, int filter) {
    if (g_doc_state != 1 || bucket < 0 || bucket >= (int)g_bucket_n) return 0;
    const unsigned char *b = bucket_at((uint32_t)bucket);
    uint32_t base = rd32(b + 8), n = rd32(b + 12);
    if (filter < 0 || (uint32_t)filter >= n) return 0;
    return (int)rd32(filter_at(base + (uint32_t)filter) + 8);
}
static int record_matches(const unsigned char *r, int bucket, int filter) {
    if ((int)rd16(r + 4) != bucket) return 0;
    int f = (int)rd16(r + 6);
    /* P4.3 blade browse: five bladeTypes groups (1..5) form the main roster;
     * 61 companion pages live in filter 6.  "all main" (filter 0) intentionally
     * means 1..5, not the old flat 118-row list. */
    if (bucket == 1 && filter == 0) return f >= 1 && f <= 5;
    return filter == 0 || f == filter;
}
int p4d_list_total(int bucket, int filter) {
    if (g_doc_state != 1 || bucket < 0 || bucket >= (int)g_bucket_n) return 0;
    int total = 0;
    for (uint32_t i = 0; i < g_records_n; ++i)
        if (record_matches(record_at(i), bucket, filter)) ++total;
    return total;
}
int p4d_list_page(int bucket, int filter, int offset, int limit, P4dEntry *out, int *total) {
    int seen = 0, written = 0;
    if (total) *total = 0;
    if (g_doc_state != 1 || bucket < 0 || bucket >= (int)g_bucket_n || offset < 0 ||
        limit < 0 || (!out && limit > 0))
        return 0;
    for (uint32_t i = 0; i < g_records_n; ++i) {
        const unsigned char *r = record_at(i);
        if (!record_matches(r, bucket, filter)) continue;
        if (seen >= offset && written < limit) {
            P4dEntry *e = &out[written++];
            e->id = (int)rd32(r);
            e->bucket = bucket;
            e->filter = (int)rd16(r + 6);
            e->name = pool_str(rd32(r + 8), rd16(r + 20));
            e->sub = pool_str(rd32(r + 12), rd16(r + 22));
            e->area = pool_str(rd32(r + 16), rd16(r + 24));
        }
        ++seen;
    }
    if (total) *total = seen;
    return written;
}
int p4d_entry_info(int id, P4dEntry *out) {
    if (g_doc_state != 1 || !out || id <= 0) return 0;
    int idx = idhash_find(id);
    if (idx < 0) return 0;
    const unsigned char *r = record_at((uint32_t)idx);
    out->id = id;
    out->bucket = (int)rd16(r + 4);
    out->filter = (int)rd16(r + 6);
    out->name = pool_str(rd32(r + 8), rd16(r + 20));
    out->sub = pool_str(rd32(r + 12), rd16(r + 22));
    out->area = pool_str(rd32(r + 16), rd16(r + 24));
    return 1;
}

int p4d_area_group_count(int bucket) {
    if (g_doc_state != 1 || bucket < 0 || bucket >= P4D_BUCKET_COUNT) return 0;
    return g_area_n_bucket[bucket];
}
const char *p4d_area_group_name(int bucket, int group) {
    int i = area_group_index(bucket, group);
    return i < 0 ? "" : g_area[i].name;
}
int p4d_area_group_total(int bucket, int group) {
    int i = area_group_index(bucket, group);
    return i < 0 ? 0 : g_area[i].total;
}
int p4d_area_group_kind_total(int bucket, int group, int kind) {
    int i = area_group_index(bucket, group);
    if (i < 0) return 0;
    if (bucket == 2) return (kind >= 0 && kind < 2) ? g_area[i].kind[kind] : 0;
    return kind == 0 ? g_area[i].total : 0;
}
int p4d_area_list_total(int bucket, int group, int kind) {
    return p4d_area_group_kind_total(bucket, group, kind);
}
int p4d_area_list_page(int bucket, int group, int kind, int offset, int limit,
                       P4dEntry *out, int *total) {
    int gi = area_group_index(bucket, group);
    if (total) *total = 0;
    if (g_doc_state != 1 || gi < 0 || offset < 0 || limit < 0 || (!out && limit > 0)) return 0;
    if (bucket != 2 && bucket != 5) return 0;
    if (bucket == 2 && (kind < 0 || kind > 1)) return 0;
    if (bucket == 5 && kind != 0) return 0;
    const P4dAreaGroup *g = &g_area[gi];
    int seen = 0, written = 0;
    for (uint32_t i = 0; i < g_records_n; ++i) {
        const unsigned char *r = record_at(i);
        if ((int)rd16(r + 4) != bucket) continue;
        if (strcmp(pool_str(rd32(r + 16), rd16(r + 24)), g->key) != 0) continue;
        if (bucket == 2) {
            int rare = strcmp(pool_str(rd32(r + 12), rd16(r + 22)), "珍稀种") == 0;
            if ((kind == 1) != rare) continue;
        }
        if (seen >= offset && written < limit) {
            P4dEntry *e = &out[written++];
            e->id = (int)rd32(r);
            e->bucket = bucket;
            e->filter = (int)rd16(r + 6);
            e->name = pool_str(rd32(r + 8), rd16(r + 20));
            e->sub = pool_str(rd32(r + 12), rd16(r + 22));
            e->area = pool_str(rd32(r + 16), rd16(r + 24));
        }
        ++seen;
    }
    if (total) *total = seen;
    return written;
}

typedef struct {
    const char *key;
    const char *name;
    int total;
    int first;
} P4dCatGroup;

static int cat_groups(int bucket, int filter, P4dCatGroup *out, int max) {
    int n = 0;
    if (g_doc_state != 1 || !out || max <= 0) return 0;
    for (uint32_t i = 0; i < g_records_n; ++i) {
        const unsigned char *r = record_at(i);
        if (!record_matches(r, bucket, filter)) continue;
        const char *sub = pool_str(rd32(r + 12), rd16(r + 22));
        int k = -1;
        for (int j = 0; j < n; ++j)
            if (strcmp(out[j].key, sub) == 0) { k = j; break; }
        if (k < 0) {
            if (n >= max) break;
            k = n++;
            out[k].key = sub;
            out[k].name = sub[0] ? sub : "未标注";
            out[k].total = 0;
            out[k].first = (int)i;
        }
        out[k].total++;
    }
    for (int i = 1; i < n; ++i) {
        P4dCatGroup v = out[i];
        int j = i - 1;
        while (j >= 0 && (v.total > out[j].total ||
                          (v.total == out[j].total && v.first < out[j].first))) {
            out[j + 1] = out[j];
            --j;
        }
        out[j + 1] = v;
    }
    return n;
}

static int cat_group_at(int bucket, int filter, int group, P4dCatGroup *out) {
    if (group < 0) return 0;
    P4dCatGroup tmp[64];
    int n = cat_groups(bucket, filter, tmp, 64);
    if (group >= n) return 0;
    if (out) *out = tmp[group];
    return 1;
}

int p4d_cat_group_count(int bucket, int filter) {
    P4dCatGroup tmp[64];
    return cat_groups(bucket, filter, tmp, 64);
}

const char *p4d_cat_group_name(int bucket, int filter, int group) {
    if (group < 0) return "全部";
    P4dCatGroup g;
    return cat_group_at(bucket, filter, group, &g) ? g.name : "";
}

int p4d_cat_group_total(int bucket, int filter, int group) {
    if (group < 0) return p4d_filter_total(bucket, filter);
    P4dCatGroup g;
    return cat_group_at(bucket, filter, group, &g) ? g.total : 0;
}

int p4d_cat_list_page(int bucket, int filter, int group, int offset, int limit,
                      P4dEntry *out, int *total) {
    P4dCatGroup g;
    int all = group < 0;
    if (total) *total = 0;
    if (g_doc_state != 1 || offset < 0 || limit < 0 || (!out && limit > 0)) return 0;
    if (!all && !cat_group_at(bucket, filter, group, &g)) return 0;
    int seen = 0, written = 0;
    for (uint32_t i = 0; i < g_records_n; ++i) {
        const unsigned char *r = record_at(i);
        if (!record_matches(r, bucket, filter)) continue;
        const char *sub = pool_str(rd32(r + 12), rd16(r + 22));
        if (!all && strcmp(sub, g.key) != 0) continue;
        if (seen >= offset && written < limit) {
            P4dEntry *e = &out[written++];
            e->id = (int)rd32(r);
            e->bucket = bucket;
            e->filter = (int)rd16(r + 6);
            e->name = pool_str(rd32(r + 8), rd16(r + 20));
            e->sub = sub;
            e->area = pool_str(rd32(r + 16), rd16(r + 24));
        }
        ++seen;
    }
    if (total) *total = seen;
    return written;
}

int p4d_cat_list_total(int bucket, int filter, int group) {
    int total = 0;
    (void)p4d_cat_list_page(bucket, filter, group, 0, 0, 0, &total);
    return total;
}

int p4d_salvage_state(void) { return g_salvage_state; }

static int salvage_entry_index(int entry_id) {
    if (g_salvage_state != 1 || entry_id <= 0) return -1;
    for (uint32_t i = 0; i < g_salvage_entry_n; ++i)
        if ((int)rd32(salvage_entry_at(i)) == entry_id) return (int)i;
    return -1;
}

int p4d_salvage_page_count(int entry_id) {
    int idx = salvage_entry_index(entry_id);
    if (idx < 0) return 0;
    return (int)rd32(salvage_entry_at((uint32_t)idx) + 8);
}

int p4d_salvage_page(int entry_id, int page_index, P4dSalvagePage *out) {
    if (!out) return 0;
    int idx = salvage_entry_index(entry_id);
    if (idx < 0 || page_index < 0) return 0;
    const unsigned char *e = salvage_entry_at((uint32_t)idx);
    uint32_t first = rd32(e + 4), count = rd32(e + 8);
    if ((uint32_t)page_index >= count) return 0;
    const unsigned char *p = salvage_page_at(first + (uint32_t)page_index);
    out->weather = salvage_pool_str(rd32(p + 12), rd32(p + 16));
    out->keys = salvage_pool_str(rd32(p + 20), rd32(p + 24));
    out->bottle = salvage_pool_str(rd32(p + 28), rd32(p + 32));
    out->title = salvage_pool_str(rd32(p + 36), rd32(p + 40));
    out->rows = (int)rd32(p + 4);
    out->cols = (int)rd16(p + 8);
    out->first_cell = (int)rd32(p);
    return 1;
}

const char *p4d_salvage_cell(const P4dSalvagePage *page, int row, int col) {
    if (g_salvage_state != 1 || !page || row < 0 || col < 0 ||
        row >= page->rows || page->cols <= 0 || col >= page->cols) return "";
    uint64_t index = (uint64_t)page->first_cell +
                     (uint64_t)row * (uint64_t)page->cols + (uint64_t)col;
    if (index >= g_salvage_cell_n) return "";
    const unsigned char *c = salvage_cell_at((uint32_t)index);
    return salvage_pool_str(rd32(c), rd32(c + 4));
}
