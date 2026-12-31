/* XC2-Duo P4.3 read-only local documentation browse index.
 *
 * Runtime file: file:local-enhancement/doc-index.bin.  The file is produced by
 * tools/p43_docs_index.py from the current xc2-local embedded database.  It
 * stores only strings already present in the local database plus the fixed UI
 * bucket labels; no game memory, network or write callback is involved.
 */
#ifndef XC2_P4DOCS_H
#define XC2_P4DOCS_H

#include <stdint.h>
#include <stddef.h>

struct EdenDsmodHostApi;

#define P4D_BUCKET_COUNT 13
#define P4D_MAX_BYTES (2u * 1024u * 1024u)
#define P4D_SALVAGE_MAX_BYTES (512u * 1024u)

typedef struct {
    int id;
    int bucket;
    int filter;       /* source bucket filter index (bucket 6: 1=物品, 2=武器) */
    const char *name; /* borrowed from the loaded index */
    const char *sub;
    const char *area;
} P4dEntry;

/* Safe to call from tick and asset-worker init; loads once. */
void p4d_begin(const struct EdenDsmodHostApi *host);
int p4d_state(void); /* 1 valid, 0 not loaded, -1 invalid/missing */
int p4d_record_count(void);
int p4d_bucket_count(void);
int p4d_bucket_total(int bucket);
const char *p4d_bucket_name(int bucket);
int p4d_filter_count(int bucket);
const char *p4d_filter_label(int bucket, int filter);
int p4d_filter_total(int bucket, int filter);
int p4d_list_total(int bucket, int filter);
/* Usually filter 0 = all.  For bucket 1 (blades) filter 0 is the 57-entry
 * main roster (groups 1..5); filter 6 is the 61-page ring appendix. */
int p4d_list_page(int bucket, int filter, int offset, int limit, P4dEntry *out, int *total);
int p4d_entry_info(int id, P4dEntry *out);

/* P4.18 documentation-only facets (buckets 2=敌人, 5=NPC).
 * Areas come from the existing index records' `area` value; empty is the last
 * "未标注地区" group.  Order is count-descending, stable by source order, with
 * the unlabelled group last.  Enemy kind: 0=普通(非稀有), 1=稀有(源 sub=珍稀种).
 * NPC has one kind (0).  These APIs never read or alter map filters/state. */
int p4d_area_group_count(int bucket);
const char *p4d_area_group_name(int bucket, int group);
int p4d_area_group_total(int bucket, int group);
int p4d_area_group_kind_total(int bucket, int group, int kind);
int p4d_area_list_total(int bucket, int group, int kind);
int p4d_area_list_page(int bucket, int group, int kind, int offset, int limit,
                       P4dEntry *out, int *total);

/* P4.18 Phase 1 category facets from the existing visible `sub` values:
 * flower parts (bucket 12, filter 0), items (bucket 6, filter 1) and
 * weapons (bucket 6, filter 2).  Empty sub is its own "未标注" group.
 * Groups are count-descending, stable by source record order.  group == -1
 * means all records of the bucket/filter.  No new record format is used. */
int p4d_cat_group_count(int bucket, int filter);
const char *p4d_cat_group_name(int bucket, int filter, int group);
int p4d_cat_group_total(int bucket, int filter, int group);
int p4d_cat_list_total(int bucket, int filter, int group);
int p4d_cat_list_page(int bucket, int filter, int group, int offset, int limit,
                      P4dEntry *out, int *total);

/* P4.18 salvage tables: a separate read-only resource produced from the local
 * database `salvage` field.  Every page is one source table; source order and
 * cell text are preserved.  The table has 2, 4 or 6 columns. */
typedef struct {
    const char *weather;
    const char *keys;
    const char *bottle;
    const char *title;
    int rows;
    int cols;
    int first_cell;
} P4dSalvagePage;

int p4d_salvage_state(void); /* 1 valid, 0 not loaded, -1 invalid/missing */
int p4d_salvage_page_count(int entry_id);
int p4d_salvage_page(int entry_id, int page_index, P4dSalvagePage *out);
const char *p4d_salvage_cell(const P4dSalvagePage *page, int row, int col);

#endif
