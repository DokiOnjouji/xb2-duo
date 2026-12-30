/* P4.16/P4.17 offline map-state helpers.  Chest slots come from the versioned
 * package lookup table (chest-marks.bin), never from a freshly sorted index:
 * rebuilding the index cannot silently move a persisted bit to another chest.
 * The split-view marker layout uses only offline percentage coordinates.
 * No game memory, save, player position or runtime coordinate access. */
#include "xc2_p416_state.h"
#include "xc2_app.h"
#include "xc2_chestmarks.h"

extern int strcmp(const char *a, const char *b);
extern size_t strlen(const char *s);
extern void *memcpy(void *dst, const void *src, size_t n);

int xc2_chest_index_ensure(void) {
    return xcm_table_count();
}

int xc2_chest_index_count(void) {
    return xcm_table_count();
}

int xc2_chest_at(int slot, const char **map_id, int *floor, int *pid, int *entry_id) {
    return xcm_at(slot, map_id, floor, pid, entry_id);
}

int xc2_chest_lookup(const char *map_id, int floor, int pid, int entry_id) {
    return xcm_lookup(map_id, floor, pid, entry_id);
}

int xc2_chest_slot_open(const uint32_t *bits, int slot) {
    if (!bits || slot < 0 || slot >= XC2_P416_CHEST_MAX_SLOTS) return 0;
    int chunk = slot / XC2_P416_CHEST_BITS;
    int bit = slot % XC2_P416_CHEST_BITS;
    if (chunk < 0 || chunk >= XC2_P416_CHEST_CHUNKS) return 0;
    return (bits[chunk] >> bit) & 1u;
}

void xc2_chest_slot_set(uint32_t *bits, int slot, int open) {
    if (!bits || slot < 0 || slot >= XC2_P416_CHEST_MAX_SLOTS) return;
    int chunk = slot / XC2_P416_CHEST_BITS;
    int bit = slot % XC2_P416_CHEST_BITS;
    if (chunk < 0 || chunk >= XC2_P416_CHEST_CHUNKS) return;
    uint32_t m = 1u << bit;
    if (open) bits[chunk] |= m;
    else bits[chunk] &= ~m;
}

int xc2_chest_point_all_open(int map, const uint32_t *bits, int floor, int pid) {
    const char *mid = xm_map_key(map);
    if (!mid || !bits) return 0;
    int cids[32];
    int nc = xm_point_chest_entries(map, pid, cids, 32);
    if (nc <= 0) return 0;
    for (int k = 0; k < nc && k < 32; ++k) {
        int slot = xc2_chest_lookup(mid, floor, pid, cids[k]);
        if (slot < 0 || !xc2_chest_slot_open(bits, slot)) return 0;
    }
    return 1;
}

static int marker_near_previous(const Xc2IndependentMarker *markers, int n,
                                int px, int py, long long sep2) {
    for (int j = 0; j < n; ++j) {
        long long dx = (long long)px - (long long)markers[j].ix;
        long long dy = (long long)py - (long long)markers[j].iy;
        if (dx * dx + dy * dy < sep2) return 1;
    }
    return 0;
}

int xc2_independent_markers(int map, int view_w, const XmMapFilter *filter,
                            Xc2IndependentMarker *out, int max) {
    if (!out || max <= 0 || !filter) return 0;
    int mw = xm_map_width(map), mh = xm_map_height(map);
    Xc2RectI cr;
    map_content_rect(view_w, mw, mh, &cr);
    int n = xm_map_point_count_ex(map, filter);
    int got = 0;
    for (int i = 0; i < n && got < max; ++i) {
        Xc2PointInfo p;
        if (!xm_map_point_filtered_ex(map, filter, i, &p)) continue;
        out[got].pid = p.pid;
        out[got].category = p.category;
        out[got].x = p.x;
        out[got].y = p.y;
        map_pct_to_img(view_w, mw, mh, p.x, p.y, &out[got].ix, &out[got].iy);
        ++got;
    }
    for (int i = 1; i < got; ++i) {
        Xc2IndependentMarker cur = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].pid > cur.pid) {
            out[j + 1] = out[j];
            --j;
        }
        out[j + 1] = cur;
    }
    const int sep = XC2_P417_MARKER_MIN_SEP;
    const long long sep2 = (long long)sep * (long long)sep;
    const int left = cr.x + 20, right = cr.x + cr.w - 20;
    const int top = cr.y + 20, bottom = cr.y + cr.h - 20;
    for (int i = 0; i < got; ++i) {
        int bx = out[i].ix, by = out[i].iy;
        int placed = 0;
        for (int ring = 0; ring <= 14 && !placed; ++ring) {
            int slots = ring == 0 ? 1 : 8 * ring;
            for (int k = 0; k < slots; ++k) {
                int ox = 0, oy = 0;
                if (ring > 0) {
                    int side = k / (2 * ring);
                    int pos = k % (2 * ring);
                    if (side == 0) { ox = -ring + pos; oy = -ring; }
                    else if (side == 1) { ox = ring; oy = -ring + pos; }
                    else if (side == 2) { ox = ring - 1 - pos; oy = ring; }
                    else { ox = -ring; oy = ring - 1 - pos; }
                }
                int px = bx + ox * sep, py = by + oy * sep;
                if (px < left || px > right || py < top || py > bottom) continue;
                if (marker_near_previous(out, i, px, py, sep2)) continue;
                out[i].ix = px;
                out[i].iy = py;
                placed = 1;
                break;
            }
        }
        if (!placed) {
            out[i].ix = bx;
            out[i].iy = by;
        }
    }
    return got;
}
