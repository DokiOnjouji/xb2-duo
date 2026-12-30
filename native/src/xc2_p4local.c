/* XC2-Duo P4 local guide-resource runtime. See xc2_p4local.h. */
#include "xc2_p4local.h"
#include "dsmod_module_abi.h"

extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *dst, int c, size_t n);
extern size_t strlen(const char *s);
extern int memcmp(const void *a, const void *b, size_t n);
extern int snprintf(char *buf, size_t n, const char *fmt, ...);

#define P4L_CATALOG_PATH "file:local-enhancement/catalog.bin"
#define P4L_IMAGE_PREFIX "file:local-enhancement/images/"
#define P4L_IMAGE_SUFFIX ".rgba"
#define P4L_MAGIC "X2P4LOC1"
#define P4L_VERSION 1u
#define P4L_REC_SIZE 96u
#define P4L_HEADER_BYTES 32u

static unsigned char g_catalog[P4L_MAX_CATALOG_BYTES + 1u];
static unsigned char g_image[P4L_MAX_IMAGE_BYTES + 4u];
static size_t g_catalog_len;
static int g_catalog_state; /* 0 untried, 1 valid, -1 bad/missing */
static int g_count;
static int g_image_count;
static const EdenDsmodHostApi *g_host;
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

static const unsigned char *rec_at(int i) {
    return g_catalog + P4L_HEADER_BYTES + (uint32_t)i * P4L_REC_SIZE;
}
static int range_ok(uint32_t off, uint32_t len) {
    if (off < P4L_HEADER_BYTES + (uint32_t)g_count * P4L_REC_SIZE) return 0;
    if (off >= g_catalog_len || len >= g_catalog_len) return 0;
    if ((uint64_t)off + (uint64_t)len + 1u > (uint64_t)g_catalog_len) return 0;
    return g_catalog[off + len] == 0;
}
static int rec_valid(int i) {
    const unsigned char *r = rec_at(i);
    uint32_t id = rd32(r), toff = rd32(r + 4), textoff = rd32(r + 12);
    uint16_t tlen = rd16(r + 8), flags = rd16(r + 10);
    uint32_t textlen = rd32(r + 16);
    if (!id || (flags & ~1u)) return 0;
    if (i && id <= rd32(rec_at(i - 1))) return 0;
    if (!tlen || !range_ok(toff, tlen)) return 0;
    if (!range_ok(textoff, textlen)) return 0;
    for (int k = 66; k < 96; ++k) if (r[k]) return 0;
    uint16_t gcount = rd16(r + 64);
    if (gcount > 8u) return 0;
    if (!(flags & 1u) && gcount != 0) return 0;
    if ((flags & 1u) && gcount == 0) return 0;
    if (flags & 1u) {
        int w = rd16(r + 20), h = rd16(r + 22);
        uint32_t bytes = rd32(r + 24);
        if (w != P4L_MAX_IMAGE_W || h != P4L_MAX_IMAGE_H ||
            bytes != (uint32_t)P4L_MAX_IMAGE_BYTES) return 0;
    } else {
        if (rd16(r + 20) || rd16(r + 22) || rd32(r + 24) || rd32(r + 28)) return 0;
        for (int k = 32; k < 64; ++k) if (r[k]) return 0;
    }
    return 1;
}

void p4l_begin(const struct EdenDsmodHostApi *host) {
    if (g_catalog_state) return;
    g_host = host;
    if (!host || !host->read_romfs) {
        g_catalog_state = -1;
        return;
    }
    size_t need = host->read_romfs(host->userdata, P4L_CATALOG_PATH, 0, 0, 0);
    if (need < P4L_HEADER_BYTES || need > P4L_MAX_CATALOG_BYTES) {
        g_catalog_state = -1;
        return;
    }
    size_t got = host->read_romfs(host->userdata, P4L_CATALOG_PATH, 0, g_catalog, need);
    if (got != need || memcmp(g_catalog, P4L_MAGIC, 8) != 0 ||
        rd32(g_catalog + 8) != P4L_VERSION || rd32(g_catalog + 12) != P4L_REC_SIZE ||
        rd32(g_catalog + 16) == 0 || rd32(g_catalog + 16) > 512 ||
        rd32(g_catalog + 20) != need) {
        g_catalog_state = -1;
        return;
    }
    g_catalog_len = need;
    g_count = (int)rd32(g_catalog + 16);
    if (rd32(g_catalog + 28) != P4L_HEADER_BYTES + (uint32_t)g_count * P4L_REC_SIZE ||
        crc32_bytes(g_catalog + P4L_HEADER_BYTES, (uint32_t)need - P4L_HEADER_BYTES) !=
            rd32(g_catalog + 24)) {
        g_catalog_state = -1;
        return;
    }
    g_image_count = 0;
    for (int i = 0; i < g_count; ++i) {
        if (!rec_valid(i)) {
            g_catalog_state = -1;
            g_count = 0;
            g_image_count = 0;
            return;
        }
        if (rd16(rec_at(i) + 10) & 1u) ++g_image_count;
    }
    g_catalog_state = 1;
}
int p4l_count(void) { return g_catalog_state == 1 ? g_count : 0; }
int p4l_image_count(void) { return g_catalog_state == 1 ? g_image_count : 0; }
int p4l_catalog_state(void) { return g_catalog_state; }

const char *p4l_state_name(int state) {
    switch (state) {
        case P4L_OK: return "OK";
        case P4L_NO_IMAGE: return "NO_IMAGE";
        case P4L_NO_CATALOG: return "NO_CATALOG";
        case P4L_BAD_CATALOG: return "BAD_CATALOG";
        case P4L_NO_ENTRY: return "NO_ENTRY";
        case P4L_MISSING_IMAGE: return "MISSING_IMAGE";
        case P4L_BAD_SIZE: return "BAD_SIZE";
        case P4L_BAD_CRC: return "BAD_CRC";
        default: return "UNKNOWN";
    }
}

static const unsigned char *find_rec(int entry_id) {
    if (g_catalog_state != 1 || entry_id <= 0) return 0;
    int lo = 0, hi = g_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        uint32_t v = rd32(rec_at(mid));
        if ((uint32_t)entry_id == v) return rec_at(mid);
        if ((uint32_t)entry_id < v) hi = mid - 1; else lo = mid + 1;
    }
    return 0;
}

int p4l_entry_state(int entry_id) {
    if (g_catalog_state == 0) return P4L_NO_CATALOG;
    if (g_catalog_state != 1) return P4L_BAD_CATALOG;
    return find_rec(entry_id) ? P4L_OK : P4L_NO_ENTRY;
}
int p4l_has_image(int entry_id) {
    const unsigned char *r = find_rec(entry_id);
    return r && (rd16(r + 10) & 1u) ? 1 : 0;
}
int p4l_gallery_count(int entry_id) {
    const unsigned char *r = find_rec(entry_id);
    return r ? (int)rd16(r + 64) : 0;
}
const char *p4l_title(int entry_id) {
    const unsigned char *r = find_rec(entry_id);
    return r ? (const char *)(g_catalog + rd32(r + 4)) : "";
}
const char *p4l_text(int entry_id) {
    const unsigned char *r = find_rec(entry_id);
    return r ? (const char *)(g_catalog + rd32(r + 12)) : "";
}
int p4l_load_image_n(int entry_id, int index, P4lImageView *out) {
    if (g_catalog_state == 0) return P4L_NO_CATALOG;
    if (g_catalog_state != 1) return P4L_BAD_CATALOG;
    const unsigned char *r = find_rec(entry_id);
    if (!r) return P4L_NO_ENTRY;
    if (!(rd16(r + 10) & 1u)) return P4L_NO_IMAGE;
    if (index < 0 || index >= (int)rd16(r + 64)) return P4L_NO_IMAGE;
    if (!g_host || !g_host->read_romfs) return P4L_BAD_CATALOG;
    char path[128];
    if (index == 0)
        snprintf(path, sizeof(path), "%s%d%s", P4L_IMAGE_PREFIX, entry_id, P4L_IMAGE_SUFFIX);
    else
        snprintf(path, sizeof(path), "%s%d_%d%s", P4L_IMAGE_PREFIX, entry_id, index, P4L_IMAGE_SUFFIX);
    uint32_t bytes = rd32(r + 24), want_crc = rd32(r + 28);
    size_t need = g_host->read_romfs(g_host->userdata, path, 0, 0, 0);
    if (need == 0) return P4L_MISSING_IMAGE;
    if (need != bytes || bytes != (uint32_t)P4L_MAX_IMAGE_BYTES) return P4L_BAD_SIZE;
    if (g_host->read_romfs(g_host->userdata, path, 0, g_image, need) != need) return P4L_BAD_SIZE;
    /* The first image is CRC-protected by the catalog record; gallery frames are
     * size-checked only (their SHA-256 is recorded in the manifest, not the binary). */
    if (index == 0 && crc32_bytes(g_image, bytes) != want_crc) return P4L_BAD_CRC;
    if (out) {
        memset(out, 0, sizeof(*out));
        out->rgba = g_image;
        out->w = rd16(r + 20);
        out->h = rd16(r + 22);
        out->entry_id = entry_id;
    }
    return P4L_OK;
}
int p4l_load_image(int entry_id, P4lImageView *out) {
    return p4l_load_image_n(entry_id, 0, out);
}
