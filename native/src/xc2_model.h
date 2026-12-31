/* XC2-Duo P1 model adapter: the only interface the UI/render code uses to read game data.
 * Implemented in xc2_model.c over the data worker's pure-C p1data API (see DATA.md). */
#ifndef XC2_MODEL_H
#define XC2_MODEL_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    int id;
    int edition;     /* 0 base, 1 torna */
    int is_subpage;  /* 1 when this id redirects to an owner's tab */
    int owner_id;    /* self for normal entries; owner for subpages */
    int target_tab;  /* -1 or the tab index selected on a subpage */
    int has_spoiler;
    int has_issue;
    int is_blade;
} Xc2EntryInfo;

typedef struct {
    float x, y;      /* percentage 0..100 of the source map */
    int pid;         /* map-local point id */
    int entry_id;    /* display entry (matches the filter when one was given) */
    int category;    /* 0..4 */
    int entry_count;
} Xc2PointInfo;

/* One visible entry inside a 16x16 map hit cell.  Used only by the P4.15
 * in-map multi-entry popup; ordering is category, point, entry id ascending. */
typedef struct {
    int pid;
    int entry_id;
    int category;    /* 0..4 */
} XmMapCellEntry;

/* P4.10 map-only point filter context.  The same context must be used for marker
 * drawing, hit testing, cluster lists, counters, the map summary and map popups.
 * Documentation search/detail/count APIs deliberately do not take this context. */
typedef struct {
    int filter;          /* 0 全部, 1 敌人/打捞点, 2 NPC, 3 采集/宝箱, 4 清空 */
    uint32_t enemy_mask;   /* bit 0 普通敌人, bit 1 珍稀种 */
    uint32_t collect_mask; /* bits 0..5 real sub values, bit 6 empty sub */
} XmMapFilter;

typedef struct {
    const char *title; /* may be empty/null */
    const char *text;  /* plain text, newlines preserved */
    int spoiler;
    int fold;
    int wide;
} Xc2Block;

struct EdenDsmodHostApi;
/* Select and initialise the calling thread's independent data/font context. The tick thread
 * (create/sample/on_action) and the host asset worker (load_image) each own separate stores
 * because p1data/p1font are not thread-safe. host may be NULL to only (re)select the tick
 * context (on_action has no host argument). */
void xm_tick_begin(const struct EdenDsmodHostApi *host);
void xm_worker_begin(const struct EdenDsmodHostApi *host);
void *xm_font(void); /* P1Font* of the current thread's context (xc2_text.c) */
int xm_ready(void);
const char *xm_version(void);

const char *xm_edition_name(int ed);
int xm_category_count(void);
const char *xm_category_name(int cat);
int xm_group_count(int ed);
const char *xm_group_name(int ed, int g);

int xm_region_count(int ed);
const char *xm_region_name(int ed, int r);
int xm_region_map_count(int ed, int r);
const char *xm_region_map_label(int ed, int r, int f);
int xm_map_id(int ed, int r, int f);
const char *xm_map_key(int map);   /* stable source map id (maps.json "id", e.g. ma02a_f07) */
int xm_map_width(int map);         /* source map width in px (the percent-coordinate space) */
int xm_map_height(int map);
/* P2.3: read-only Mapinfo rectangle from p1maps.bin, for the conservative experimental projection. */
int xm_map_bounds(int map, double *lower_x, double *upper_x, double *lower_z, double *upper_z);
const char *xm_map_title(int map);
int xm_map_edition(int map);
int xm_map_region(int map);
int xm_map_floor(int map);

int xm_map_point_count(int map, int filter); /* filter: layer index 0..4 (0=全部,4=清空) */
int xm_map_point_filtered(int map, int filter, int idx, Xc2PointInfo *out);
int xm_point_get(int map, int pid, Xc2PointInfo *out);
int xm_point_entries(int map, int pid, int *ids, int max);
/* P4.10 map-only filters.  Excluded enemy subtypes (任务敌人/剧情敌人/打捞敌人)
 * never match these APIs, including filter=0 全部. */
int xm_map_point_count_ex(int map, const XmMapFilter *f);
int xm_map_point_filtered_ex(int map, const XmMapFilter *f, int idx, Xc2PointInfo *out);
int xm_point_get_ex(int map, int pid, const XmMapFilter *f, Xc2PointInfo *out);
int xm_point_entries_ex(int map, int pid, const XmMapFilter *f, int *ids, int max);
/* P4.16: list/count the chest entries attached to one point (offline data only). */
int xm_point_chest_entries(int map, int pid, int *ids, int max);
int xm_point_chest_count(int map, int pid);
/* Enumerate every visible entry in one clustered hit cell.  Returns rows
 * written to out (<= max), and reports the full visible entry/point totals
 * for paging.  Uses the same filter predicate as marker drawing/tapping. */
int xm_map_cell_entries_ex(int map, int cx, int cy, const XmMapFilter *f,
                           XmMapCellEntry *out, int max,
                           int *total_entries, int *total_points);
/* P4.16 zoom-adaptive grid variant.  grid=16 matches the legacy 16x16 cell. */
int xm_map_cell_entries_grid_ex(int map, int grid, int cx, int cy,
                                const XmMapFilter *f, XmMapCellEntry *out, int max,
                                int *total_entries, int *total_points);
/* Fixed map filter option tables, derived only from local database labels. */
int xm_filter_option_count(int filter);
const char *xm_filter_option_label(int filter, int index);
uint32_t xm_filter_option_bit(int filter, int index);
uint32_t xm_filter_default_mask(int filter);
int xm_filter_mask_count(int filter, uint32_t mask);

int xm_entry_info(int id, Xc2EntryInfo *out);
const char *xm_entry_name(int id);
const char *xm_entry_group(int id);
const char *xm_entry_issue(int id);
const char *xm_entry_source(int id);
const char *xm_entry_raw(int id);

int xm_tab_count(int id); /* resolved owner's tabs */
const char *xm_tab_title(int id, int tab);
int xm_tab_block_count(int id, int tab);
int xm_tab_block(int id, int tab, int block, Xc2Block *out);

/* True only for IDs present in the visible local-enhancement/doc-index set.
 * This is the single xc2-local hidden-rule boundary shared by search and docs
 * detail entry; it fails closed when the index is unavailable. */
int xm_doc_entry_visible(int id);

/* Paged search/browse. offset is a row offset in the full visible result list. Returns the
 * number of ids written (<= limit, <= max) and the full visible count in *total. */
int xm_search_page(const char *query, int ed, int group, int offset, int limit, int *ids,
                   int *total);

int xm_entry_map_count(int entry_id);
int xm_entry_map_point(int entry_id, int i, int *map, float *x, float *y);

#endif
