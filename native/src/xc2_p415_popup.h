/* P4.15/P4.17 unified map popup tables.  Collect points keep the confirmed
 * nine-column grid (quantity | item | chance, four slots).  Treasure chests
 * use the P4.16 five-column table (drop | quantity | skill requirement |
 * spawn condition | mark-open); the last three cells are chest-level and
 * therefore appear once even when the chest drops span multiple rows. */
#ifndef XC2_P415_POPUP_H
#define XC2_P415_POPUP_H

#include <stddef.h>
#include "xc2_model.h"
#include "xc2_p4map.h"

#define P415_TABLE_COLS 9
#define P415_TABLE_PAIRS 4
#define P415_CHEST_COLS 5
#define P415_TABLE_MAX_SECTIONS 64
#define P415_CHEST_MAX_ROWS 8
#define P415_TABLE_FONT 17
#define P415_TABLE_HEADING_FONT 20

enum {
    P415_SECTION_COLLECT = 0,
    P415_SECTION_CHEST = 1,
    P415_SECTION_OTHER = 2
};
enum {
    P415_RARITY_DEFAULT = 0,
    P415_RARITY_COMMON = 1,
    P415_RARITY_RARE = 2,
    P415_RARITY_EPIC = 3,
    P415_RARITY_VALUABLE = 4
};

typedef struct {
    int kind;        /* P415_SECTION_* */
    int entry_id;
    int pid;         /* offline map point id; chest button lookup needs the exact point */
    int category;
    int rows;        /* data rows: collect/chest can need more than one */
} P415Section;

typedef struct {
    int collect;        /* collect tables */
    int chest;          /* chest tables */
    int other;          /* other entries in one shared table */
    int total_entries;  /* unique visible entries */
    int points;         /* visible map points contributing entries */
    int collect_rows;   /* sum of collect data rows */
    int chest_rows;     /* sum of chest data rows */
} P415Summary;

typedef struct {
    int popup_w;
    int popup_h;         /* min(natural_height, viewport_max) */
    int natural_h;
    int scroll_limit;    /* overflow-only vertical fallback; 0 for normal tables */
    int pad_x;
    int pad_y;
    int top_bar;
    int subtitle_h;
    int sec_title_h;
    int head_h;
    int row_h;
    int req_line_h;
    int gap;
    int table_w;
    int title_font;
    int subtitle_font;
    int sec_font;
    int chest_title_font;
    int table_font;
    int req_font;
    int close_font;
    int profile;
} P415Metrics;

/* One drop row of the five-column chest table.  Each source drop is a row
 * with its own quantity; chest-level skill/condition/mark cells span all rows. */
typedef struct {
    const char *qty;
    P4mPointItemView item;
} P415ChestRow;

/* 1 = collect point, 2 = treasure chest, 0 = other (by local group name). */
int p415_entry_kind(int entry_id);
/* 0 missing, 1 partial, 2 complete; uses point-details for collect/chest. */
int p415_entry_state(int entry_id, int category);
const char *p415_state_label(int state);
void p415_entry_type_label(int entry_id, int category, char *buf, size_t cap);
int p415_rarity_code(const char *rarity);

/* Short title shown directly above a collect table (point name after the last
 * slash, e.g. "森林学1" / "昆虫学2"). */
void p415_collect_label(int entry_id, char *buf, size_t cap);

/* Build the ordered collect tables, chest tables and remaining entries for a
 * clustered map hit cell.  Collect sections are sorted by type label, chests
 * by name; duplicates of the same entry id are collapsed. */
int p415_layout(int map, int cx, int cy, const XmMapFilter *filter,
                P415Section *sections, int max_sections, P415Summary *summary);
/* Same layout confined to one cell of an explicit grid.  P4.15/P4.17 always
 * pass 16; the parameter is retained only so the shared cell API stays clear. */
int p415_layout_grid(int map, int grid, int cx, int cy, const XmMapFilter *filter,
                     P415Section *sections, int max_sections, P415Summary *summary);
/* P4.17 split view: layout for one offline point only (never the surrounding
 * cluster cell), using the same visible entries and sort order as a cell. */
int p415_layout_point(int map, int pid, const XmMapFilter *filter,
                      P415Section *sections, int max_sections, P415Summary *summary);

/* Shared grid and popup geometry.  Height is content-sized; the most spacious
 * density profile that fits the 700px map viewport is selected, so normal
 * four-slot collect and complete chest tables need no scrolling. */
void p415_metrics(int ui_w, const P415Summary *summary, P415Metrics *out);
/* P4.16: fit the unchanged nine-column tables below a manual-state footer. */
void p415_metrics_fit(int ui_w, const P415Summary *summary, int max_table_h,
                      P415Metrics *out);
void p415_col_span(const P415Metrics *m, int col, int cols, int *off, int *width);
void p415_close_rect(const P415Metrics *m, int px, int py,
                     int *x, int *y, int *w, int *h);
int p415_scroll_limit(const P415Metrics *m);
int p415_section_table_rows(const P415Section *sec);

/* P4.16 chest table column proportions (in percent of table width), identical
 * in rendering and hit testing: 31% drop, 15% quantity, 24% skill, 15%
 * condition, 15% mark-open. */
void p415_chest_col_span(const P415Metrics *m, int col, int *off, int *width);

/* One clickable mark-open cell per visible chest table.  The rectangle covers
 * the merged column-4 body cell (all drop rows); rects use the same popup-local
 * coordinates as map taps.  Callers must also require the rect to be fully
 * inside the popup's visible content clip (scrolling can hide it). */
typedef struct {
    int entry_id;
    int pid;
    int x, y, w, h;
} P415ChestButton;
int p415_chest_button_layout(int px, int py, int scroll_off,
                             const P415Metrics *m, const P415Section *sections, int n,
                             const P415Summary *sum, P415ChestButton *out, int max);

/* One row per audited source drop (max P415_CHEST_MAX_ROWS, currently 8, data
 * maximum 6).  Returns row count (0 when the record has no drops). */
int p415_chest_rows(int entry_id, P415ChestRow *rows, int max_rows);

#endif
