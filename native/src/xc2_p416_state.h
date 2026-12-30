/* P4.16/P4.17 map-state helpers: versioned chest-entry slots, manual-open bits
 * and the offline marker layout used by the split view.  Offline data only;
 * no guest access, player position or runtime coordinates. */
#ifndef XC2_P416_STATE_H
#define XC2_P416_STATE_H

#include <stdint.h>
#include <stddef.h>
#include "xc2_model.h"

/* Build/return the frozen chest-entry table using the calling thread's xm context. */
int xc2_chest_index_ensure(void);
int xc2_chest_index_count(void);
/* slot -> canonical identity fields; returns 1 when the slot exists. */
int xc2_chest_at(int slot, const char **map_id, int *floor, int *pid, int *entry_id);
/* One chest entry identity: map_id + floor + point_id (+ entry_id only when a
 * point holds more than one chest table).  Returns -1 when absent. */
int xc2_chest_lookup(const char *map_id, int floor, int pid, int entry_id);
int xc2_chest_slot_open(const uint32_t *bits, int slot);
void xc2_chest_slot_set(uint32_t *bits, int slot, int open);
/* True only when every chest ENTRY at this point is manually opened. */
int xc2_chest_point_all_open(int map, const uint32_t *bits, int floor, int pid);

/* P4.17 split view: every visible OFFLINE point gets one independent marker.
 * x/y are the source percent coordinates; ix/iy are deterministic 2x-picture
 * coordinates.  When two visible points would collide, later pid order gets
 * a stable display-only offset on a minimum-separation lattice.  The layout
 * is a pure function of (map, view width, filter, offline coordinates, pid),
 * shared by rendering and hit testing; no position is ever persisted. */
#define XC2_P417_MARKER_MIN_SEP 58
#define XC2_P417_MAX_MARKERS 1024
typedef struct {
    int pid;
    int category;
    float x, y;
    int ix, iy;
} Xc2IndependentMarker;
int xc2_independent_markers(int map, int view_w, const XmMapFilter *filter,
                            Xc2IndependentMarker *out, int max);

#endif
