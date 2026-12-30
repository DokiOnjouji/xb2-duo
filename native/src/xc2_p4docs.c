/* XC2-Duo P4.3 documentation browse index reader.  See xc2_p4docs.h. */
#include "xc2_p4docs.h"
#include "dsmod_module_abi.h"

extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *dst, int c, size_t n);
extern size_t strlen(const char *s);
extern int memcmp(const void *a, const void *b, size_t n);

#define P4D_PATH "file:local-enhancement/doc-index.bin"
#define P4D_HEADER_SIZE 44u
#define P4D_BUCKET_SIZE 24u
#define P4D_FILTER_SIZE 16u
#define P4D_RECORD_SIZE 32u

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
    g_doc_state = 1;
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
    for (uint32_t i = 0; i < g_records_n; ++i) {
        const unsigned char *r = record_at(i);
        if ((int)rd32(r) != id) continue;
        out->id = id;
        out->bucket = (int)rd16(r + 4);
        out->name = pool_str(rd32(r + 8), rd16(r + 20));
        out->sub = pool_str(rd32(r + 12), rd16(r + 22));
        out->area = pool_str(rd32(r + 16), rd16(r + 24));
        return 1;
    }
    return 0;
}
