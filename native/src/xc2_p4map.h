/* XC2-Duo P4 offline map-enhancement runtime.
 *
 * Catalog and rasters are package-local files only:
 *   map-enhancement/catalog.bin              (file:map-enhancement/catalog.bin)
 *   map-enhancement/rasters/<window_id>.rgba (straight-alpha RGBA8, top-down)
 *
 * The catalog has ninety real window records (80 base + 10 DLC3/Torna; metadata + fail-closed
 * verified envelopes).  Image
 * bytes are optional: NO_IMAGE is a normal, explicit state and never means "draw a fake map".
 * P4 uses only the host's read_romfs for its own package files; it has no guest-memory, texture,
 * network, filesystem or write interface.
 */
#ifndef XC2_P4MAP_H
#define XC2_P4MAP_H

#include <stdint.h>
#include <stddef.h>

struct EdenDsmodHostApi;

enum {
    P4M_OK = 0,               /* catalog record valid, image declared and worker read+CRC succeeded */
    P4M_NO_IMAGE = 1,         /* known window, catalog says no redistributable raster is attached */
    P4M_NO_CATALOG = 2,       /* package-local catalog is absent */
    P4M_BAD_CATALOG = 3,      /* header/CRC/record/ROI/bounds validation failed */
    P4M_UNKNOWN_WINDOW = 4,   /* map_id/src dimensions are not one of the nine catalog windows */
    P4M_BAD_SIZE = 5,         /* raster length differs from the validated record */
    P4M_MISSING_IMAGE = 6,    /* declared raster file is absent from the package */
    P4M_BAD_CRC = 7,          /* raster bytes exist but CRC32 differs */
    P4M_OUT_OF_BOUNDS = 8,    /* player sample outside this window's verified envelope */
    P4M_BAD_PROJECTION = 9,   /* non-finite sample or degenerate transform */
    P4M_LOADING_WAIT = 10     /* P4.3 tick gate: old raster hidden, awaiting 2 matching frames */
};

#define P4M_WINDOW_COUNT 90
#define P4M_SLOT_COUNT 2
#define P4M_MAX_PIXELS (1100 * 1200)
#define P4M_MAX_SIDE 2048
#define P4M_HEADER_BYTES 32u
#define P4M_REC_SIZE 192u
#define P4M_INDEX_MAX_BYTES (P4M_HEADER_BYTES + P4M_WINDOW_COUNT * P4M_REC_SIZE)
#define P4M_POINT_DETAILS_PATH "file:map-enhancement/point-details.bin"
#define P4M_POINT_DETAILS_MAX_BYTES (512u * 1024u)
#define P4M_POINT_DETAILS_VERSION 2u
#define P4M_POINT_DETAILS_HEADER 64u
#define P4M_POINT_DETAILS_REC 64u
#define P4M_POINT_DETAILS_ITEM 24u

typedef struct {
    const uint8_t *rgba;       /* cache-owned; valid until a later p4m_get_map evicts the slot */
    int source_w, source_h;
    int image_w, image_h;
    float roi_x, roi_y, roi_w, roi_h; /* roi in source-map pixels */
} P4mImageView;

typedef struct {
    int raw_map_id;
    int floor_index;           /* one-based within floor_group */
    int floor_count;
    int ui_map_index;
    int source_w, source_h;
    int image_w, image_h;
    int declared_image;
} P4mWindowMeta;

typedef struct {
    double source_x, source_y; /* P1 map pixel space, top-left origin, +Z down */
    double image_x, image_y;   /* raster pixel space for the declared ROI */
    double percent_x, percent_y; /* P1 percentage space used by the existing marker drawing */
} P4mProjection;

typedef struct {
    const char *sub, *area, *gold, *needs, *when;
    int sub_len, area_len, gold_len, needs_len, when_len;
    int needs_present, when_present;
    int kind;      /* 1 collect point, 2 treasure chest */
    int status;    /* 0 local missing, 1 partial, 2 complete */
    int min_qty, max_qty; /* collect yield range; 0 = not recorded */
    int item_count;
    int first_item;
} P4mPointDetail;

typedef struct {
    const char *name, *qty, *chance, *rarity;
    int name_len, qty_len, chance_len, rarity_len;
} P4mPointItemView;

/* Tick thread / asset worker each get a private parsed catalog; call once in begin(). */
void p4m_tick_begin(const struct EdenDsmodHostApi *host);
void p4m_worker_begin(const struct EdenDsmodHostApi *host);

int p4m_catalog_count(void);         /* tick-side valid window records */
int p4m_declared_image_count(void);  /* tick-side records that declare an attached raster */
const char *p4m_state_name(int state);

/* Tick-side selection helpers.  Window records are the nine P4.6 f01/f03/f05/f06/f07/f08/c03/
 * g02/g05 entries followed by ten DLC3/Torna windows (t11,t12,t82..t89). Each maps one UI
 * map_id, raw game map number and ordinal floor. Lookup is always by map_id. */
int p4m_window_index(const char *map_id);
const char *p4m_window_id(int index); /* borrowed from tick catalog, NULL if invalid */
int p4m_window_meta(int index, P4mWindowMeta *out);
int p4m_query_map(const char *map_id, int src_w, int src_h); /* tick: declared state, no pixels */

/* Asset-worker lookup. On P4M_OK out->rgba is valid until another lookup evicts this 2-slot LRU.
 * A missing image is P4M_NO_IMAGE; corrupt/absent declared files are distinct fail-closed states. */
int p4m_get_map(const char *map_id, int src_w, int src_h, P4mImageView *out);

/* Player projection interface. x/y/z are raw world units, y is validated as part of the signed
 * evidence envelope but never used in the 2-D transform. Projection requires the same window's
 * raster to be declared in the catalog; callers display a player marker only after p4m_get_map
 * also returns P4M_OK for that window. p4m_project_world reads the tick-side catalog immutably. */
int p4m_project_world(int window_index, double x, double y, double z, P4mProjection *out);

/* P4.15 map-popup-only point details (collect materials and chest drops).
 * Data comes from package-local file:map-enhancement/point-details.bin and is
 * available on both tick and asset-worker threads after their begin calls. */
int p4m_point_details_state(void); /* 1 valid, 0 absent, -1 malformed */
int p4m_point_details_count(void);
int p4m_point_detail(int entry_id, P4mPointDetail *out);
int p4m_point_item(const P4mPointDetail *detail, int index, P4mPointItemView *out);

/* Worker diagnostics (host-sim/evidence only). */
void p4m_cache_stats(int *hits, int *misses, int *errors, int *loads, int *slots_loaded);

#endif
