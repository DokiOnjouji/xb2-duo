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

typedef struct {
    int id;
    int bucket;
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

#endif
