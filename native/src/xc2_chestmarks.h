/* P4.16 versioned chest-mark lookup table (read-only package resource).
 * Manual values stay in host runtime flags; this table only maps the stable
 * chest-entry keys to never-reused slots. */
#ifndef XC2_CHESTMARKS_H
#define XC2_CHESTMARKS_H

#include <stdint.h>
#include <stddef.h>

#define XCM_WORDS 67
#define XCM_BITS 31
#define XCM_SLOTS 2048
#define XCM_MAP_PATH "file:map-enhancement/chest-marks.bin"
#define XCM_MAX_BYTES (64u + 2048u * 48u)

struct EdenDsmodHostApi;

void xcm_tick_begin(const struct EdenDsmodHostApi *host);
void xcm_worker_begin(const struct EdenDsmodHostApi *host);
int xcm_table_count(void);
int xcm_table_ok(void);
int xcm_lookup(const char *map_id, int floor, int pid, int entry_id);
int xcm_at(int slot, const char **map_id, int *floor, int *pid, int *entry_id);

#endif
