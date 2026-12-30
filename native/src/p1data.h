/*
 * XC2 Duo P1 - header-only read model for the generated shared data.
 *
 * Pure C99, no libc beyond freestanding stdint/stddef, no malloc, no globals
 * except const tables.  Declare ONE static P1Store and pass it to every call:
 *
 *     static P1Store g_p1;
 *     p1_init(&g_p1, host);                  // no file read
 *     p1_set_host(&g_p1, host);              // refresh if host pointer is per-callback
 *     P1Entry e;  p1_entry_at(&g_p1, i, &e);
 *     if (p1_detail_load(&g_p1, i) == P1_OK) { ... tabs / blocks / nodes ... }
 *
 * All reads go through host->read_romfs("file:data/...", offset, out, size).
 * Memory use is bounded by the compile-time buffers embedded in P1Store
 * (default index 2 MiB + maps 512 KiB + one detail record 1 MiB).
 *
 * The binary layouts are produced by plugins-p1/tools/p1data_build.py and
 * documented in plugins-p1/DATA.md.  Little-endian; UTF-8 strings always have
 * a NUL right after their length so they can also be printed as %s.
 */
#ifndef XC2_P1_DATA_H
#define XC2_P1_DATA_H

#include <stdint.h>
#include <stddef.h>
#include "dsmod_module_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P1_FORMAT_VERSION 1u
#define P1_DATA_VERSION_U32 0x00010000u
#define P1_DATA_VERSION_TEXT "1.0.0"

#ifndef P1_INDEX_BUF_BYTES
#define P1_INDEX_BUF_BYTES (2u * 1024u * 1024u)
#endif
#ifndef P1_MAPS_BUF_BYTES
#define P1_MAPS_BUF_BYTES (512u * 1024u)
#endif
#ifndef P1_DETAIL_BUF_BYTES
#define P1_DETAIL_BUF_BYTES (1024u * 1024u)
#endif

#define P1_PATH_INDEX "file:data/p1index.bin"
#define P1_PATH_MAPS  "file:data/p1maps.bin"
#define P1_PATH_DETAIL_PREFIX "file:data/p1detail-"
#define P1_PATH_DETAIL_SUFFIX ".bin"

/* ---- status codes (negative) ------------------------------------------------------------ */
enum {
    P1_OK = 0,
    P1_ERR_ARG = -1,
    P1_ERR_NOT_READY = -2,
    P1_ERR_IO = -3,
    P1_ERR_TOO_LARGE = -4,
    P1_ERR_TOO_SMALL = -5,
    P1_ERR_FORMAT = -6,
    P1_ERR_CRC = -7,
    P1_ERR_NOT_FOUND = -8,
    P1_ERR_STATE = -9
};

/* ---- enumerations ------------------------------------------------------------------------ */
enum { P1_ED_BASE = 0, P1_ED_TORNA = 1, P1_ED_COUNT = 2, P1_ED_ALL = 255 };
enum { P1_KIND_RECORD = 0, P1_KIND_BLADE = 1, P1_KIND_ALIAS = 2 };
enum { P1_TYPE_RECORD = 0, P1_TYPE_ITEM = 1, P1_TYPE_COLLECT = 2, P1_TYPE_QUEST = 3 };
enum { P1_TAB_CONTENT = 0, P1_TAB_MAPS = 1, P1_TAB_MATERIALS = 2, P1_TAB_GALLERY = 3,
       P1_TAB_FALLBACK = 4 };
#define P1_BLK_FOLD 1u
#define P1_BLK_SPOILER 2u
#define P1_BLK_WIDE 4u
enum { P1_NODE_PARA = 1, P1_NODE_TABLE = 2, P1_NODE_LIST = 3 };
enum { P1_SORT_SOURCE = 0, P1_SORT_PINYIN = 1 };
#define P1_MATCH_NAME   1u
#define P1_MATCH_PINYIN 2u
#define P1_MATCH_ID     4u
#define P1_MATCH_ALIAS  8u
#define P1_MATCH_AREA   16u
#define P1_MATCH_GROUP  32u
#define P1_MATCH_SUB    64u
#define P1_MATCH_ALL    127u
#define P1_QUERY_MAX 96

#define P1_MAPCAT_ENEMY   1u
#define P1_MAPCAT_NPC     2u
#define P1_MAPCAT_COLLECT 4u
#define P1_MAPCAT_TREASURE 8u
#define P1_MAPCAT_SALVAGE 16u

/* ---- on-disk header offsets (mirrored by tools/p1data_build.py) ---------------------------- */
/* p1index.bin header, 96 bytes */
#define P1_IX_HDR_SIZE 96u
#define P1_IX_ENTRY_STRIDE 68u
#define P1_IX_HDR_DATA_VERSION 8u
#define P1_IX_HDR_ENTRY_COUNT 12u
#define P1_IX_HDR_ENTRY_OFF 16u
#define P1_IX_HDR_ENTRY_STRIDE 20u
#define P1_IX_HDR_GROUP_COUNT 24u
#define P1_IX_HDR_GROUP_OFF 28u
#define P1_IX_HDR_AREA_COUNT 32u
#define P1_IX_HDR_AREA_OFF 36u
#define P1_IX_HDR_EDITION_COUNT 40u
#define P1_IX_HDR_EDITION_OFF 44u
#define P1_IX_HDR_ID_ORDER_OFF 48u
#define P1_IX_HDR_PY_ORDER_OFF 52u
#define P1_IX_HDR_STR_OFF 56u
#define P1_IX_HDR_STR_LEN 60u
#define P1_IX_HDR_TOTAL_LEN 64u
#define P1_IX_HDR_SHARD_COUNT 68u
#define P1_IX_HDR_DETAIL_MAX 72u
#define P1_IX_HDR_DATA_DATE 76u

/* p1maps.bin header, 96 bytes */
#define P1_MAP_HDR_SIZE 96u
#define P1_MAP_HDR_MAP_COUNT 8u
#define P1_MAP_HDR_REGION_COUNT 12u
#define P1_MAP_HDR_POINT_COUNT 16u
#define P1_MAP_HDR_POINT_ENTRY_COUNT 20u
#define P1_MAP_HDR_MAPPED_ENTRIES 24u
#define P1_MAP_HDR_ENTRY_COUNT 28u
#define P1_MAP_HDR_MAP_OFF 32u
#define P1_MAP_HDR_REGION_OFF 36u
#define P1_MAP_HDR_POINT_OFF 40u
#define P1_MAP_HDR_POINT_ENTRY_OFF 44u
#define P1_MAP_HDR_EP_FIRST_OFF 48u
#define P1_MAP_HDR_EP_REFS_OFF 52u
#define P1_MAP_HDR_STR_OFF 56u
#define P1_MAP_HDR_STR_LEN 60u
#define P1_MAP_HDR_TOTAL_LEN 64u
#define P1_MAP_HDR_DATA_VERSION 68u
#define P1_MAP_HDR_EP_REF_COUNT 72u
#define P1_MAP_REGION_SIZE 12u
#define P1_MAP_REC_SIZE 64u
#define P1_POINT_SIZE 20u

/* p1detail-NNN.bin: 16-byte shard header, then self-contained records */
#define P1_SHARD_HDR_SIZE 16u
#define P1_DETAIL_HDR_SIZE 128u
#define P1_DETAIL_TAB_SIZE 16u
#define P1_DETAIL_BLOCK_SIZE 16u
#define P1_DETAIL_NODE_SIZE 16u
#define P1_DETAIL_TABLE_SIZE 16u
#define P1_DETAIL_ROW_SIZE 8u
#define P1_DETAIL_CELL_SIZE 8u
#define P1_DETAIL_LIST_SIZE 8u
#define P1_DETAIL_ITEM_SIZE 8u

/* detail header field offsets (record-relative) */
#define P1_DH_TAB_COUNT 6u
#define P1_DH_BLOCK_COUNT 8u
#define P1_DH_NODE_COUNT 12u
#define P1_DH_TABLE_COUNT 16u
#define P1_DH_ROW_COUNT 20u
#define P1_DH_CELL_COUNT 24u
#define P1_DH_LIST_COUNT 28u
#define P1_DH_ITEM_COUNT 32u
#define P1_DH_TOTAL_LEN 36u
#define P1_DH_TAB_OFF 40u
#define P1_DH_BLOCK_OFF 44u
#define P1_DH_NODE_OFF 48u
#define P1_DH_TABLE_OFF 52u
#define P1_DH_ROW_OFF 56u
#define P1_DH_CELL_OFF 60u
#define P1_DH_LIST_OFF 64u
#define P1_DH_ITEM_OFF 68u
#define P1_DH_RAW_OFF 72u
#define P1_DH_RAW_LEN 76u
#define P1_DH_ISSUE_OFF 80u
#define P1_DH_ISSUE_LEN 84u
#define P1_DH_SOURCE_OFF 88u
#define P1_DH_SOURCE_LEN 92u
#define P1_DH_STR_OFF 96u
#define P1_DH_STR_LEN 100u
#define P1_DH_CRC32 104u
#define P1_DH_FLAGS 108u

/* entry record field offsets (record-relative) */
#define P1_IE_ID 0u
#define P1_IE_NAME_OFF 4u
#define P1_IE_NAME_LEN 8u
#define P1_IE_FLAGS 10u
#define P1_IE_ALIAS_OFF 12u
#define P1_IE_ALIAS_LEN 16u
#define P1_IE_GROUP 18u
#define P1_IE_PY_OFF 20u
#define P1_IE_PY_LEN 24u
#define P1_IE_AREA 26u
#define P1_IE_SUB_OFF 28u
#define P1_IE_SUB_LEN 32u
#define P1_IE_INITIAL_TAB 34u
#define P1_IE_EXTRAS_OFF 36u
#define P1_IE_EXTRAS_LEN 40u
#define P1_IE_DETAIL_SHARD 44u
#define P1_IE_DETAIL_OFF 48u
#define P1_IE_DETAIL_LEN 52u
#define P1_IE_DETAIL_CRC 56u
#define P1_IE_OWNER_INDEX 60u

/* ---- public value types ----------------------------------------------------------------- */
typedef struct P1Str {
    const char *p;   /* NUL-terminated UTF-8 (also valid when n == 0); NULL only when invalid */
    uint32_t n;      /* byte length excluding the NUL */
} P1Str;

typedef struct P1Entry {
    uint32_t id;            /* stable source id, e.g. 3226 */
    P1Str name;
    P1Str alias;
    P1Str sub;
    P1Str pinyin;           /* lower-case, "<full pinyin> <initials>", e.g. "zhuomicang zmc" */
    P1Str extras;           /* raw JSON object for the source index's extra fields; may be empty */
    uint8_t group;          /* 0..14 */
    uint8_t area;           /* 0..21 (0 = empty/unlabelled) */
    uint8_t edition;        /* P1_ED_BASE / P1_ED_TORNA */
    uint8_t kind;           /* P1_KIND_RECORD / P1_KIND_BLADE / P1_KIND_ALIAS */
    uint8_t type;           /* original index.js "type": P1_TYPE_* */
    uint8_t has_spoiler;    /* 1 if any block in the detail is a spoiler block */
    uint16_t initial_tab;   /* alias: tab index to select in the owner entry; else 0 */
    uint32_t owner_index;   /* alias: catalog index of owner; else 0xFFFFFFFF */
    uint32_t detail_len;    /* bytes of this entry's detail record */
    uint32_t detail_crc32;  /* CRC32 of that record */
} P1Entry;

typedef struct P1TabView {
    P1Str title;
    uint16_t block_count;
    uint8_t kind;
    uint8_t reserved;
} P1TabView;

typedef struct P1BlockView {
    P1Str title;
    uint16_t flags;
    uint16_t node_count;
} P1BlockView;

typedef struct P1NodeView {
    P1Str text;       /* P1_NODE_PARA: paragraph text ('\n' = original <br>) */
    P1Str caption;    /* P1_NODE_TABLE: optional caption (usually empty) */
    uint16_t count;   /* TABLE: row count; LIST: item count; PARA: 0 */
    uint8_t kind;     /* P1_NODE_PARA / P1_NODE_TABLE / P1_NODE_LIST */
    uint8_t ordered;  /* LIST: 1 when the source was <ol> */
} P1NodeView;

typedef struct P1RowView {
    uint16_t cell_count;
    uint8_t header;   /* 1 when the row is a header row (th / thead) */
    uint8_t reserved;
} P1RowView;

typedef struct P1Store P1Store; /* defined below */

typedef struct P1Query {
    P1Store *store;
    int32_t pos;
    int32_t group;    /* -1 = any, else 0..14 */
    int32_t area;     /* -1 = any, else 0..21 */
    uint8_t edition;  /* P1_ED_ALL or 0 / 1 */
    uint8_t sort;     /* P1_SORT_SOURCE / P1_SORT_PINYIN */
    uint8_t match;    /* P1_MATCH_* bit mask */
    uint8_t reserved;
    char text[P1_QUERY_MAX];
    uint16_t text_len;
    uint16_t reserved2;
} P1Query;

typedef struct P1MapView {
    P1Str id;
    P1Str label;
    P1Str title;
    P1Str area;
    uint16_t region;      /* 0..15 */
    uint16_t point_count; /* number of point records on this map */
    uint16_t width;       /* source packed image width in px (point coordinates use this space) */
    uint16_t height;
    uint8_t edition;      /* 0 base, 1 torna */
    uint8_t reserved;
    float lowerX, upperX, lowerZ, upperZ; /* offline source bounds; NOT a player position */
} P1MapView;

typedef struct P1PointView {
    float x, y;            /* pixel coordinates in the map's width x height space */
    uint16_t entry_count;  /* distinct entries at this point (>= 1) */
    uint8_t category_mask; /* P1_MAPCAT_* bits (bit order: ENEMY, NPC, COLLECT, TREASURE, SALVAGE) */
    uint8_t reserved;
} P1PointView;

#define P1_EMPTY_ENTRY_INDEX 0xFFFFFFFFu

/* ---- the store (static buffers; declare it static/global, not on a small stack) ---------- */
struct P1Store {
    const EdenDsmodHostApi *host;
    int ready;
    int index_state;     /* 1 when index_buf holds the validated index */
    int maps_state;      /* 1 when maps_buf holds the validated map catalog */
    int detail_entry;    /* catalog index currently in detail_buf, or -1 */
    int last_error;      /* last P1_ERR_* / P1_OK */
    uint32_t index_len;
    uint32_t maps_len;
    uint32_t detail_len;
    uint32_t reads;      /* diagnostic: read_romfs calls since init */
    uint32_t bytes_read; /* diagnostic: bytes received since init */
    unsigned char index_buf[P1_INDEX_BUF_BYTES];
    unsigned char maps_buf[P1_MAPS_BUF_BYTES];
    unsigned char detail_buf[P1_DETAIL_BUF_BYTES];
};

/* ==========================================================================================
 * internal helpers (all static inline; names prefixed p1__)
 * ========================================================================================== */
static inline uint16_t p1__rd16(const unsigned char *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static inline uint32_t p1__rd32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void p1__wr32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
    p[2] = (unsigned char)((v >> 16) & 0xFFu);
    p[3] = (unsigned char)((v >> 24) & 0xFFu);
}
static inline float p1__rdf32(const unsigned char *p) {
    union { uint32_t u; float f; } x;
    x.u = p1__rd32(p);
    return x.f;
}
static inline P1Str p1__emptystr(void) {
    P1Str s;
    s.p = 0;
    s.n = 0;
    return s;
}
static inline P1Str p1__str(const unsigned char *buf, uint32_t total, uint32_t off, uint32_t n) {
    P1Str s;
    if (!buf || off > total || n > total - off) return p1__emptystr();
    s.p = (const char *)(buf + off);
    s.n = n;
    return s;
}

static const uint32_t p1__crc_table[16] = {
    0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
    0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
    0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
    0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
};
static inline uint32_t p1__crc32(const unsigned char *p, uint32_t n) {
    uint32_t c = 0xFFFFFFFFu;
    uint32_t i;
    for (i = 0; i < n; ++i) {
        c ^= (uint32_t)p[i];
        c = (c >> 4) ^ p1__crc_table[c & 15u];
        c = (c >> 4) ^ p1__crc_table[c & 15u];
    }
    return c ^ 0xFFFFFFFFu;
}

static inline int p1__detail_ok(const P1Store *st) {
    return st && st->detail_entry >= 0 && st->detail_len >= P1_DETAIL_HDR_SIZE;
}
static inline const unsigned char *p1__detail(const P1Store *st) {
    if (!p1__detail_ok(st)) return 0;
    if (p1__rd32(st->detail_buf) != 0x31445450u) return 0; /* 'PTD1' */
    return st->detail_buf;
}

/* ==========================================================================================
 * lifecycle
 * ========================================================================================== */
static inline int p1_init(P1Store *st, const EdenDsmodHostApi *host) {
    if (!st) return P1_ERR_ARG;
    st->host = host;
    st->ready = (host && host->read_romfs) ? 1 : 0;
    st->index_state = 0;
    st->maps_state = 0;
    st->detail_entry = -1;
    st->last_error = P1_OK;
    st->index_len = 0;
    st->maps_len = 0;
    st->detail_len = 0;
    st->reads = 0;
    st->bytes_read = 0;
    if (!st->ready) {
        st->last_error = P1_ERR_NOT_READY;
        return P1_ERR_NOT_READY;
    }
    return P1_OK;
}

static inline void p1_set_host(P1Store *st, const EdenDsmodHostApi *host) {
    if (!st) return;
    if (host) {
        st->host = host;
        st->ready = host->read_romfs ? 1 : st->ready;
    }
}

static inline int p1_last_error(const P1Store *st) {
    return st ? st->last_error : P1_ERR_ARG;
}

/* read a whole file into buf (size query first, then one read) */
static inline int p1__read_whole(P1Store *st, const char *path, unsigned char *buf,
                                 uint32_t cap, uint32_t *out_len) {
    size_t need, got;
    if (!st || !st->host || !st->host->read_romfs) return P1_ERR_NOT_READY;
    need = st->host->read_romfs(st->host->userdata, path, 0, NULL, 0);
    st->reads++;
    if (need == 0) return P1_ERR_IO;
    if (need > (size_t)cap) return P1_ERR_TOO_LARGE;
    got = st->host->read_romfs(st->host->userdata, path, 0, buf, need);
    st->reads++;
    if (got != need) return P1_ERR_IO;
    st->bytes_read += (uint32_t)need;
    *out_len = (uint32_t)need;
    return P1_OK;
}

/* ==========================================================================================
 * index loading / validation
 * ========================================================================================== */
static inline int p1_load_index(P1Store *st) {
    uint32_t len = 0, n, i, stride, eoff, goff, aoff, count;
    int rc;
    if (!st) return P1_ERR_ARG;
    if (st->index_state == 1) return P1_OK;
    if (!st->ready) {
        st->last_error = P1_ERR_NOT_READY;
        return P1_ERR_NOT_READY;
    }
    rc = p1__read_whole(st, P1_PATH_INDEX, st->index_buf, P1_INDEX_BUF_BYTES, &len);
    if (rc != P1_OK) {
        st->last_error = rc;
        return rc;
    }
    if (len < P1_IX_HDR_SIZE || p1__rd32(st->index_buf) != 0x31495850u /* PXI1 */ ||
        p1__rd16(st->index_buf + 4) != P1_FORMAT_VERSION ||
        p1__rd16(st->index_buf + 6) != P1_IX_HDR_SIZE ||
        p1__rd32(st->index_buf + P1_IX_HDR_TOTAL_LEN) != len) {
        st->last_error = P1_ERR_FORMAT;
        return P1_ERR_FORMAT;
    }
    n = p1__rd32(st->index_buf + P1_IX_HDR_ENTRY_COUNT);
    stride = p1__rd32(st->index_buf + P1_IX_HDR_ENTRY_STRIDE);
    eoff = p1__rd32(st->index_buf + P1_IX_HDR_ENTRY_OFF);
    if (n == 0 || n > 65535u || stride != P1_IX_ENTRY_STRIDE ||
        eoff < P1_IX_HDR_SIZE || eoff > len || n > (len - eoff) / stride) {
        st->last_error = P1_ERR_FORMAT;
        return P1_ERR_FORMAT;
    }
    goff = p1__rd32(st->index_buf + P1_IX_HDR_GROUP_OFF);
    count = p1__rd32(st->index_buf + P1_IX_HDR_GROUP_COUNT);
    if (count == 0 || count > 255u || goff > len || count > (len - goff) / 16u) {
        st->last_error = P1_ERR_FORMAT;
        return P1_ERR_FORMAT;
    }
    aoff = p1__rd32(st->index_buf + P1_IX_HDR_AREA_OFF);
    count = p1__rd32(st->index_buf + P1_IX_HDR_AREA_COUNT);
    if (count == 0 || count > 255u || aoff > len || count > (len - aoff) / 16u) {
        st->last_error = P1_ERR_FORMAT;
        return P1_ERR_FORMAT;
    }
    if (p1__rd32(st->index_buf + P1_IX_HDR_EDITION_OFF) > len ||
        p1__rd32(st->index_buf + P1_IX_HDR_ID_ORDER_OFF) + n * 2u > len ||
        p1__rd32(st->index_buf + P1_IX_HDR_PY_ORDER_OFF) + n * 2u > len ||
        p1__rd32(st->index_buf + P1_IX_HDR_SHARD_COUNT) > 999u) {
        st->last_error = P1_ERR_FORMAT;
        return P1_ERR_FORMAT;
    }
    /* validate strings + references of every entry once */
    {
        uint32_t group_count = p1__rd32(st->index_buf + P1_IX_HDR_GROUP_COUNT);
        uint32_t area_count = p1__rd32(st->index_buf + P1_IX_HDR_AREA_COUNT);
        uint32_t shard_count = p1__rd32(st->index_buf + P1_IX_HDR_SHARD_COUNT);
        for (i = 0; i < n; ++i) {
            const unsigned char *e = st->index_buf + eoff + i * stride;
            uint32_t o, l;
            o = p1__rd32(e + P1_IE_NAME_OFF); l = p1__rd16(e + P1_IE_NAME_LEN);
            if (o > len || l > len - o) goto bad;
            o = p1__rd32(e + P1_IE_ALIAS_OFF); l = p1__rd16(e + P1_IE_ALIAS_LEN);
            if (o > len || l > len - o) goto bad;
            o = p1__rd32(e + P1_IE_PY_OFF); l = p1__rd16(e + P1_IE_PY_LEN);
            if (o > len || l > len - o) goto bad;
            o = p1__rd32(e + P1_IE_SUB_OFF); l = p1__rd16(e + P1_IE_SUB_LEN);
            if (o > len || l > len - o) goto bad;
            o = p1__rd32(e + P1_IE_EXTRAS_OFF); l = p1__rd16(e + P1_IE_EXTRAS_LEN);
            if (o > len || l > len - o) goto bad;
            if (p1__rd16(e + P1_IE_GROUP) >= group_count) goto bad;
            if (p1__rd16(e + P1_IE_AREA) >= area_count) goto bad;
            if (p1__rd32(e + P1_IE_DETAIL_SHARD) >= shard_count) goto bad;
            if (p1__rd32(e + P1_IE_DETAIL_LEN) > P1_DETAIL_BUF_BYTES ||
                p1__rd32(e + P1_IE_DETAIL_LEN) < P1_DETAIL_HDR_SIZE) goto bad;
            if (p1__rd32(e + P1_IE_OWNER_INDEX) != P1_EMPTY_ENTRY_INDEX &&
                p1__rd32(e + P1_IE_OWNER_INDEX) >= n) goto bad;
        }
    }
    st->index_len = len;
    st->index_state = 1;
    st->last_error = P1_OK;
    return P1_OK;
bad:
    st->last_error = P1_ERR_FORMAT;
    return P1_ERR_FORMAT;
}

static inline int p1__ensure_index(P1Store *st) {
    if (!st) return P1_ERR_ARG;
    if (st->index_state == 1) return P1_OK;
    return p1_load_index(st);
}

/* ==========================================================================================
 * catalog access
 * ========================================================================================== */
static inline int p1_entry_count(P1Store *st) {
    if (p1__ensure_index(st) != P1_OK) return 0;
    return (int)p1__rd32(st->index_buf + P1_IX_HDR_ENTRY_COUNT);
}

static inline int p1_entry_at(P1Store *st, int entry_index, P1Entry *out) {
    const unsigned char *e, *buf;
    uint32_t n, stride, eoff, len;
    uint16_t flags;
    if (!st || !out) return 0;
    if (p1__ensure_index(st) != P1_OK) return 0;
    buf = st->index_buf;
    len = st->index_len;
    n = p1__rd32(buf + P1_IX_HDR_ENTRY_COUNT);
    if (entry_index < 0 || (uint32_t)entry_index >= n) return 0;
    stride = p1__rd32(buf + P1_IX_HDR_ENTRY_STRIDE);
    eoff = p1__rd32(buf + P1_IX_HDR_ENTRY_OFF);
    e = buf + eoff + (uint32_t)entry_index * stride;
    flags = p1__rd16(e + P1_IE_FLAGS);
    out->id = p1__rd32(e + P1_IE_ID);
    out->name = p1__str(buf, len, p1__rd32(e + P1_IE_NAME_OFF), p1__rd16(e + P1_IE_NAME_LEN));
    out->alias = p1__str(buf, len, p1__rd32(e + P1_IE_ALIAS_OFF), p1__rd16(e + P1_IE_ALIAS_LEN));
    out->sub = p1__str(buf, len, p1__rd32(e + P1_IE_SUB_OFF), p1__rd16(e + P1_IE_SUB_LEN));
    out->pinyin = p1__str(buf, len, p1__rd32(e + P1_IE_PY_OFF), p1__rd16(e + P1_IE_PY_LEN));
    out->extras = p1__str(buf, len, p1__rd32(e + P1_IE_EXTRAS_OFF), p1__rd16(e + P1_IE_EXTRAS_LEN));
    out->group = (uint8_t)p1__rd16(e + P1_IE_GROUP);
    out->area = (uint8_t)p1__rd16(e + P1_IE_AREA);
    out->edition = (uint8_t)((flags >> 2) & 1u);
    out->kind = (uint8_t)(flags & 3u);
    out->type = (uint8_t)((flags >> 5) & 3u);
    out->has_spoiler = (uint8_t)((flags >> 3) & 1u);
    out->initial_tab = p1__rd16(e + P1_IE_INITIAL_TAB);
    out->owner_index = p1__rd32(e + P1_IE_OWNER_INDEX);
    out->detail_len = p1__rd32(e + P1_IE_DETAIL_LEN);
    out->detail_crc32 = p1__rd32(e + P1_IE_DETAIL_CRC);
    return 1;
}

static inline int p1_entry_index_by_id(P1Store *st, uint32_t id) {
    const unsigned char *buf;
    uint32_t n, eoff, stride, order_off;
    uint32_t lo = 0, hi;
    if (p1__ensure_index(st) != P1_OK) return -1;
    buf = st->index_buf;
    n = p1__rd32(buf + P1_IX_HDR_ENTRY_COUNT);
    eoff = p1__rd32(buf + P1_IX_HDR_ENTRY_OFF);
    stride = p1__rd32(buf + P1_IX_HDR_ENTRY_STRIDE);
    order_off = p1__rd32(buf + P1_IX_HDR_ID_ORDER_OFF);
    hi = n;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        uint32_t idx = p1__rd16(buf + order_off + mid * 2u);
        uint32_t mid_id = p1__rd32(buf + eoff + idx * stride + P1_IE_ID);
        if (mid_id == id) return (int)idx;
        if (mid_id < id) lo = mid + 1u;
        else hi = mid;
    }
    return -1;
}

static inline int p1_group_count(P1Store *st) {
    if (p1__ensure_index(st) != P1_OK) return 0;
    return (int)p1__rd32(st->index_buf + P1_IX_HDR_GROUP_COUNT);
}
static inline P1Str p1_group_name(P1Store *st, int group) {
    const unsigned char *buf, *rec;
    uint32_t off, n;
    if (p1__ensure_index(st) != P1_OK) return p1__emptystr();
    buf = st->index_buf;
    n = p1__rd32(buf + P1_IX_HDR_GROUP_COUNT);
    if (group < 0 || (uint32_t)group >= n) return p1__emptystr();
    rec = buf + p1__rd32(buf + P1_IX_HDR_GROUP_OFF) + (uint32_t)group * 16u;
    off = p1__rd32(rec);
    return p1__str(buf, st->index_len, off, p1__rd16(rec + 4));
}
static inline int p1_group_entry_count(P1Store *st, int group) {
    const unsigned char *buf, *rec;
    uint32_t n;
    if (p1__ensure_index(st) != P1_OK) return 0;
    buf = st->index_buf;
    n = p1__rd32(buf + P1_IX_HDR_GROUP_COUNT);
    if (group < 0 || (uint32_t)group >= n) return 0;
    rec = buf + p1__rd32(buf + P1_IX_HDR_GROUP_OFF) + (uint32_t)group * 16u;
    return (int)p1__rd16(rec + 6);
}
static inline int p1_area_count(P1Store *st) {
    if (p1__ensure_index(st) != P1_OK) return 0;
    return (int)p1__rd32(st->index_buf + P1_IX_HDR_AREA_COUNT);
}
static inline P1Str p1_area_name(P1Store *st, int area) {
    const unsigned char *buf, *rec;
    uint32_t n;
    if (p1__ensure_index(st) != P1_OK) return p1__emptystr();
    buf = st->index_buf;
    n = p1__rd32(buf + P1_IX_HDR_AREA_COUNT);
    if (area < 0 || (uint32_t)area >= n) return p1__emptystr();
    rec = buf + p1__rd32(buf + P1_IX_HDR_AREA_OFF) + (uint32_t)area * 16u;
    return p1__str(buf, st->index_len, p1__rd32(rec), p1__rd16(rec + 4));
}
static inline int p1_area_entry_count(P1Store *st, int area) {
    const unsigned char *buf, *rec;
    uint32_t n;
    if (p1__ensure_index(st) != P1_OK) return 0;
    buf = st->index_buf;
    n = p1__rd32(buf + P1_IX_HDR_AREA_COUNT);
    if (area < 0 || (uint32_t)area >= n) return 0;
    rec = buf + p1__rd32(buf + P1_IX_HDR_AREA_OFF) + (uint32_t)area * 16u;
    return (int)p1__rd16(rec + 6);
}
static inline int p1_edition_count(P1Store *st) {
    if (p1__ensure_index(st) != P1_OK) return 0;
    return (int)p1__rd32(st->index_buf + P1_IX_HDR_EDITION_COUNT);
}
static inline P1Str p1_edition_id(P1Store *st, int edition) {
    const unsigned char *buf, *rec;
    uint32_t n;
    if (p1__ensure_index(st) != P1_OK) return p1__emptystr();
    buf = st->index_buf;
    n = p1__rd32(buf + P1_IX_HDR_EDITION_COUNT);
    if (edition < 0 || (uint32_t)edition >= n) return p1__emptystr();
    rec = buf + p1__rd32(buf + P1_IX_HDR_EDITION_OFF) + (uint32_t)edition * 24u;
    return p1__str(buf, st->index_len, p1__rd32(rec), p1__rd16(rec + 4));
}
static inline P1Str p1_edition_name(P1Store *st, int edition) {
    const unsigned char *buf, *rec;
    uint32_t n;
    if (p1__ensure_index(st) != P1_OK) return p1__emptystr();
    buf = st->index_buf;
    n = p1__rd32(buf + P1_IX_HDR_EDITION_COUNT);
    if (edition < 0 || (uint32_t)edition >= n) return p1__emptystr();
    rec = buf + p1__rd32(buf + P1_IX_HDR_EDITION_OFF) + (uint32_t)edition * 24u;
    return p1__str(buf, st->index_len, p1__rd32(rec + 8), p1__rd16(rec + 6));
}
static inline int p1_edition_entry_count(P1Store *st, int edition) {
    const unsigned char *buf, *rec;
    uint32_t n;
    if (p1__ensure_index(st) != P1_OK) return 0;
    buf = st->index_buf;
    n = p1__rd32(buf + P1_IX_HDR_EDITION_COUNT);
    if (edition < 0 || (uint32_t)edition >= n) return 0;
    rec = buf + p1__rd32(buf + P1_IX_HDR_EDITION_OFF) + (uint32_t)edition * 24u;
    return (int)p1__rd32(rec + 12);
}
static inline uint32_t p1_data_version(P1Store *st) {
    if (p1__ensure_index(st) != P1_OK) return 0;
    return p1__rd32(st->index_buf + P1_IX_HDR_DATA_VERSION);
}

/* ==========================================================================================
 * search
 * ========================================================================================== */
static inline int p1__ci_contains(const char *hay, uint32_t hlen, const char *needle, uint32_t nlen) {
    uint32_t i, j;
    if (nlen == 0) return 1;
    if (!hay || !needle || nlen > hlen) return 0;
    for (i = 0; i + nlen <= hlen; ++i) {
        for (j = 0; j < nlen; ++j) {
            unsigned char a = (unsigned char)hay[i + j];
            unsigned char b = (unsigned char)needle[j];
            if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + 32);
            if (a != b) break;
        }
        if (j == nlen) return 1;
    }
    return 0;
}
static inline int p1__fmt_u32(uint32_t v, char *out) {
    char tmp[10];
    int n = 0, k = 0;
    if (v == 0) { out[0] = '0'; out[1] = 0; return 1; }
    while (v) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    while (n) out[k++] = tmp[--n];
    out[k] = 0;
    return k;
}
static inline int p1__entry_matches(P1Store *st, const P1Entry *e, const P1Query *q) {
    const char *t = q->text;
    uint32_t tl = q->text_len;
    uint8_t m = q->match;
    if (q->edition != P1_ED_ALL && e->edition != q->edition) return 0;
    if (q->group >= 0 && (int)e->group != q->group) return 0;
    if (q->area >= 0 && (int)e->area != q->area) return 0;
    if (tl == 0) return 1;
    if ((m & P1_MATCH_NAME) && p1__ci_contains(e->name.p, e->name.n, t, tl)) return 1;
    if ((m & P1_MATCH_PINYIN) && p1__ci_contains(e->pinyin.p, e->pinyin.n, t, tl)) return 1;
    if ((m & P1_MATCH_ID)) {
        char db[16];
        int dl = p1__fmt_u32(e->id, db);
        if (p1__ci_contains(db, (uint32_t)dl, t, tl)) return 1;
    }
    if ((m & P1_MATCH_ALIAS) && p1__ci_contains(e->alias.p, e->alias.n, t, tl)) return 1;
    if ((m & P1_MATCH_SUB) && p1__ci_contains(e->sub.p, e->sub.n, t, tl)) return 1;
    if (m & (P1_MATCH_AREA | P1_MATCH_GROUP)) {
        P1Str s;
        if (m & P1_MATCH_AREA) {
            s = p1_area_name(st, (int)e->area);
            if (p1__ci_contains(s.p, s.n, t, tl)) return 1;
        }
        if (m & P1_MATCH_GROUP) {
            s = p1_group_name(st, (int)e->group);
            if (p1__ci_contains(s.p, s.n, t, tl)) return 1;
        }
    }
    return 0;
}

static inline void p1_query_init(P1Query *q, P1Store *st, int edition, int group, int area, int sort) {
    int i;
    if (!q) return;
    q->store = st;
    q->pos = 0;
    q->group = group;
    q->area = area;
    q->edition = (uint8_t)edition;
    q->sort = (sort == P1_SORT_PINYIN) ? P1_SORT_PINYIN : P1_SORT_SOURCE;
    q->match = P1_MATCH_ALL;
    q->reserved = 0;
    q->text_len = 0;
    q->reserved2 = 0;
    for (i = 0; i < P1_QUERY_MAX; ++i) q->text[i] = 0;
}

static inline void p1_query_set_text(P1Query *q, const char *utf8) {
    uint32_t n = 0;
    const unsigned char *p = (const unsigned char *)utf8;
    if (!q) return;
    q->pos = 0;
    if (!p) {
        q->text[0] = 0;
        q->text_len = 0;
        return;
    }
    while (*p && n + 1u < (uint32_t)P1_QUERY_MAX) {
        unsigned int c = *p;
        uint32_t clen = 1;
        if (c >= 0x80u) {
            if ((c & 0xE0u) == 0xC0u) clen = 2;
            else if ((c & 0xF0u) == 0xE0u) clen = 3;
            else if ((c & 0xF8u) == 0xF0u) clen = 4;
            else clen = 1;
            if (clen > 1 && n + clen + 1u > (uint32_t)P1_QUERY_MAX) break;
            {
                uint32_t k;
                for (k = 1; k < clen; ++k)
                    if (p[k] == 0) { clen = k; break; }
                for (k = 0; k < clen; ++k) q->text[n++] = (char)p[k];
            }
            p += clen;
            continue;
        }
        if (c >= 'A' && c <= 'Z') c += 32u;
        q->text[n++] = (char)c;
        ++p;
    }
    q->text[n] = 0;
    q->text_len = (uint16_t)n;
}

static inline void p1_query_reset(P1Query *q) {
    if (q) q->pos = 0;
}

static inline int p1_query_next(P1Query *q) {
    P1Store *st;
    uint32_t n, order_off;
    if (!q || !q->store) return -1;
    st = q->store;
    if (p1__ensure_index(st) != P1_OK) return -1;
    n = p1__rd32(st->index_buf + P1_IX_HDR_ENTRY_COUNT);
    order_off = p1__rd32(st->index_buf + (q->sort == P1_SORT_PINYIN ?
                                           P1_IX_HDR_PY_ORDER_OFF : P1_IX_HDR_ID_ORDER_OFF));
    while (q->pos >= 0 && (uint32_t)q->pos < n) {
        uint32_t pos = (uint32_t)q->pos;
        uint32_t idx = p1__rd16(st->index_buf + order_off + pos * 2u);
        P1Entry e;
        q->pos = (int32_t)(pos + 1u);
        if (idx >= n) continue;
        if (!p1_entry_at(st, (int)idx, &e)) continue;
        if (p1__entry_matches(st, &e, q)) return (int)idx;
    }
    return -1;
}

static inline int p1_query_count(P1Query *q) {
    P1Query copy;
    int count = 0, r;
    if (!q) return 0;
    copy = *q;
    copy.pos = 0;
    while ((r = p1_query_next(&copy)) >= 0) ++count;
    return count;
}

/* ==========================================================================================
 * detail loading
 * ========================================================================================== */
static inline void p1__detail_path(char *out, uint32_t shard) {
    const char *pre = P1_PATH_DETAIL_PREFIX;
    const char *suf = P1_PATH_DETAIL_SUFFIX;
    int k = 0, j;
    while (pre[k]) { out[k] = pre[k]; ++k; }
    out[k++] = (char)('0' + (int)((shard / 100u) % 10u));
    out[k++] = (char)('0' + (int)((shard / 10u) % 10u));
    out[k++] = (char)('0' + (int)(shard % 10u));
    for (j = 0; suf[j]; ++j) out[k++] = suf[j];
    out[k] = 0;
}

static inline int p1_detail_load(P1Store *st, int entry_index) {
    const unsigned char *e;
    uint32_t n, eoff, stride, shard, off, len, want_crc, got_crc, saved_crc;
    unsigned char path[48];
    size_t got;
    if (!st) return P1_ERR_ARG;
    if (p1__ensure_index(st) != P1_OK) return p1_last_error(st);
    if (!st->ready || !st->host || !st->host->read_romfs) {
        st->last_error = P1_ERR_NOT_READY;
        return P1_ERR_NOT_READY;
    }
    n = p1__rd32(st->index_buf + P1_IX_HDR_ENTRY_COUNT);
    eoff = p1__rd32(st->index_buf + P1_IX_HDR_ENTRY_OFF);
    stride = p1__rd32(st->index_buf + P1_IX_HDR_ENTRY_STRIDE);
    if (entry_index < 0 || (uint32_t)entry_index >= n) {
        st->last_error = P1_ERR_ARG;
        return P1_ERR_ARG;
    }
    e = st->index_buf + eoff + (uint32_t)entry_index * stride;
    shard = p1__rd32(e + P1_IE_DETAIL_SHARD);
    off = p1__rd32(e + P1_IE_DETAIL_OFF);
    len = p1__rd32(e + P1_IE_DETAIL_LEN);
    want_crc = p1__rd32(e + P1_IE_DETAIL_CRC);
    if (len < P1_DETAIL_HDR_SIZE) {
        st->last_error = P1_ERR_FORMAT;
        return P1_ERR_FORMAT;
    }
    if (len > P1_DETAIL_BUF_BYTES) {
        st->last_error = P1_ERR_TOO_LARGE;
        return P1_ERR_TOO_LARGE;
    }
    p1__detail_path((char *)path, shard);
    got = st->host->read_romfs(st->host->userdata, (const char *)path, (uint64_t)off,
                               st->detail_buf, (size_t)len);
    st->reads++;
    if (got != (size_t)len) {
        st->detail_entry = -1;
        st->detail_len = 0;
        st->last_error = P1_ERR_IO;
        return P1_ERR_IO;
    }
    st->bytes_read += len;

    if (p1__rd32(st->detail_buf) != 0x31445450u /* PTD1 */ ||
        p1__rd16(st->detail_buf + 4) != P1_FORMAT_VERSION ||
        p1__rd32(st->detail_buf + P1_DH_TOTAL_LEN) != len ||
        p1__rd32(st->detail_buf + P1_DH_STR_OFF) > len ||
        p1__rd32(st->detail_buf + P1_DH_STR_LEN) > len - p1__rd32(st->detail_buf + P1_DH_STR_OFF)) {
        st->detail_entry = -1;
        st->detail_len = 0;
        st->last_error = P1_ERR_FORMAT;
        return P1_ERR_FORMAT;
    }
    /* array bounds */
    if (p1__rd32(st->detail_buf + P1_DH_TAB_OFF) > len ||
        (uint64_t)p1__rd16(st->detail_buf + P1_DH_TAB_COUNT) * P1_DETAIL_TAB_SIZE >
            (uint64_t)(len - p1__rd32(st->detail_buf + P1_DH_TAB_OFF)) ||
        p1__rd32(st->detail_buf + P1_DH_BLOCK_OFF) > len ||
        (uint64_t)p1__rd32(st->detail_buf + P1_DH_BLOCK_COUNT) * P1_DETAIL_BLOCK_SIZE >
            (uint64_t)(len - p1__rd32(st->detail_buf + P1_DH_BLOCK_OFF)) ||
        p1__rd32(st->detail_buf + P1_DH_NODE_OFF) > len ||
        (uint64_t)p1__rd32(st->detail_buf + P1_DH_NODE_COUNT) * P1_DETAIL_NODE_SIZE >
            (uint64_t)(len - p1__rd32(st->detail_buf + P1_DH_NODE_OFF)) ||
        p1__rd32(st->detail_buf + P1_DH_TABLE_OFF) > len ||
        (uint64_t)p1__rd32(st->detail_buf + P1_DH_TABLE_COUNT) * P1_DETAIL_TABLE_SIZE >
            (uint64_t)(len - p1__rd32(st->detail_buf + P1_DH_TABLE_OFF)) ||
        p1__rd32(st->detail_buf + P1_DH_ROW_OFF) > len ||
        (uint64_t)p1__rd32(st->detail_buf + P1_DH_ROW_COUNT) * P1_DETAIL_ROW_SIZE >
            (uint64_t)(len - p1__rd32(st->detail_buf + P1_DH_ROW_OFF)) ||
        p1__rd32(st->detail_buf + P1_DH_CELL_OFF) > len ||
        (uint64_t)p1__rd32(st->detail_buf + P1_DH_CELL_COUNT) * P1_DETAIL_CELL_SIZE >
            (uint64_t)(len - p1__rd32(st->detail_buf + P1_DH_CELL_OFF)) ||
        p1__rd32(st->detail_buf + P1_DH_LIST_OFF) > len ||
        (uint64_t)p1__rd32(st->detail_buf + P1_DH_LIST_COUNT) * P1_DETAIL_LIST_SIZE >
            (uint64_t)(len - p1__rd32(st->detail_buf + P1_DH_LIST_OFF)) ||
        p1__rd32(st->detail_buf + P1_DH_ITEM_OFF) > len ||
        (uint64_t)p1__rd32(st->detail_buf + P1_DH_ITEM_COUNT) * P1_DETAIL_ITEM_SIZE >
            (uint64_t)(len - p1__rd32(st->detail_buf + P1_DH_ITEM_OFF))) {
        st->detail_entry = -1;
        st->detail_len = 0;
        st->last_error = P1_ERR_FORMAT;
        return P1_ERR_FORMAT;
    }
    saved_crc = p1__rd32(st->detail_buf + P1_DH_CRC32);
    p1__wr32(st->detail_buf + P1_DH_CRC32, 0u);
    got_crc = p1__crc32(st->detail_buf, len);
    p1__wr32(st->detail_buf + P1_DH_CRC32, saved_crc);
    if (got_crc != saved_crc || got_crc != want_crc) {
        st->detail_entry = -1;
        st->detail_len = 0;
        st->last_error = P1_ERR_CRC;
        return P1_ERR_CRC;
    }
    st->detail_entry = entry_index;
    st->detail_len = len;
    st->last_error = P1_OK;
    return P1_OK;
}

static inline void p1_unload_detail(P1Store *st) {
    if (!st) return;
    st->detail_entry = -1;
    st->detail_len = 0;
}

static inline int p1_detail_loaded(const P1Store *st) {
    return st ? st->detail_entry : -1;
}

static inline P1Str p1_detail_raw(P1Store *st) {
    const unsigned char *b = p1__detail(st);
    if (!b) return p1__emptystr();
    return p1__str(b, st->detail_len, p1__rd32(b + P1_DH_RAW_OFF), p1__rd32(b + P1_DH_RAW_LEN));
}
static inline P1Str p1_detail_issue(P1Store *st) {
    const unsigned char *b = p1__detail(st);
    if (!b) return p1__emptystr();
    return p1__str(b, st->detail_len, p1__rd32(b + P1_DH_ISSUE_OFF), p1__rd32(b + P1_DH_ISSUE_LEN));
}
static inline P1Str p1_detail_source(P1Store *st) {
    const unsigned char *b = p1__detail(st);
    if (!b) return p1__emptystr();
    return p1__str(b, st->detail_len, p1__rd32(b + P1_DH_SOURCE_OFF), p1__rd32(b + P1_DH_SOURCE_LEN));
}

static inline int p1_tab_count(P1Store *st) {
    const unsigned char *b = p1__detail(st);
    return b ? (int)p1__rd16(b + P1_DH_TAB_COUNT) : 0;
}

static inline int p1_tab(P1Store *st, int tab, P1TabView *out) {
    const unsigned char *b = p1__detail(st);
    const unsigned char *rec;
    uint32_t n, off;
    if (!b || !out) return 0;
    n = p1__rd16(b + P1_DH_TAB_COUNT);
    if (tab < 0 || (uint32_t)tab >= n) return 0;
    off = p1__rd32(b + P1_DH_TAB_OFF);
    rec = b + off + (uint32_t)tab * P1_DETAIL_TAB_SIZE;
    out->title = p1__str(b, st->detail_len, p1__rd32(rec), p1__rd16(rec + 4));
    out->block_count = p1__rd16(rec + 6);
    out->kind = rec[12];
    out->reserved = 0;
    return 1;
}

static inline int p1_block(P1Store *st, int tab, int block, P1BlockView *out) {
    const unsigned char *b = p1__detail(st);
    const unsigned char *t, *rec;
    uint32_t n, bfirst, boff;
    if (!b || !out) return 0;
    n = p1__rd16(b + P1_DH_TAB_COUNT);
    if (tab < 0 || (uint32_t)tab >= n) return 0;
    t = b + p1__rd32(b + P1_DH_TAB_OFF) + (uint32_t)tab * P1_DETAIL_TAB_SIZE;
    if (block < 0 || (uint32_t)block >= p1__rd16(t + 6)) return 0;
    bfirst = p1__rd32(t + 8);
    if (bfirst > p1__rd32(b + P1_DH_BLOCK_COUNT) ||
        (uint32_t)block > p1__rd32(b + P1_DH_BLOCK_COUNT) - bfirst) return 0;
    boff = p1__rd32(b + P1_DH_BLOCK_OFF);
    rec = b + boff + (bfirst + (uint32_t)block) * P1_DETAIL_BLOCK_SIZE;
    out->title = p1__str(b, st->detail_len, p1__rd32(rec), p1__rd16(rec + 4));
    out->flags = p1__rd16(rec + 6);
    out->node_count = 0;
    {
        uint32_t nf = p1__rd32(rec + 8);
        uint32_t nc = p1__rd16(rec + 12);
        if (nf <= p1__rd32(b + P1_DH_NODE_COUNT) &&
            nc <= p1__rd32(b + P1_DH_NODE_COUNT) - nf)
            out->node_count = (uint16_t)nc;
    }
    return 1;
}

/* returns pointer to the 16-byte node record or NULL */
static inline const unsigned char *p1__node_rec(const P1Store *st, const unsigned char *b,
                                                int tab, int block, int node) {
    const unsigned char *t, *br, *rec;
    uint32_t bfirst, nf, nc;
    if (!b) return 0;
    if (tab < 0 || (uint32_t)tab >= p1__rd16(b + P1_DH_TAB_COUNT)) return 0;
    t = b + p1__rd32(b + P1_DH_TAB_OFF) + (uint32_t)tab * P1_DETAIL_TAB_SIZE;
    if (block < 0 || (uint32_t)block >= p1__rd16(t + 6)) return 0;
    bfirst = p1__rd32(t + 8);
    if (bfirst > p1__rd32(b + P1_DH_BLOCK_COUNT) ||
        (uint32_t)block > p1__rd32(b + P1_DH_BLOCK_COUNT) - bfirst) return 0;
    br = b + p1__rd32(b + P1_DH_BLOCK_OFF) +
         (bfirst + (uint32_t)block) * P1_DETAIL_BLOCK_SIZE;
    nf = p1__rd32(br + 8);
    nc = p1__rd16(br + 12);
    if (node < 0 || (uint32_t)node >= nc || nf > p1__rd32(b + P1_DH_NODE_COUNT) ||
        (uint32_t)node > p1__rd32(b + P1_DH_NODE_COUNT) - nf) return 0;
    rec = b + p1__rd32(b + P1_DH_NODE_OFF) + (nf + (uint32_t)node) * P1_DETAIL_NODE_SIZE;
    (void)st;
    return rec;
}

static inline int p1_node(P1Store *st, int tab, int block, int node, P1NodeView *out) {
    const unsigned char *b = p1__detail(st);
    const unsigned char *rec;
    uint32_t kind, a;
    if (!b || !out) return 0;
    rec = p1__node_rec(st, b, tab, block, node);
    if (!rec) return 0;
    kind = rec[0];
    a = p1__rd32(rec + 4);
    out->text = p1__emptystr();
    out->caption = p1__emptystr();
    out->count = 0;
    out->kind = (uint8_t)kind;
    out->ordered = 0;
    if (kind == P1_NODE_PARA) {
        out->text = p1__str(b, st->detail_len, a, p1__rd32(rec + 8));
    } else if (kind == P1_NODE_TABLE) {
        const unsigned char *t;
        if (a >= p1__rd32(b + P1_DH_TABLE_COUNT)) return 0;
        t = b + p1__rd32(b + P1_DH_TABLE_OFF) + a * P1_DETAIL_TABLE_SIZE;
        out->caption = p1__str(b, st->detail_len, p1__rd32(t), p1__rd32(t + 4));
        out->count = p1__rd16(t + 12);
    } else if (kind == P1_NODE_LIST) {
        const unsigned char *l;
        if (a >= p1__rd32(b + P1_DH_LIST_COUNT)) return 0;
        l = b + p1__rd32(b + P1_DH_LIST_OFF) + a * P1_DETAIL_LIST_SIZE;
        out->count = p1__rd16(l + 4);
        out->ordered = l[6];
    } else {
        return 0;
    }
    return 1;
}

/* internal: row record pointer (TABLE node only) */
static inline const unsigned char *p1__row_rec(const P1Store *st, const unsigned char *b,
                                               int tab, int block, int node, int row,
                                               uint32_t *cell_first) {
    const unsigned char *rec;
    uint32_t a, rfirst, rcount, rf;
    if (!b) return 0;
    rec = p1__node_rec(st, b, tab, block, node);
    if (!rec || rec[0] != P1_NODE_TABLE) return 0;
    a = p1__rd32(rec + 4);
    if (a >= p1__rd32(b + P1_DH_TABLE_COUNT)) return 0;
    {
        const unsigned char *t = b + p1__rd32(b + P1_DH_TABLE_OFF) + a * P1_DETAIL_TABLE_SIZE;
        rfirst = p1__rd32(t + 8);
        rcount = p1__rd16(t + 12);
    }
    if (row < 0 || (uint32_t)row >= rcount) return 0;
    rf = rfirst + (uint32_t)row;
    if (rfirst > p1__rd32(b + P1_DH_ROW_COUNT) ||
        (uint32_t)row > p1__rd32(b + P1_DH_ROW_COUNT) - rfirst) return 0;
    rec = b + p1__rd32(b + P1_DH_ROW_OFF) + rf * P1_DETAIL_ROW_SIZE;
    if (cell_first) *cell_first = p1__rd32(rec);
    return rec;
}

static inline int p1_row(P1Store *st, int tab, int block, int node, int row, P1RowView *out) {
    const unsigned char *b = p1__detail(st);
    const unsigned char *rec;
    if (!b || !out) return 0;
    rec = p1__row_rec(st, b, tab, block, node, row, 0);
    if (!rec) return 0;
    out->cell_count = p1__rd16(rec + 4);
    out->header = rec[6];
    out->reserved = 0;
    return 1;
}

static inline P1Str p1_cell(P1Store *st, int tab, int block, int node, int row, int cell) {
    const unsigned char *b = p1__detail(st);
    const unsigned char *rec;
    uint32_t first;
    if (!b) return p1__emptystr();
    rec = p1__row_rec(st, b, tab, block, node, row, &first);
    if (!rec) return p1__emptystr();
    if (cell < 0 || (uint32_t)cell >= p1__rd16(rec + 4)) return p1__emptystr();
    if (first > p1__rd32(b + P1_DH_CELL_COUNT) ||
        (uint32_t)cell > p1__rd32(b + P1_DH_CELL_COUNT) - first) return p1__emptystr();
    rec = b + p1__rd32(b + P1_DH_CELL_OFF) + (first + (uint32_t)cell) * P1_DETAIL_CELL_SIZE;
    return p1__str(b, st->detail_len, p1__rd32(rec), p1__rd32(rec + 4));
}

static inline P1Str p1_list_item(P1Store *st, int tab, int block, int node, int item) {
    const unsigned char *b = p1__detail(st);
    const unsigned char *rec, *l;
    uint32_t a, first;
    if (!b) return p1__emptystr();
    rec = p1__node_rec(st, b, tab, block, node);
    if (!rec || rec[0] != P1_NODE_LIST) return p1__emptystr();
    a = p1__rd32(rec + 4);
    if (a >= p1__rd32(b + P1_DH_LIST_COUNT)) return p1__emptystr();
    l = b + p1__rd32(b + P1_DH_LIST_OFF) + a * P1_DETAIL_LIST_SIZE;
    if (item < 0 || (uint32_t)item >= p1__rd16(l + 4)) return p1__emptystr();
    first = p1__rd32(l);
    if (first > p1__rd32(b + P1_DH_ITEM_COUNT) ||
        (uint32_t)item > p1__rd32(b + P1_DH_ITEM_COUNT) - first) return p1__emptystr();
    rec = b + p1__rd32(b + P1_DH_ITEM_OFF) + (first + (uint32_t)item) * P1_DETAIL_ITEM_SIZE;
    return p1__str(b, st->detail_len, p1__rd32(rec), p1__rd32(rec + 4));
}

/* ==========================================================================================
 * map catalog
 * ========================================================================================== */
static inline int p1_load_maps(P1Store *st) {
    uint32_t len = 0, n, i;
    int rc;
    if (!st) return P1_ERR_ARG;
    if (st->maps_state == 1) return P1_OK;
    if (!st->ready) {
        st->last_error = P1_ERR_NOT_READY;
        return P1_ERR_NOT_READY;
    }
    rc = p1__read_whole(st, P1_PATH_MAPS, st->maps_buf, P1_MAPS_BUF_BYTES, &len);
    if (rc != P1_OK) {
        st->last_error = rc;
        return rc;
    }
    if (len < P1_MAP_HDR_SIZE || p1__rd32(st->maps_buf) != 0x3150414Du /* MAP1 */ ||
        p1__rd16(st->maps_buf + 4) != P1_FORMAT_VERSION ||
        p1__rd16(st->maps_buf + 6) != P1_MAP_HDR_SIZE ||
        p1__rd32(st->maps_buf + P1_MAP_HDR_TOTAL_LEN) != len ||
        p1__rd32(st->maps_buf + P1_MAP_HDR_MAP_OFF) > len ||
        (uint64_t)p1__rd32(st->maps_buf + P1_MAP_HDR_MAP_COUNT) * P1_MAP_REC_SIZE >
            (uint64_t)(len - p1__rd32(st->maps_buf + P1_MAP_HDR_MAP_OFF)) ||
        p1__rd32(st->maps_buf + P1_MAP_HDR_REGION_OFF) > len ||
        (uint64_t)p1__rd32(st->maps_buf + P1_MAP_HDR_REGION_COUNT) * P1_MAP_REGION_SIZE >
            (uint64_t)(len - p1__rd32(st->maps_buf + P1_MAP_HDR_REGION_OFF)) ||
        p1__rd32(st->maps_buf + P1_MAP_HDR_POINT_OFF) > len ||
        (uint64_t)p1__rd32(st->maps_buf + P1_MAP_HDR_POINT_COUNT) * P1_POINT_SIZE >
            (uint64_t)(len - p1__rd32(st->maps_buf + P1_MAP_HDR_POINT_OFF)) ||
        p1__rd32(st->maps_buf + P1_MAP_HDR_POINT_ENTRY_OFF) > len ||
        (uint64_t)p1__rd32(st->maps_buf + P1_MAP_HDR_POINT_ENTRY_COUNT) * 2u >
            (uint64_t)(len - p1__rd32(st->maps_buf + P1_MAP_HDR_POINT_ENTRY_OFF)) ||
        p1__rd32(st->maps_buf + P1_MAP_HDR_EP_FIRST_OFF) > len ||
        (uint64_t)(p1__rd32(st->maps_buf + P1_MAP_HDR_ENTRY_COUNT) + 1u) * 4u >
            (uint64_t)(len - p1__rd32(st->maps_buf + P1_MAP_HDR_EP_FIRST_OFF)) ||
        p1__rd32(st->maps_buf + P1_MAP_HDR_EP_REFS_OFF) > len ||
        (uint64_t)p1__rd32(st->maps_buf + P1_MAP_HDR_EP_REF_COUNT) * 2u >
            (uint64_t)(len - p1__rd32(st->maps_buf + P1_MAP_HDR_EP_REFS_OFF)) ||
        p1__rd32(st->maps_buf + P1_MAP_HDR_STR_OFF) > len ||
        p1__rd32(st->maps_buf + P1_MAP_HDR_STR_LEN) > len - p1__rd32(st->maps_buf + P1_MAP_HDR_STR_OFF)) {
        st->last_error = P1_ERR_FORMAT;
        return P1_ERR_FORMAT;
    }
    /* cheap range checks for points choosing an entry / entries choosing points */
    n = p1__rd32(st->maps_buf + P1_MAP_HDR_POINT_COUNT);
    {
        uint32_t pe_total = p1__rd32(st->maps_buf + P1_MAP_HDR_POINT_ENTRY_COUNT);
        for (i = 0; i < n; ++i) {
            const unsigned char *p = st->maps_buf + p1__rd32(st->maps_buf + P1_MAP_HDR_POINT_OFF) +
                                     i * P1_POINT_SIZE;
            uint32_t first = p1__rd32(p + 8);
            uint32_t count = p1__rd16(p + 12);
            if (first > pe_total || count > pe_total - first) {
                st->last_error = P1_ERR_FORMAT;
                return P1_ERR_FORMAT;
            }
        }
    }
    st->maps_len = len;
    st->maps_state = 1;
    st->last_error = P1_OK;
    return P1_OK;
}

static inline int p1__ensure_maps(P1Store *st) {
    if (!st) return P1_ERR_ARG;
    if (st->maps_state == 1) return P1_OK;
    return p1_load_maps(st);
}

static inline int p1_map_count(P1Store *st) {
    if (p1__ensure_maps(st) != P1_OK) return 0;
    return (int)p1__rd32(st->maps_buf + P1_MAP_HDR_MAP_COUNT);
}
static inline int p1_map_region_count(P1Store *st) {
    if (p1__ensure_maps(st) != P1_OK) return 0;
    return (int)p1__rd32(st->maps_buf + P1_MAP_HDR_REGION_COUNT);
}
static inline P1Str p1_map_region_name(P1Store *st, int region) {
    const unsigned char *rec;
    uint32_t n;
    if (p1__ensure_maps(st) != P1_OK) return p1__emptystr();
    n = p1__rd32(st->maps_buf + P1_MAP_HDR_REGION_COUNT);
    if (region < 0 || (uint32_t)region >= n) return p1__emptystr();
    rec = st->maps_buf + p1__rd32(st->maps_buf + P1_MAP_HDR_REGION_OFF) +
          (uint32_t)region * P1_MAP_REGION_SIZE;
    return p1__str(st->maps_buf, st->maps_len, p1__rd32(rec), p1__rd16(rec + 4));
}
static inline int p1_map_region_map_count(P1Store *st, int region) {
    const unsigned char *rec;
    uint32_t n;
    if (p1__ensure_maps(st) != P1_OK) return 0;
    n = p1__rd32(st->maps_buf + P1_MAP_HDR_REGION_COUNT);
    if (region < 0 || (uint32_t)region >= n) return 0;
    rec = st->maps_buf + p1__rd32(st->maps_buf + P1_MAP_HDR_REGION_OFF) +
          (uint32_t)region * P1_MAP_REGION_SIZE;
    return (int)p1__rd16(rec + 6);
}

static inline int p1_map_at(P1Store *st, int map_index, P1MapView *out) {
    const unsigned char *b, *q;
    uint32_t n;
    if (!st || !out) return 0;
    if (p1__ensure_maps(st) != P1_OK) return 0;
    b = st->maps_buf;
    n = p1__rd32(b + P1_MAP_HDR_MAP_COUNT);
    if (map_index < 0 || (uint32_t)map_index >= n) return 0;
    q = b + p1__rd32(b + P1_MAP_HDR_MAP_OFF) + (uint32_t)map_index * P1_MAP_REC_SIZE;
    out->id = p1__str(b, st->maps_len, p1__rd32(q), p1__rd16(q + 4));
    out->label = p1__str(b, st->maps_len, p1__rd32(q + 8), p1__rd16(q + 6));
    out->title = p1__str(b, st->maps_len, p1__rd32(q + 12), p1__rd16(q + 16));
    out->area = p1__str(b, st->maps_len, p1__rd32(q + 20), p1__rd16(q + 18));
    out->region = (uint16_t)p1__rd32(q + 24);
    out->point_count = p1__rd16(q + 30);
    out->width = p1__rd16(q + 32);
    out->height = p1__rd16(q + 34);
    out->edition = q[36];
    out->reserved = 0;
    out->lowerX = p1__rdf32(q + 40);
    out->upperX = p1__rdf32(q + 44);
    out->lowerZ = p1__rdf32(q + 48);
    out->upperZ = p1__rdf32(q + 52);
    return 1;
}

static inline int p1_map_find(P1Store *st, const char *map_id) {
    uint32_t n, i, off;
    const char *want;
    uint32_t want_len;
    if (!st || !map_id) return -1;
    if (p1__ensure_maps(st) != P1_OK) return -1;
    want = map_id;
    want_len = 0;
    while (want[want_len]) ++want_len;
    n = p1__rd32(st->maps_buf + P1_MAP_HDR_MAP_COUNT);
    off = p1__rd32(st->maps_buf + P1_MAP_HDR_MAP_OFF);
    for (i = 0; i < n; ++i) {
        const unsigned char *q = st->maps_buf + off + i * P1_MAP_REC_SIZE;
        uint32_t il = p1__rd16(q + 4);
        if (il != want_len) continue;
        {
            const char *s = (const char *)(st->maps_buf + p1__rd32(q));
            uint32_t k;
            for (k = 0; k < il && s[k] == want[k]; ++k) {}
            if (k == il) return (int)i;
        }
    }
    return -1;
}

static inline int p1_map_point_count(P1Store *st, int map_index) {
    const unsigned char *b, *q;
    uint32_t n;
    if (p1__ensure_maps(st) != P1_OK) return 0;
    b = st->maps_buf;
    n = p1__rd32(b + P1_MAP_HDR_MAP_COUNT);
    if (map_index < 0 || (uint32_t)map_index >= n) return 0;
    q = b + p1__rd32(b + P1_MAP_HDR_MAP_OFF) + (uint32_t)map_index * P1_MAP_REC_SIZE;
    return (int)p1__rd16(q + 30);
}
static inline int p1_map_point(P1Store *st, int map_index, int local_index) {
    const unsigned char *b, *q;
    uint32_t n, first, cnt;
    if (p1__ensure_maps(st) != P1_OK) return -1;
    b = st->maps_buf;
    n = p1__rd32(b + P1_MAP_HDR_MAP_COUNT);
    if (map_index < 0 || (uint32_t)map_index >= n) return -1;
    q = b + p1__rd32(b + P1_MAP_HDR_MAP_OFF) + (uint32_t)map_index * P1_MAP_REC_SIZE;
    first = p1__rd16(q + 28);
    cnt = p1__rd16(q + 30);
    if (local_index < 0 || (uint32_t)local_index >= cnt) return -1;
    if (first > p1__rd32(b + P1_MAP_HDR_POINT_COUNT) ||
        (uint32_t)local_index > p1__rd32(b + P1_MAP_HDR_POINT_COUNT) - first) return -1;
    return (int)(first + (uint32_t)local_index);
}

static inline int p1_point_at(P1Store *st, int global_point, P1PointView *out) {
    const unsigned char *b, *p;
    if (!st || !out) return 0;
    if (p1__ensure_maps(st) != P1_OK) return 0;
    b = st->maps_buf;
    if (global_point < 0 || (uint32_t)global_point >= p1__rd32(b + P1_MAP_HDR_POINT_COUNT)) return 0;
    p = b + p1__rd32(b + P1_MAP_HDR_POINT_OFF) + (uint32_t)global_point * P1_POINT_SIZE;
    out->x = p1__rdf32(p);
    out->y = p1__rdf32(p + 4);
    out->entry_count = p1__rd16(p + 12);
    out->category_mask = p[14];
    out->reserved = 0;
    return 1;
}
static inline int p1_point_map(P1Store *st, int global_point) {
    const unsigned char *b, *p;
    if (p1__ensure_maps(st) != P1_OK) return -1;
    b = st->maps_buf;
    if (global_point < 0 || (uint32_t)global_point >= p1__rd32(b + P1_MAP_HDR_POINT_COUNT)) return -1;
    p = b + p1__rd32(b + P1_MAP_HDR_POINT_OFF) + (uint32_t)global_point * P1_POINT_SIZE;
    return (int)p1__rd16(p + 16);
}
static inline int p1_point_entry_count(P1Store *st, int global_point) {
    const unsigned char *b, *p;
    if (p1__ensure_maps(st) != P1_OK) return 0;
    b = st->maps_buf;
    if (global_point < 0 || (uint32_t)global_point >= p1__rd32(b + P1_MAP_HDR_POINT_COUNT)) return 0;
    p = b + p1__rd32(b + P1_MAP_HDR_POINT_OFF) + (uint32_t)global_point * P1_POINT_SIZE;
    return (int)p1__rd16(p + 12);
}
static inline int p1_point_entry(P1Store *st, int global_point, int k) {
    const unsigned char *b, *p;
    uint32_t first, cnt, idx;
    if (p1__ensure_maps(st) != P1_OK) return -1;
    b = st->maps_buf;
    if (global_point < 0 || (uint32_t)global_point >= p1__rd32(b + P1_MAP_HDR_POINT_COUNT)) return -1;
    p = b + p1__rd32(b + P1_MAP_HDR_POINT_OFF) + (uint32_t)global_point * P1_POINT_SIZE;
    first = p1__rd32(p + 8);
    cnt = p1__rd16(p + 12);
    if (k < 0 || (uint32_t)k >= cnt) return -1;
    idx = p1__rd16(b + p1__rd32(b + P1_MAP_HDR_POINT_ENTRY_OFF) + (first + (uint32_t)k) * 2u);
    return (int)idx;
}
static inline int p1_entry_point_count(P1Store *st, int entry_index) {
    const unsigned char *b;
    uint32_t n, first, a, c;
    if (p1__ensure_maps(st) != P1_OK) return 0;
    b = st->maps_buf;
    n = p1__rd32(b + P1_MAP_HDR_ENTRY_COUNT);
    if (entry_index < 0 || (uint32_t)entry_index >= n) return 0;
    first = p1__rd32(b + P1_MAP_HDR_EP_FIRST_OFF);
    a = p1__rd32(b + first + (uint32_t)entry_index * 4u);
    c = p1__rd32(b + first + ((uint32_t)entry_index + 1u) * 4u);
    return c >= a ? (int)(c - a) : 0;
}
static inline int p1_entry_point(P1Store *st, int entry_index, int k) {
    const unsigned char *b;
    uint32_t n, first, a, c;
    if (p1__ensure_maps(st) != P1_OK) return -1;
    b = st->maps_buf;
    n = p1__rd32(b + P1_MAP_HDR_ENTRY_COUNT);
    if (entry_index < 0 || (uint32_t)entry_index >= n) return -1;
    first = p1__rd32(b + P1_MAP_HDR_EP_FIRST_OFF);
    a = p1__rd32(b + first + (uint32_t)entry_index * 4u);
    c = p1__rd32(b + first + ((uint32_t)entry_index + 1u) * 4u);
    if (k < 0 || c < a || (uint32_t)k >= c - a) return -1;
    return (int)p1__rd16(b + p1__rd32(b + P1_MAP_HDR_EP_REFS_OFF) + (a + (uint32_t)k) * 2u);
}

static inline P1Str p1_map_category_name(int category) {
    static const char *const names[5] = {"敌人", "NPC", "采集点", "宝箱", "打捞点"};
    static const uint32_t lens[5] = {6u, 3u, 9u, 6u, 9u};
    P1Str s;
    if (category < 0 || category >= 5) return p1__emptystr();
    s.p = names[category];
    s.n = lens[category];
    return s;
}

#ifdef __cplusplus
}
#endif
#endif /* XC2_P1_DATA_H */
