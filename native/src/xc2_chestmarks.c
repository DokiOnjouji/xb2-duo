/* Versioned chest-entry key -> permanent slot map.  No file writes, no game
 * memory/save access, no player position. */
#include "xc2_chestmarks.h"
#include "dsmod_module_abi.h"

extern void *memcpy(void *dst, const void *src, size_t n);
extern int memcmp(const void *a, const void *b, size_t n);

#define XCM_MAGIC "X2P4CHM1"
#define XCM_VERSION 1u
#define XCM_HEADER 64u
#define XCM_RECORD 48u
#define XCM_MAP_FIELD 24u

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint32_t crc_table[256];
static int crc_ready;
static void crc_init(void) {
    if (crc_ready) return;
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        crc_table[i] = c;
    }
    crc_ready = 1;
}
static uint32_t crc32_bytes(const uint8_t *p, uint32_t n) {
    uint32_t c = 0xFFFFFFFFu;
    crc_init();
    for (uint32_t i = 0; i < n; ++i) c = crc_table[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
    return ~c;
}

typedef struct {
    const EdenDsmodHostApi *host;
    int state; /* 0 untried, 1 valid, 2 absent, -1 malformed */
    int count;
    unsigned char raw[XCM_MAX_BYTES];
} XcmContext;

static XcmContext g_tick;
static XcmContext g_worker;
static _Thread_local XcmContext *tl_ctx;

static XcmContext *cur(void) { return tl_ctx ? tl_ctx : &g_tick; }
static const uint8_t *rec(const XcmContext *c, int i) {
    return c->raw + XCM_HEADER + (uint32_t)i * XCM_RECORD;
}
static int map_field_valid(const uint8_t *p) {
    int n = 0;
    while (n < (int)XCM_MAP_FIELD && p[n]) ++n;
    if (n <= 0 || n >= (int)XCM_MAP_FIELD) return 0;
    for (int k = 0; k < n; ++k)
        if (p[k] < 0x21 || p[k] > 0x7E) return 0;
    for (int k = n + 1; k < (int)XCM_MAP_FIELD; ++k) if (p[k]) return 0;
    return n;
}

static void context_load(XcmContext *c, const EdenDsmodHostApi *host) {
    if (!c || c->state != 0) return;
    if (!host || !host->read_romfs) {
        c->state = 2;
        return;
    }
    c->host = host;
    size_t need = host->read_romfs(host->userdata, XCM_MAP_PATH, 0, 0, 0);
    if (need == 0) {
        c->state = 2;
        return;
    }
    if (need < XCM_HEADER || need > XCM_MAX_BYTES) {
        c->state = -1;
        return;
    }
    if (host->read_romfs(host->userdata, XCM_MAP_PATH, 0, c->raw, need) != need) {
        c->state = -1;
        return;
    }
    const uint8_t *b = c->raw;
    if (memcmp(b, XCM_MAGIC, 8) != 0 || rd32(b + 8) != XCM_VERSION ||
        rd32(b + 12) != XCM_HEADER || rd32(b + 16) != XCM_RECORD ||
        rd32(b + 20) != XCM_SLOTS || rd32(b + 28) != XCM_HEADER ||
        rd32(b + 32) != (uint32_t)need) {
        c->state = -1;
        return;
    }
    uint32_t count = rd32(b + 24);
    if (count > XCM_SLOTS || XCM_HEADER + count * XCM_RECORD != (uint32_t)need ||
        rd32(b + 36) != crc32_bytes(b + XCM_HEADER, count * XCM_RECORD)) {
        c->state = -1;
        return;
    }
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *r = rec(c, (int)i);
        if (rd32(r) >= XCM_SLOTS || rd32(r + 4) == 0 || !map_field_valid(r + 12)) {
            c->state = -1;
            return;
        }
        for (uint32_t k = 0; k < i; ++k) {
            const uint8_t *q = rec(c, (int)k);
            if (rd32(q) == rd32(r) ||
                (rd16(q + 8) == rd16(r + 8) && rd16(q + 10) == rd16(r + 10) &&
                 rd32(q + 4) == rd32(r + 4) && memcmp(q + 12, r + 12, XCM_MAP_FIELD) == 0)) {
                c->state = -1;
                return;
            }
        }
    }
    c->count = (int)count;
    c->state = 1;
}

void xcm_tick_begin(const struct EdenDsmodHostApi *host) {
    if (host) context_load(&g_tick, host);
    else if (g_tick.state == 0 && g_tick.host) context_load(&g_tick, g_tick.host);
    tl_ctx = &g_tick;
}
void xcm_worker_begin(const struct EdenDsmodHostApi *host) {
    if (host) context_load(&g_worker, host);
    else if (g_worker.state == 0 && g_worker.host) context_load(&g_worker, g_worker.host);
    tl_ctx = &g_worker;
}
int xcm_table_count(void) {
    XcmContext *c = cur();
    return c->state == 1 ? c->count : 0;
}
int xcm_table_ok(void) { return cur()->state == 1; }

int xcm_lookup(const char *map_id, int floor, int pid, int entry_id) {
    XcmContext *c = cur();
    if (c->state != 1 || !map_id || !map_id[0] || entry_id <= 0) return -1;
    size_t map_len = 0;
    while (map_id[map_len] && map_len < XCM_MAP_FIELD) ++map_len;
    if (map_len == 0 || map_len >= XCM_MAP_FIELD) return -1;
    for (int i = 0; i < c->count; ++i) {
        const uint8_t *r = rec(c, i);
        if (rd32(r + 4) != (uint32_t)entry_id || rd16(r + 8) != (uint16_t)floor ||
            rd16(r + 10) != (uint16_t)pid) continue;
        if (memcmp(r + 12, map_id, map_len) != 0 || r[12 + map_len] != 0) continue;
        return (int)rd32(r);
    }
    return -1;
}

int xcm_at(int slot, const char **map_id, int *floor, int *pid, int *entry_id) {
    XcmContext *c = cur();
    if (c->state != 1 || slot < 0 || slot >= XCM_SLOTS) return 0;
    for (int i = 0; i < c->count; ++i) {
        const uint8_t *r = rec(c, i);
        if (rd32(r) != (uint32_t)slot) continue;
        if (map_id) *map_id = (const char *)(r + 12);
        if (floor) *floor = rd16(r + 8);
        if (pid) *pid = rd16(r + 10);
        if (entry_id) *entry_id = (int)rd32(r + 4);
        return 1;
    }
    return 0;
}
