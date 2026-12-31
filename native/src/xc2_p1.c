/* XC2-Duo P2.3 JP experimental Companion module (0.5.0).
 *
 * Inherits the P2 map/handbook/search/follow UI.  The only live source is the
 * build-gated JP 3.0.1 read-only reader from P2.2, restricted to the measured
 * map number 3 and two small evidence windows.  No writes/guest calls, no
 * save/texture/network access; package data is read through file: only.
 *
 * State lives on the tick thread (sample/on_action). Every image key encodes an immutable view
 * spec as hex, so load_image on the asset worker only needs the key + read-only data/font APIs.
 */
#include <stdint.h>
#include <stddef.h>

#include "dsmod_module_abi.h"
#include "dsmod_module_extensions.h"
#include "xc2_app.h"
#include "xc2_p4map.h"
#include "xc2_p4local.h"
#include "xc2_p4docs.h"
#include "xc2_p415_popup.h"
#include "xc2_docs18.h"
#include "xc2_follow.h"
#include "xc2_p23_locator.h"
#include "xc2_p23_reader.h"
#include "xc2_target.h"

extern void *memcpy(void *dst, const void *src, size_t n);
extern void *memset(void *dst, int c, size_t n);
extern int memcmp(const void *a, const void *b, size_t n);
extern size_t strlen(const char *s);
extern int snprintf(char *buf, size_t n, const char *fmt, ...);
extern int strcmp(const char *a, const char *b);

static const uint8_t kBuildPrefixBytes[8] = {XC2_BUILD_PREFIX_BYTES};

#define STACK_MAX 16

typedef struct {
    int screen;
    int tab;
} Frame;

typedef struct {
    int enabled, paused;
    int raw_map_ok, raw_map, raw_pos_ok, raw_flags, cache_agree;
    int classify, candidate, reason;
    int raw_xm, raw_ym, raw_zm;
    int marker_valid, marker_map, marker_xm, marker_ym;
    int follow_reason, follow_location_valid, follow_pending, follow_pause, follow_sources;
} P23Display;

typedef struct {
    int ready;
    int screen, tab, rev;
    int edition, region, floor, filter;
    int enemy_mask, collect_mask;
    int dd_group;
    int popup_kind;          /* 0 closed, 2 unified table popup (single and multi) */
    int popup_pid;           /* retired single-point popup pid, -1 */
    int popup_cx, popup_cy;  /* multi-entry popup hit cell (0..15), -1 closed */
    int popup_off;           /* overflow-only vertical fallback offset (pixels) */
    int popup_xoff;          /* retired horizontal offset, always 0 */
    int popup_grid;          /* P4.16 grid that owns popup_cx/cy */
    int popup_chest_idx;     /* P4.16 selected chest table in a multi-chest popup */
    int live_bucket;         /* P4.17 cluster mode: 0 aggregate, 1 split */
    int zoom_snap_wait;      /* ticks to ignore stale host zoom while home snaps */
    int view_zoom_valid;
    double last_view_zoom;
    int recluster_count;
    int chest_loaded, chest_apply_chunk;
    uint32_t chest_apply_bits;
    uint32_t chest_bits[XC2_P416_CHEST_CHUNKS];
    uint8_t chest_dirty[XC2_P416_CHEST_CHUNKS];
    int map_off, map_pid;
    int book_edition, book_group, book_off;
    char query[64];
    int detail_id, detail_tab, detail_tab_off, detail_page, detail_raw, detail_reveal, detail_from,
        detail_img;
    int doc_bucket, doc_filter, doc_off;
    int doc_area, doc_tab, doc_area_off;
    int doc_chest_kind, doc_chest_map, doc_chest_cx, doc_chest_cy;
    int doc_chest_sel_pid, doc_chest_sel_id;
    int doc_map_mode, doc_target_id, doc_map_ed, doc_map, doc_map_off;
    int doc_cat, doc_cat_off;
    int doc_point_kind, doc_point_map, doc_point_pid, doc_point_off;
    int detail_from_map;
    int ui_w;
    char input[64];
    int input_target;
    int picker_edition;
    int floor_off;
    double home_z, home_cx, home_cy;
    int reset_token;
    double saved_z, saved_cx, saved_cy;
    int saved_valid;
    double obs_z, obs_px, obs_py;
    int obs_valid;
    /* P2-B follow policy state (opaque storage owned by this instance) */
    xcf_state follow;
    int follow_ready;
    xcf_map_spec follow_maps[P23_CANDIDATE_COUNT];
    int p23_map_id[P23_CANDIDATE_COUNT];
    int p23_enabled, p23_paused;
    int p23_sticky_cand; /* last confirmed candidate window: keeps the point on-window */
    X23Reading raw;
    uint64_t p23_seq;
    int p23_raw_map_ok, p23_raw_pos_ok, p23_raw_flags, p23_cache_agree;
    int p23_classify, p23_candidate;
    int p23_load_seen, p23_gate_last;
    int p23_page_logged, p23_resume_watch;
    uint32_t p23_last_jump_id;
    uint64_t last_now_ns;
    P23Display p23d;
    int p23d_init;
    uint64_t p23d_ns;
    int display_commits;
    char last_ui_key[2048], last_map_key[2048], last_hint_key[2048];
    int ui_keys_emitted, map_keys_emitted, hint_keys_emitted;
    /* P4.3 direct basemap-change gate.  Active only while experimental follow is
     * enabled and this page is reading the live source. */
    int p4_wait, p4_wait_target, p4_wait_frames, p4_wait_reason;
    int p4_wait_raw, p4_wait_cand;
    uint64_t p4_wait_since_ns;
    uint32_t p4_wait_jump;
    int p4_last_raw_ok, p4_last_raw;
    int p4_last_load_ok;
    uint32_t p4_last_jump_id;
    uint64_t p4_manual_hold_until_ns;
    int p4_clears, p4_confirms, p4_confirmed_target;
    Frame stack[STACK_MAX];
    int stack_n;
} State;

static State g;
static EdenDsmodHostApi g_host_copy;
static int g_host_copy_ok;

/* Immutable key wire layouts (all int32 + fixed char arrays; hex encoded into image keys). */
typedef struct {
    int32_t rev, screen, tab, edition, region, floor, filter;
    int32_t enemy_mask, collect_mask, dd_group;
    int32_t popup_kind, popup_pid, popup_cx, popup_cy, popup_off, popup_xoff;
    int32_t map_off, map_pid;
    int32_t book_edition, book_group, book_off;
    char query[64];
    int32_t detail_id, detail_tab, detail_tab_off, detail_page, detail_raw, detail_reveal,
        detail_from, detail_img;
    int32_t doc_bucket, doc_filter, doc_off;
    int32_t doc_area, doc_tab, doc_area_off;
    int32_t doc_chest_kind, doc_chest_map, doc_chest_cx, doc_chest_cy;
    int32_t doc_chest_sel_pid, doc_chest_sel_id;
    uint32_t doc_chest_open_bits;
    int32_t doc_chest_mark_enabled;
    int32_t doc_map_mode, doc_target_id, doc_map_ed, doc_map, doc_map_off;
    int32_t doc_cat, doc_cat_off;
    int32_t doc_point_kind, doc_point_map, doc_point_pid, doc_point_off;
    int32_t detail_from_map;
    int32_t manual_saved;
    int32_t ui_w, p4_wait;
    char input[64];
    int32_t input_target, picker_edition, floor_off;
    int32_t follow_ready, follow_reason, follow_location_valid, follow_pending, follow_pause,
        follow_sources;
    int32_t p23_enabled, p23_paused;
    int32_t p23_raw_map_ok, p23_raw_map, p23_raw_pos_ok, p23_raw_flags, p23_cache_agree;
    int32_t p23_classify, p23_candidate, p23_reason;
    int32_t p23_raw_xm, p23_raw_ym, p23_raw_zm;
    int32_t p23_marker_valid, p23_marker_map, p23_marker_xm, p23_marker_ym;
} Xc2Wire;

typedef struct {
    int32_t rev, edition, region, floor, filter;
    int32_t enemy_mask, collect_mask, dd_group, popup_pid;
    int32_t popup_kind, popup_cx, popup_cy, popup_off, popup_xoff;
    int32_t map_pid;
    int32_t p23_enabled, p23_paused, p23_reason;
    int32_t p23_marker_valid, p23_marker_map, p23_marker_xm, p23_marker_ym;
    int32_t p4_wait, ui_w;
    int32_t popup_grid, popup_chest_idx, zoom_bucket, manual_saved;
    uint32_t chest_bits[XC2_P416_CHEST_CHUNKS];
} Xc2MapWire;

/* Output buffers: load_image runs on the single host asset worker (serialized) and the sink
 * copies pixels before returning; sample/on_action never touch these buffers. */
static uint8_t g_ui_buf[XC2_MAX_W * XC2_H * 4];
static uint8_t g_map_buf[XC2_MAP_MAX_IMG_W * XC2_MAP_IMG_H * 4];
static uint8_t g_hint_buf[XC2_MAP_MAX_W * XC2_MAP_H * 4];
static char g_doc_action[XC2_DOC_CAP];

/* --------------------------------------------------------------------------------------------- */
static int str_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    return strcmp(a, b) == 0;
}

static XmMapFilter map_filter_ctx(const State *s) {
    XmMapFilter f;
    f.filter = s->filter;
    f.enemy_mask = (uint32_t)s->enemy_mask;
    f.collect_mask = (uint32_t)s->collect_mask;
    return f;
}

/* clamp_i kept for symmetry with clamp_d; not used on the tick thread. */
static double clamp_d(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
static double abs_d(double v) { return v < 0 ? -v : v; }

static char upper_hex(char c) {
    if (c >= 'a' && c <= 'f') return (char)(c - 'a' + 'A');
    return c;
}
static int is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static void hex_encode(const uint8_t *src, size_t n, char *out) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) {
        out[2 * i] = digits[src[i] >> 4];
        out[2 * i + 1] = digits[src[i] & 15];
    }
    out[2 * n] = 0;
}
static int hex_decode(const char *s, size_t n, uint8_t *out) {
    if (n % 2 != 0) return 0;
    for (size_t i = 0; i < n / 2; ++i) {
        int a = hexval(s[2 * i]), b = hexval(s[2 * i + 1]);
        if (a < 0 || b < 0) return 0;
        out[i] = (uint8_t)((a << 4) | b);
    }
    return 1;
}

static void spec_to_wire(const Xc2Spec *sp, Xc2Wire *w) {
    memset(w, 0, sizeof(*w));
    /* Image keys are content-addressed: every rendered field is in the wire except rev, so
     * returning to an earlier screen/state reuses the host's cached picture (no blank while
     * re-loading) and an action that changes nothing does not force a re-render. */
    w->rev = 0;
    w->screen = sp->screen;
    w->tab = sp->tab;
    w->edition = sp->edition;
    w->region = sp->region;
    w->floor = sp->floor;
    w->filter = sp->filter;
    w->enemy_mask = sp->enemy_mask;
    w->collect_mask = sp->collect_mask;
    w->dd_group = sp->dd_group;
    w->popup_kind = sp->popup_kind;
    w->popup_pid = sp->popup_pid;
    w->popup_cx = sp->popup_cx;
    w->popup_cy = sp->popup_cy;
    w->popup_off = sp->popup_off;
    w->popup_xoff = sp->popup_xoff;
    w->map_off = sp->map_off;
    w->map_pid = sp->map_pid;
    w->book_edition = sp->book_edition;
    w->book_group = sp->book_group;
    w->book_off = sp->book_off;
    memcpy(w->query, sp->query, sizeof(w->query));
    w->detail_id = sp->detail_id;
    w->detail_tab = sp->detail_tab;
    w->detail_tab_off = sp->detail_tab_off;
    w->detail_page = sp->detail_page;
    w->detail_raw = sp->detail_raw;
    w->detail_reveal = sp->detail_reveal;
    w->detail_from = sp->detail_from;
    w->detail_img = sp->detail_img;
    w->doc_bucket = sp->doc_bucket;
    w->doc_filter = sp->doc_filter;
    w->doc_off = sp->doc_off;
    w->doc_area = sp->doc_area;
    w->doc_tab = sp->doc_tab;
    w->doc_area_off = sp->doc_area_off;
    w->doc_chest_kind = sp->doc_chest_kind;
    w->doc_chest_map = sp->doc_chest_map;
    w->doc_chest_cx = sp->doc_chest_cx;
    w->doc_chest_cy = sp->doc_chest_cy;
    w->doc_chest_sel_pid = sp->doc_chest_sel_pid;
    w->doc_chest_sel_id = sp->doc_chest_sel_id;
    w->doc_chest_open_bits = sp->doc_chest_open_bits;
    w->doc_chest_mark_enabled = sp->doc_chest_mark_enabled;
    w->doc_map_mode = sp->doc_map_mode;
    w->doc_target_id = sp->doc_target_id;
    w->doc_map_ed = sp->doc_map_ed;
    w->doc_map = sp->doc_map;
    w->doc_map_off = sp->doc_map_off;
    w->doc_cat = sp->doc_cat;
    w->doc_cat_off = sp->doc_cat_off;
    w->doc_point_kind = sp->doc_point_kind;
    w->doc_point_map = sp->doc_point_map;
    w->doc_point_pid = sp->doc_point_pid;
    w->doc_point_off = sp->doc_point_off;
    w->detail_from_map = sp->detail_from_map;
    w->manual_saved = sp->manual_saved;
    w->ui_w = sp->ui_w;
    w->p4_wait = sp->p4_wait;
    memcpy(w->input, sp->input, sizeof(w->input));
    w->input_target = sp->input_target;
    w->picker_edition = sp->picker_edition;
    w->floor_off = sp->floor_off;
    w->follow_ready = sp->follow_ready;
    w->follow_reason = sp->follow_reason;
    w->follow_location_valid = sp->follow_location_valid;
    w->follow_pending = sp->follow_pending;
    w->follow_pause = sp->follow_pause;
    w->follow_sources = sp->follow_sources;
    w->p23_enabled = sp->p23_enabled;
    w->p23_paused = sp->p23_paused;
    w->p23_raw_map_ok = sp->p23_raw_map_ok;
    w->p23_raw_map = sp->p23_raw_map;
    w->p23_raw_pos_ok = sp->p23_raw_pos_ok;
    w->p23_raw_flags = sp->p23_raw_flags;
    w->p23_cache_agree = sp->p23_cache_agree;
    w->p23_classify = sp->p23_classify;
    w->p23_candidate = sp->p23_candidate;
    w->p23_reason = sp->p23_reason;
    w->p23_raw_xm = sp->p23_raw_xm;
    w->p23_raw_ym = sp->p23_raw_ym;
    w->p23_raw_zm = sp->p23_raw_zm;
    w->p23_marker_valid = sp->p23_marker_valid;
    w->p23_marker_map = sp->p23_marker_map;
    w->p23_marker_xm = sp->p23_marker_xm;
    w->p23_marker_ym = sp->p23_marker_ym;
}
static void wire_to_spec(const Xc2Wire *w, Xc2Spec *sp) {
    memset(sp, 0, sizeof(*sp));
    sp->rev = w->rev;
    sp->screen = w->screen;
    sp->tab = w->tab;
    sp->edition = w->edition;
    sp->region = w->region;
    sp->floor = w->floor;
    sp->filter = w->filter;
    sp->enemy_mask = w->enemy_mask;
    sp->collect_mask = w->collect_mask;
    sp->dd_group = w->dd_group;
    sp->popup_kind = w->popup_kind;
    sp->popup_pid = w->popup_pid;
    sp->popup_cx = w->popup_cx;
    sp->popup_cy = w->popup_cy;
    sp->popup_off = w->popup_off;
    sp->popup_xoff = w->popup_xoff;
    sp->map_off = w->map_off;
    sp->map_pid = w->map_pid;
    sp->book_edition = w->book_edition;
    sp->book_group = w->book_group;
    sp->book_off = w->book_off;
    memcpy(sp->query, w->query, sizeof(sp->query));
    sp->query[63] = 0;
    sp->detail_id = w->detail_id;
    sp->detail_tab = w->detail_tab;
    sp->detail_tab_off = w->detail_tab_off;
    sp->detail_page = w->detail_page;
    sp->detail_raw = w->detail_raw;
    sp->detail_reveal = w->detail_reveal;
    sp->detail_from = w->detail_from;
    sp->detail_img = w->detail_img;
    sp->doc_bucket = w->doc_bucket;
    sp->doc_filter = w->doc_filter;
    sp->doc_off = w->doc_off;
    sp->doc_area = w->doc_area;
    sp->doc_tab = w->doc_tab;
    sp->doc_area_off = w->doc_area_off;
    sp->doc_chest_kind = w->doc_chest_kind;
    sp->doc_chest_map = w->doc_chest_map;
    sp->doc_chest_cx = w->doc_chest_cx;
    sp->doc_chest_cy = w->doc_chest_cy;
    sp->doc_chest_sel_pid = w->doc_chest_sel_pid;
    sp->doc_chest_sel_id = w->doc_chest_sel_id;
    sp->doc_chest_open_bits = w->doc_chest_open_bits;
    sp->doc_chest_mark_enabled = w->doc_chest_mark_enabled;
    sp->doc_map_mode = w->doc_map_mode;
    sp->doc_target_id = w->doc_target_id;
    sp->doc_map_ed = w->doc_map_ed;
    sp->doc_map = w->doc_map;
    sp->doc_map_off = w->doc_map_off;
    sp->doc_cat = w->doc_cat;
    sp->doc_cat_off = w->doc_cat_off;
    sp->doc_point_kind = w->doc_point_kind;
    sp->doc_point_map = w->doc_point_map;
    sp->doc_point_pid = w->doc_point_pid;
    sp->doc_point_off = w->doc_point_off;
    sp->detail_from_map = w->detail_from_map;
    sp->manual_saved = w->manual_saved;
    sp->ui_w = w->ui_w;
    sp->p4_wait = w->p4_wait;
    memcpy(sp->input, w->input, sizeof(sp->input));
    sp->input[63] = 0;
    sp->input_target = w->input_target;
    sp->picker_edition = w->picker_edition;
    sp->floor_off = w->floor_off;
    sp->follow_ready = w->follow_ready;
    sp->follow_reason = w->follow_reason;
    sp->follow_location_valid = w->follow_location_valid;
    sp->follow_pending = w->follow_pending;
    sp->follow_pause = w->follow_pause;
    sp->follow_sources = w->follow_sources;
    sp->p23_enabled = w->p23_enabled;
    sp->p23_paused = w->p23_paused;
    sp->p23_raw_map_ok = w->p23_raw_map_ok;
    sp->p23_raw_map = w->p23_raw_map;
    sp->p23_raw_pos_ok = w->p23_raw_pos_ok;
    sp->p23_raw_flags = w->p23_raw_flags;
    sp->p23_cache_agree = w->p23_cache_agree;
    sp->p23_classify = w->p23_classify;
    sp->p23_candidate = w->p23_candidate;
    sp->p23_reason = w->p23_reason;
    sp->p23_raw_xm = w->p23_raw_xm;
    sp->p23_raw_ym = w->p23_raw_ym;
    sp->p23_raw_zm = w->p23_raw_zm;
    sp->p23_marker_valid = w->p23_marker_valid;
    sp->p23_marker_map = w->p23_marker_map;
    sp->p23_marker_xm = w->p23_marker_xm;
    sp->p23_marker_ym = w->p23_marker_ym;
}

static int chest_is_saved(const State *s);

/* Content-addressed UI snapshots need the docs-side chest popup to repaint
 * immediately when one of its chest states or the save handshake changes.
 * Bit i belongs to the i-th chest row of the current docs cluster (kind=1) or
 * bit 0 to the selected detail chest (kind=2). */
static uint32_t doc_chest_open_bits(const State *s) {
    uint32_t bits = 0;
    if (!s || s->doc_chest_map < 0) return 0;
    const char *key = xm_map_key(s->doc_chest_map);
    int floor = xm_map_floor(s->doc_chest_map);
    if (!key || !key[0]) return 0;
    if (s->doc_chest_kind == 1) {
        D18ChestRef refs[D18_MAX_CLUSTER_CHESTS];
        int n = d18_chest_cluster(s->doc_chest_map, s->doc_chest_cx, s->doc_chest_cy,
                                  refs, D18_MAX_CLUSTER_CHESTS);
        if (n > 32) n = 32;
        for (int i = 0; i < n; ++i) {
            int slot = xc2_chest_lookup(key, floor, refs[i].pid, refs[i].entry_id);
            if (slot >= 0 && xc2_chest_slot_open(s->chest_bits, slot)) bits |= (1u << i);
        }
    } else if (s->doc_chest_kind == 2) {
        int slot = xc2_chest_lookup(key, floor, s->doc_chest_sel_pid, s->doc_chest_sel_id);
        if (slot >= 0 && xc2_chest_slot_open(s->chest_bits, slot)) bits |= 1u;
    }
    return bits;
}

static void state_to_spec(const State *s, Xc2Spec *sp) {
    memset(sp, 0, sizeof(*sp));
    sp->rev = s->rev;
    sp->screen = s->screen;
    sp->tab = s->tab;
    sp->edition = s->edition;
    sp->region = s->region;
    sp->floor = s->floor;
    sp->filter = s->filter;
    sp->enemy_mask = s->enemy_mask;
    sp->collect_mask = s->collect_mask;
    sp->dd_group = s->dd_group;
    sp->popup_kind = s->popup_kind;
    sp->popup_pid = s->popup_pid;
    sp->popup_cx = s->popup_cx;
    sp->popup_cy = s->popup_cy;
    sp->popup_off = s->popup_off;
    sp->popup_xoff = s->popup_xoff;
    sp->popup_grid = s->popup_grid;
    sp->popup_chest_idx = s->popup_chest_idx;
    sp->zoom_bucket = s->live_bucket;
    sp->manual_saved = chest_is_saved(s);
    sp->map_off = s->map_off;
    sp->map_pid = s->map_pid;
    sp->book_edition = s->book_edition;
    sp->book_group = s->book_group;
    sp->book_off = s->book_off;
    memcpy(sp->query, s->query, sizeof(sp->query));
    sp->detail_id = s->detail_id;
    sp->detail_tab = s->detail_tab;
    sp->detail_tab_off = s->detail_tab_off;
    sp->detail_page = s->detail_page;
    sp->detail_raw = s->detail_raw;
    sp->detail_reveal = s->detail_reveal;
    sp->detail_from = s->detail_from;
    sp->detail_img = s->detail_img;
    sp->doc_bucket = s->doc_bucket;
    sp->doc_filter = s->doc_filter;
    sp->doc_off = s->doc_off;
    sp->doc_area = s->doc_area;
    sp->doc_tab = s->doc_tab;
    sp->doc_area_off = s->doc_area_off;
    sp->doc_chest_kind = s->doc_chest_kind;
    sp->doc_chest_map = s->doc_chest_map;
    sp->doc_chest_cx = s->doc_chest_cx;
    sp->doc_chest_cy = s->doc_chest_cy;
    sp->doc_chest_sel_pid = s->doc_chest_sel_pid;
    sp->doc_chest_sel_id = s->doc_chest_sel_id;
    sp->doc_chest_open_bits = doc_chest_open_bits(s);
    sp->doc_chest_mark_enabled = 0;
    if (s->doc_chest_kind == 2 && s->doc_chest_sel_id > 0 && s->doc_chest_map >= 0) {
        const char *key = xm_map_key(s->doc_chest_map);
        if (key && key[0] &&
            xc2_chest_lookup(key, xm_map_floor(s->doc_chest_map),
                             s->doc_chest_sel_pid, s->doc_chest_sel_id) >= 0)
            sp->doc_chest_mark_enabled = 1;
    }
    sp->doc_map_mode = s->doc_map_mode;
    sp->doc_target_id = s->doc_target_id;
    sp->doc_map_ed = s->doc_map_ed;
    sp->doc_map = s->doc_map;
    sp->doc_map_off = s->doc_map_off;
    sp->doc_cat = s->doc_cat;
    sp->doc_cat_off = s->doc_cat_off;
    sp->doc_point_kind = s->doc_point_kind;
    sp->doc_point_map = s->doc_point_map;
    sp->doc_point_pid = s->doc_point_pid;
    sp->doc_point_off = s->doc_point_off;
    sp->detail_from_map = s->detail_from_map;
    sp->ui_w = s->ui_w;
    sp->p4_wait = s->p4_wait;
    memcpy(sp->input, s->input, sizeof(sp->input));
    sp->input_target = s->input_target;
    sp->picker_edition = s->picker_edition;
    sp->floor_off = s->floor_off;
    sp->follow_ready = s->follow_ready;
    sp->follow_reason = s->p23d.follow_reason;
    sp->follow_location_valid = s->p23d.follow_location_valid;
    sp->follow_pending = s->p23d.follow_pending;
    sp->follow_pause = s->p23d.follow_pause;
    sp->follow_sources = s->p23d.follow_sources;
    sp->p23_enabled = s->p23d.enabled;
    sp->p23_paused = s->p23d.paused;
    sp->p23_raw_map_ok = s->p23d.raw_map_ok;
    sp->p23_raw_map = s->p23d.raw_map;
    sp->p23_raw_pos_ok = s->p23d.raw_pos_ok;
    sp->p23_raw_flags = s->p23d.raw_flags;
    sp->p23_cache_agree = s->p23d.cache_agree;
    sp->p23_classify = s->p23d.classify;
    sp->p23_candidate = s->p23d.candidate;
    sp->p23_reason = s->p23d.reason;
    sp->p23_raw_xm = s->p23d.raw_xm;
    sp->p23_raw_ym = s->p23d.raw_ym;
    sp->p23_raw_zm = s->p23d.raw_zm;
    sp->p23_marker_valid = s->p23d.marker_valid;
    sp->p23_marker_map = s->p23d.marker_map;
    sp->p23_marker_xm = s->p23d.marker_xm;
    sp->p23_marker_ym = s->p23d.marker_ym;
}

static int chest_is_saved(const State *s) {
    if (!s || !s->chest_loaded || s->chest_apply_chunk >= 0) return 0;
    for (int i = 0; i < XC2_P416_CHEST_CHUNKS; ++i)
        if (s->chest_dirty[i]) return 0;
    return 1;
}

static void build_ui_key(const State *s, char *key, size_t cap) {
    Xc2Spec sp;
    Xc2Wire w;
    state_to_spec(s, &sp);
    spec_to_wire(&sp, &w);
    const char *prefix = "module:xc2p23:u/";
    size_t plen = strlen(prefix);
    if (cap < plen + 2 * sizeof(w) + 1) {
        if (cap) key[0] = 0;
        return;
    }
    memcpy(key, prefix, plen);
    hex_encode((const uint8_t *)&w, sizeof(w), key + plen);
}
static void build_map_key(const State *s, char *key, size_t cap) {
    Xc2MapWire w;
    memset(&w, 0, sizeof(w));
    w.rev = 0; /* content-addressed: the other fields fully determine the map picture */
    w.edition = s->edition;
    w.region = s->region;
    w.floor = s->floor;
    w.filter = s->filter;
    w.enemy_mask = s->enemy_mask;
    w.collect_mask = s->collect_mask;
    w.dd_group = s->dd_group;
    w.popup_kind = s->popup_kind;
    w.popup_pid = s->popup_pid;
    w.popup_cx = s->popup_cx;
    w.popup_cy = s->popup_cy;
    w.popup_off = 0;
    w.popup_xoff = 0;
    w.map_pid = s->map_pid;
    w.p23_enabled = s->p23d.enabled;
    w.p23_paused = s->p23d.paused;
    w.p23_reason = s->p23d.reason;
    w.p23_marker_valid = s->p23d.marker_valid;
    w.p23_marker_map = s->p23d.marker_map;
    w.p23_marker_xm = s->p23d.marker_xm;
    w.p23_marker_ym = s->p23d.marker_ym;
    w.p4_wait = s->p4_wait;
    w.ui_w = s->ui_w;
    w.popup_grid = s->popup_grid;
    w.popup_chest_idx = s->popup_chest_idx;
    w.zoom_bucket = s->live_bucket;
    w.manual_saved = chest_is_saved(s);
    memcpy(w.chest_bits, s->chest_bits, sizeof(w.chest_bits));
    const char *prefix = "module:xc2p23:m/";
    size_t plen = strlen(prefix);
    if (cap < plen + 2 * sizeof(w) + 1) {
        if (cap) key[0] = 0;
        return;
    }
    memcpy(key, prefix, plen);
    hex_encode((const uint8_t *)&w, sizeof(w), key + plen);
}
/* Fixed hint overlay key: same state fields as the map picture (content-addressed). */
static void build_hint_key(const State *s, char *key, size_t cap) {
    Xc2MapWire w;
    memset(&w, 0, sizeof(w));
    w.rev = 0;
    w.edition = s->edition;
    w.region = s->region;
    w.floor = s->floor;
    w.filter = s->filter;
    w.enemy_mask = s->enemy_mask;
    w.collect_mask = s->collect_mask;
    w.dd_group = s->dd_group;
    w.popup_kind = s->popup_kind;
    w.popup_pid = s->popup_pid;
    w.popup_cx = s->popup_cx;
    w.popup_cy = s->popup_cy;
    w.popup_off = s->popup_off;
    w.popup_xoff = s->popup_xoff;
    w.map_pid = s->map_pid;
    w.p23_enabled = s->p23d.enabled;
    w.p23_paused = s->p23d.paused;
    w.p23_reason = s->p23d.reason;
    w.p23_marker_valid = s->p23d.marker_valid;
    w.p23_marker_map = s->p23d.marker_map;
    w.p23_marker_xm = s->p23d.marker_xm;
    w.p23_marker_ym = s->p23d.marker_ym;
    w.p4_wait = s->p4_wait;
    w.ui_w = s->ui_w;
    w.popup_grid = s->popup_grid;
    w.popup_chest_idx = s->popup_chest_idx;
    w.zoom_bucket = s->live_bucket;
    w.manual_saved = chest_is_saved(s);
    memcpy(w.chest_bits, s->chest_bits, sizeof(w.chest_bits));
    const char *prefix = "module:xc2p23:h/";
    size_t plen = strlen(prefix);
    if (cap < plen + 2 * sizeof(w) + 1) {
        if (cap) key[0] = 0;
        return;
    }
    memcpy(key, prefix, plen);
    hex_encode((const uint8_t *)&w, sizeof(w), key + plen);
}

static void map_wire_to_spec(const Xc2MapWire *w, Xc2Spec *sp) {
    memset(sp, 0, sizeof(*sp));
    sp->rev = w->rev;
    sp->edition = w->edition;
    sp->region = w->region;
    sp->floor = w->floor;
    sp->filter = w->filter;
    sp->enemy_mask = w->enemy_mask;
    sp->collect_mask = w->collect_mask;
    sp->dd_group = w->dd_group;
    sp->popup_kind = w->popup_kind;
    sp->popup_pid = w->popup_pid;
    sp->popup_cx = w->popup_cx;
    sp->popup_cy = w->popup_cy;
    sp->popup_off = w->popup_off;
    sp->popup_xoff = w->popup_xoff;
    sp->map_pid = w->map_pid;
    sp->p23_enabled = w->p23_enabled;
    sp->p23_paused = w->p23_paused;
    sp->p23_reason = w->p23_reason;
    sp->p23_marker_valid = w->p23_marker_valid;
    sp->p23_marker_map = w->p23_marker_map;
    sp->p23_marker_xm = w->p23_marker_xm;
    sp->p23_marker_ym = w->p23_marker_ym;
    sp->p4_wait = w->p4_wait;
    sp->ui_w = w->ui_w;
    sp->popup_grid = w->popup_grid;
    sp->popup_chest_idx = w->popup_chest_idx;
    sp->zoom_bucket = w->zoom_bucket;
    sp->manual_saved = w->manual_saved;
    memcpy(sp->chest_bits, w->chest_bits, sizeof(sp->chest_bits));
}

/* --------------------------------------------------------------------------------------------- */
/* view helpers */
static void map_set_home(State *s, double z, double cx, double cy) {
    z = clamp_d(z, 1.0, 4.0);
    cx = clamp_d(cx, 0.0, 1.0);
    cy = clamp_d(cy, 0.0, 1.0);
    s->home_z = z;
    s->home_cx = cx;
    s->home_cy = cy;
    s->reset_token++;
    s->saved_z = z;
    s->saved_cx = cx;
    s->saved_cy = cy;
    s->saved_valid = 1;
    s->live_bucket = xc2_zoom_bucket_of(z);
    s->zoom_snap_wait = 3;
}
static void map_save_observed(State *s) {
    if (!s->obs_valid || s->obs_z <= 0.0) return;
    int view_w = xc2_map_view_w(s->ui_w);
    double z = clamp_d(s->obs_z, 1.0, 4.0);
    double cx = s->obs_px / (double)view_w + 0.5 / z;
    double cy = s->obs_py / (double)XC2_MAP_H + 0.5 / z;
    s->saved_z = z;
    s->saved_cx = clamp_d(cx, 0.0, 1.0);
    s->saved_cy = clamp_d(cy, 0.0, 1.0);
    s->saved_valid = 1;
}
static void map_restore(State *s) {
    if (s->saved_valid) {
        s->home_z = s->saved_z;
        s->home_cx = s->saved_cx;
        s->home_cy = s->saved_cy;
        s->live_bucket = xc2_zoom_mode_next(s->live_bucket, s->saved_z);
        s->reset_token++;
    }
    s->obs_valid = 0;
}

static void p416_log(const char *msg) {
    if (g_host_copy_ok && g_host_copy.log && msg)
        g_host_copy.log(g_host_copy.userdata, EDEN_DSMOD_LOG_INFO, msg);
}

static int p416_bit_count(uint32_t v) {
    int n = 0;
    while (v) { v &= v - 1u; ++n; }
    return n;
}

/* Host-local config handshake.  The module owns the immediate UI bits; the
 * manifest enforce action writes one dirty 31-bit chunk, and this function
 * acknowledges it after reading the host flag back. */
static void chest_sync_from_host(State *s, const EdenDsmodHostApi *host) {
    if (!host || !host->get_i64) return;
    char name[64];
    const uint32_t mask = 0x7FFFFFFFu;
    if (!s->chest_loaded) {
        int open_bits = 0;
        for (int i = 0; i < XC2_P416_CHEST_CHUNKS; ++i) {
            snprintf(name, sizeof(name), "@flag:xc2.chest.b%d", i);
            int64_t v = host->get_i64(host->userdata, name, 0);
            s->chest_bits[i] = (uint32_t)v & mask;
            s->chest_dirty[i] = 0;
            open_bits += p416_bit_count(s->chest_bits[i]);
        }
        s->chest_loaded = 1;
        s->chest_apply_chunk = -1;
        s->chest_apply_bits = 0;
        char msg[224];
        snprintf(msg, sizeof(msg),
                 "P4.16 chest config loaded slots=%d chunks=%d open=%d scope=local-only",
                 xc2_chest_index_count(), XC2_P416_CHEST_CHUNKS, open_bits);
        p416_log(msg);
    }
    int c = s->chest_apply_chunk;
    if (c >= 0 && c < XC2_P416_CHEST_CHUNKS) {
        snprintf(name, sizeof(name), "@flag:xc2.chest.b%d", c);
        uint32_t hv = (uint32_t)host->get_i64(host->userdata, name, 0) & mask;
        if (hv == s->chest_apply_bits) {
            s->chest_apply_chunk = -1;
            if ((s->chest_bits[c] & mask) == s->chest_apply_bits)
                s->chest_dirty[c] = 0;
            char msg[160];
            snprintf(msg, sizeof(msg),
                     "P4.16 chest saved chunk=%d value=%u scope=host-local-config",
                     c, (unsigned)s->chest_apply_bits);
            p416_log(msg);
        }
    }
    if (s->chest_apply_chunk < 0) {
        for (int i = 0; i < XC2_P416_CHEST_CHUNKS; ++i) {
            if (!s->chest_dirty[i]) continue;
            s->chest_apply_chunk = i;
            s->chest_apply_bits = s->chest_bits[i] & mask;
            break;
        }
    }
    if (s->chest_apply_chunk >= 0 && s->chest_apply_chunk < XC2_P416_CHEST_CHUNKS)
        s->chest_apply_bits = s->chest_bits[s->chest_apply_chunk] & mask;
}

static void chest_set_manual(State *s, int slot, int open) {
    if (!s || slot < 0 || slot >= xc2_chest_index_count()) return;
    int chunk = slot / XC2_P416_CHEST_BITS;
    int bit = slot % XC2_P416_CHEST_BITS;
    uint32_t m = 1u << bit;
    uint32_t old = s->chest_bits[chunk];
    if (open) s->chest_bits[chunk] |= m;
    else s->chest_bits[chunk] &= ~m;
    if (s->chest_bits[chunk] == old) return;
    s->chest_dirty[chunk] = 1;
    s->rev++;
    const char *mid = "";
    int fl = -1, pid = -1, eid = -1;
    (void)xc2_chest_at(slot, &mid, &fl, &pid, &eid);
    char msg[224];
    snprintf(msg, sizeof(msg),
             "P4.16 chest manual key=%s|%d|%d entry=%d open=%d slot=%d chunk=%d bit=%d scope=local-only",
             mid ? mid : "?", fl, pid, eid, open ? 1 : 0, slot, chunk, bit);
    p416_log(msg);
}

/* --------------------------------------------------------------------------------------------- */
/* history */
static void close_map_popup(State *s) {
    s->popup_kind = 0;
    s->popup_pid = -1;
    s->popup_cx = -1;
    s->popup_cy = -1;
    s->popup_off = 0;
    s->popup_xoff = 0;
    s->popup_grid = -1;
    s->popup_chest_idx = 0;
}
static void close_map_overlays(State *s) {
    s->dd_group = 0;
    close_map_popup(s);
}
static void push_screen(State *s, int new_screen) {
    close_map_overlays(s);
    if (s->screen == SC_MAP) map_save_observed(s);
    if (s->stack_n < STACK_MAX) {
        Frame *f = &s->stack[s->stack_n++];
        f->screen = s->screen;
        f->tab = s->tab;
    }
    s->screen = new_screen;
    s->rev++;
}
static void pop_screen(State *s) {
    close_map_overlays(s);
    if (s->stack_n > 0) {
        Frame f = s->stack[--s->stack_n];
        s->screen = f.screen;
        s->tab = f.tab;
        if (s->screen == SC_MAP) map_restore(s);
    } else {
        if (s->tab == 1)
            s->screen = SC_HOME;
        else
            s->screen = SC_MAP;
    }
    s->rev++;
}
static void doc_clear_chest_popup(State *s) {
    s->doc_chest_kind = 0;
    s->doc_chest_map = -1;
    s->doc_chest_cx = -1;
    s->doc_chest_cy = -1;
    s->doc_chest_sel_pid = -1;
    s->doc_chest_sel_id = 0;
}
static void doc_clear_point_popup(State *s) {
    s->doc_point_kind = 0;
    s->doc_point_map = -1;
    s->doc_point_pid = -1;
    s->doc_point_off = 0;
}
static void doc_reset_classification(State *s) {
    s->doc_area = -1;
    s->doc_tab = 0;
    s->doc_area_off = 0;
    s->doc_off = 0;
    s->doc_map_mode = 0;
    s->doc_target_id = 0;
    s->doc_map_ed = 0;
    s->doc_map = -1;
    s->doc_map_off = 0;
    s->doc_cat = -2;
    s->doc_cat_off = 0;
    doc_clear_point_popup(s);
}
static void open_top(State *s, int tab) {
    if (tab != 0 && tab != 1) return;
    close_map_overlays(s);
    if (s->screen == SC_MAP) map_save_observed(s);
    s->stack_n = 0;
    if (tab == 0) {
        if (s->screen != SC_MAP) map_restore(s);
        s->screen = SC_MAP;
        s->tab = 0;
    } else if (tab == 1) {
        s->screen = SC_HOME;
        s->tab = 1;
        s->doc_bucket = -1;
        s->doc_filter = 0;
        s->doc_off = 0;
        doc_reset_classification(s);
        doc_clear_chest_popup(s);
    } else {
        /* P4.5: the former third (follow) tab is retired. */
    }
    s->rev++;
}

static int detail_pages(const State *s) {
    Xc2Spec sp;
    state_to_spec(s, &sp);
    int hs = 0;
    xc2_detail_doc(&sp, g_doc_action, XC2_DOC_CAP, &hs);
    return tx_page_count(g_doc_action, xc2_detail_doc_width(&sp),
                         xc2_detail_doc_lines(&sp), XC2_DETAIL_LINE_H);
}

static void open_detail(State *s, int id) {
    /* Defense in depth: search results already contain only visible doc-index
     * IDs.  The detail boundary enforces the same rule before any state is
     * touched, so hidden IDs cannot be opened by a stale or alternate route. */
    if (!xm_doc_entry_visible(id)) return;
    Xc2EntryInfo ei;
    if (!xm_entry_info(id, &ei)) return;
    s->detail_id = id;
    s->detail_from = 0;
    s->detail_from_map = 0;
    s->detail_page = 0;
    s->detail_raw = 0;
    s->detail_reveal = 0;
    s->detail_img = 0;
    s->detail_tab = (ei.is_subpage && ei.target_tab >= 0) ? ei.target_tab : 0;
    s->detail_tab_off = s->detail_tab;
    P4dEntry de;
    if (p4d_entry_info(id, &de) && de.bucket == 1) {
        const char *bt = p4l_text(id);
        if (bt && xc2_blade_section_count(bt) > 0) {
            s->detail_tab = 0;
            s->detail_tab_off = 0;
        }
    }
    push_screen(s, SC_DETAIL);
}

/* Docs home/category navigation.  The category/filter state stays in State so
 * returning from a detail via pop_screen restores the exact list page. */
static void open_doc_bucket(State *s, int bucket) {
    if (bucket < 0 || bucket >= p4d_bucket_count()) return;
    s->doc_bucket = bucket;
    /* enter blades through a real local bladeTypes group, not a flat list */
    s->doc_filter = bucket == 1 && p4d_filter_count(1) > 1 ? 1 : 0;
    s->doc_off = 0;
    doc_reset_classification(s);
    doc_clear_chest_popup(s);
    push_screen(s, SC_DOC);
}

static void open_doc_search(State *s) {
    s->book_group = -1;
    s->book_off = 0;
    push_screen(s, SC_BOOK);
}

static void doc_go_home(State *s) {
    s->stack_n = 0;
    s->screen = SC_HOME;
    s->tab = 1;
    s->rev++;
}

/* ---- P2.3 follow policy integration (inherited P2-B API v1 + P2.3 source gate) -------------- */
struct xc2_xtimespec { long tv_sec; long tv_nsec; };
extern int clock_gettime(int clk_id, struct xc2_xtimespec *tp);

static uint32_t follow_region_const(void) {
    return strcmp(XC2_REGION, "JP") == 0 ? XCF_REGION_JP : XCF_REGION_INTL;
}
static uint64_t mono_now_ns(void) {
    struct xc2_xtimespec ts;
    if (clock_gettime(1 /* CLOCK_MONOTONIC */, &ts) == 0 && ts.tv_sec >= 0 && ts.tv_nsec >= 0)
        return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
    return 0;
}
static void copy_cstr(char *dst, size_t cap, const char *src) {
    size_t n;
    if (!dst || !cap) return;
    if (!src) { dst[0] = 0; return; }
    n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}
/* Monotonic clock for the policy.  Keep strict forward progress if two callbacks share a tick. */
static uint64_t mono_next_ns(State *s) {
    uint64_t n = mono_now_ns();
    if (n == 0) n = 1;
    if (n <= s->last_now_ns) n = s->last_now_ns + 1;
    s->last_now_ns = n;
    return n;
}
static uint32_t follow_pause_for_screen(int screen) {
    switch (screen) {
        case SC_BOOK: case SC_GROUP: case SC_HOME: case SC_DOC: return XCF_PAUSE_BOOK;
        case SC_DETAIL: return XCF_PAUSE_DETAIL;
        case SC_KEYBOARD: case SC_REGION: case SC_FLOOR: return XCF_PAUSE_INPUT;
        default: return 0;
    }
}

/* Resolve both evidence candidates through the inherited P1 catalog and verify that P1's
 * Mapinfo source rectangle still equals the locator table.  No hard-coded UI indexes. */
static void p23_resolve_maps(State *s) {
    int i, ed, r, f, total;
    for (i = 0; i < P23_CANDIDATE_COUNT; ++i) s->p23_map_id[i] = -1;
    for (ed = 0; ed < 2; ++ed) {
        int nr = xm_region_count(ed);
        for (r = 0; r < nr; ++r) {
            total = xm_region_map_count(ed, r);
            for (f = 0; f < total; ++f) {
                int map = xm_map_id(ed, r, f);
                const char *key = xm_map_key(map);
                double lx = 0, ux = 0, lz = 0, uz = 0;
                if (map < 0 || !key) continue;
                for (i = 0; i < P23_CANDIDATE_COUNT; ++i) {
                    const P23Candidate *c = &p23_candidates[i];
                    if (strcmp(key, c->ui_key) != 0) continue;
                    if (!xm_map_bounds(map, &lx, &ux, &lz, &uz)) continue;
                    if (abs_d(lx - c->lower_x) > 0.0001 || abs_d(ux - c->upper_x) > 0.0001 ||
                        abs_d(lz - c->lower_z) > 0.0001 || abs_d(uz - c->upper_z) > 0.0001 ||
                        xm_map_width(map) != (int)c->source_width ||
                        xm_map_height(map) != (int)c->source_height)
                        continue;
                    s->p23_map_id[i] = map;
                }
            }
        }
    }
}

static void p23_fill_specs(State *s) {
    int i;
    memset(s->follow_maps, 0, sizeof(s->follow_maps));
    for (i = 0; i < P23_CANDIDATE_COUNT; ++i) {
        const P23Candidate *c = &p23_candidates[i];
        xcf_map_spec *m = &s->follow_maps[i];
        copy_cstr(m->map_key, sizeof(m->map_key), c->map_key);
        m->floor_id = c->follow_floor_id;
        m->ui_map_id = s->p23_map_id[i];
        m->coordinate_space = XCF_COORD_GAME_WORLD_XZ;
        m->validation_mask = XCF_MAP_VERIFY_DIRECT_REQUIRED;
        m->min_x = c->min_x; m->max_x = c->max_x;
        m->min_y = c->min_y; m->max_y = c->max_y;
        m->min_z = c->min_z; m->max_z = c->max_z;
        m->consistency_tolerance = 0.5; /* debounce/bridge tolerance, not a measured error */
    }
}

/* SWITCH is applied to the inherited P1 map catalog and is never fed back as a manual event. */
static void follow_apply_decision(State *s, const xcf_decision *d) {
    if (!d) return;
    if (d->action == XCF_ACTION_SWITCH && d->target_map_id >= 0) {
        int tm = d->target_map_id;
        s->edition = xm_map_edition(tm);
        s->region = xm_map_region(tm);
        s->floor = xm_map_floor(tm);
        s->map_off = 0;
        s->map_pid = -1;
        close_map_overlays(s);
        map_set_home(s, 1.0, 0.5, 0.5);
        s->obs_valid = 0;
        /* Keep the active tab consistent with the current screen: the follow page remains
         * selected when it auto-switches layers; on the map page tab is already 0. */
        s->rev++;
    }
}
static void follow_manual_current(State *s, uint64_t now) {
    char key[64];
    if (!s->follow_ready) return;
    int map = xm_map_id(s->edition, s->region, s->floor);
    if (map < 0) return;
    /* A UI-keyed current selection always differs from the two evidence keys.  This is the
     * protected manual state used by the 5 s hold and by the wrong-map marker gate. */
    snprintf(key, sizeof(key), "manual:%s:%d", xm_map_key(map), map);
    xcf_decision d = xcf_manual_select(&s->follow, key, s->floor, map, now);
    follow_apply_decision(s, &d);
}

static void follow_control(State *s, uint64_t now) {
    uint32_t mask;
    xcf_decision d;
    if (!s->follow_ready) return;
    d = xcf_tick(&s->follow, now);
    follow_apply_decision(s, &d);
    mask = follow_pause_for_screen(s->screen);
    if (!s->p23_enabled) mask |= XCF_PAUSE_USER;
    if (s->p23_paused) mask |= XCF_PAUSE_MANUAL;
    d = xcf_set_pause(&s->follow, mask, now);
    follow_apply_decision(s, &d);
}

static void p23_clear_live(State *s, int classification) {
    memset(&s->raw, 0, sizeof(s->raw));
    s->p23_raw_map_ok = 0;
    s->p23_raw_pos_ok = 0;
    s->p23_raw_flags = 0;
    s->p23_cache_agree = 0;
    s->p23_classify = classification;
    s->p23_candidate = -1;
}

/* ---- P4.3 direct basemap-change gate ----------------------------------------------------- */
static int p4_candidate_window(int cand) {
    if (cand < 0 || cand >= P23_CANDIDATE_COUNT) return -1;
    /* p23_candidates.map_key is the follow-policy key; the P4 catalog is keyed
     * by the real P1 UI map key (ui_key, e.g. ma02a_f03). */
    return p4m_window_index(p23_candidates[cand].ui_key);
}

static void p4_gate_idle(State *s) {
    if (s->p4_wait) s->rev++;
    s->p4_wait = 0;
    s->p4_wait_target = -1;
    s->p4_wait_frames = 0;
    s->p4_wait_reason = 0;
    s->p4_wait_raw = 0;
    s->p4_wait_cand = -1;
    s->p4_wait_jump = 0;
    s->p4_last_raw_ok = 0;
    s->p4_last_raw = 0;
    s->p4_last_load_ok = 0;
    s->p4_last_jump_id = 0;
    s->p4_manual_hold_until_ns = 0;
    s->p4_wait_since_ns = 0;
    s->p4_confirmed_target = -1;
}

static void p4_gate_enter(State *s, int reason) {
    if (!s->p4_wait) {
        s->p4_clears++;
        s->rev++;
    }
    s->p4_wait = 1;
    s->p4_wait_reason = reason;
    s->p4_wait_target = -1;
    s->p4_wait_frames = 0;
    s->p4_wait_raw = 0;
    s->p4_wait_cand = -1;
    s->p4_wait_jump = 0;
    s->p4_confirmed_target = -1;
}

/* Switch the visible P1 map to a confirmed P4 window.  This is reachable only
 * after two matching raw-map/jump-id/window frames in p23_observe; it does not
 * validate coordinates or draw a marker by itself. */
static void p4_apply_candidate_window(State *s, int widx, int cand) {
    if (cand < 0 || cand >= P23_CANDIDATE_COUNT || widx < 0) return;
    int tm = s->p23_map_id[cand];
    if (tm < 0) return;
    int cur = xm_map_id(s->edition, s->region, s->floor);
    if (cur != tm) {
        s->edition = xm_map_edition(tm);
        s->region = xm_map_region(tm);
        s->floor = xm_map_floor(tm);
        s->map_off = 0;
        s->map_pid = -1;
        close_map_overlays(s);
        map_set_home(s, 1.0, 0.5, 0.5);
        s->obs_valid = 0;
        s->rev++;
    }
    s->p4_wait = 0;
    s->p4_wait_frames = 0;
    s->p4_wait_target = widx;
    s->p4_wait_reason = 0;
    s->p4_confirmed_target = widx;
}

static void p23_observe(State *s, const EdenDsmodHostApi *host, uint64_t now) {
    X23Reading r;
    P23ClassInput in;
    xcf_decision d;
    xcf_sample smp;
    int cand = -1, cls;
    if (!s->follow_ready) {
        p23_clear_live(s, P23_R_READ_UNAVAILABLE);
        return;
    }
    if (!s->p23_enabled) {
        memset(&s->raw, 0, sizeof(s->raw));
        s->p23_gate_last = 0;
        p23_clear_live(s, P23_R_DISABLED);
        return;
    }
    if (s->p23_paused) {
        memset(&s->raw, 0, sizeof(s->raw));
        s->p23_gate_last = 0;
        p23_clear_live(s, P23_R_MANUAL_PAUSE);
        return;
    }
    if (follow_pause_for_screen(s->screen) != 0) {
        /* P2.9: handbook/detail/input are an actual source pause, not only a
         * policy mask. Do not read guest memory and do not retain old XYZ. */
        memset(&s->raw, 0, sizeof(s->raw));
        s->p23_gate_last = 0;
        p23_clear_live(s, P23_R_PAGE_PAUSED);
        return;
    }

    x23_read(host, &r);
    s->raw = r;
    s->p23_raw_flags = (int)r.flags;
    s->p23_raw_map_ok = (r.flags & X23_F_MAP) != 0;
    s->p23_raw_pos_ok = (r.flags & X23_F_DIRECT) != 0;
    s->p23_cache_agree = (r.flags & X23_F_AGREE) != 0;
    memset(&in, 0, sizeof(in));
    {
        int load_ok = (r.flags & X23_F_LOADSTATE) != 0;
        int generation_changed = load_ok && s->p23_load_seen &&
                                 r.map_jump_id != s->p23_last_jump_id;
        int gate_active = load_ok && ((r.flags & X23_F_MAPJUMP) != 0 || generation_changed);
        int gate = !load_ok ? 2 : (gate_active ? 1 : 0);
        if (load_ok) {
            s->p23_load_seen = 1;
            s->p23_last_jump_id = r.map_jump_id;
        }
        in.load_state_ok = load_ok;
        in.mapjump_active = gate_active;
        if (host->log && gate != s->p23_gate_last) {
            char msg[192];
            snprintf(msg, sizeof(msg),
 "P4 load gate=%s valid=%d mapjump=%u end=%u with_save=%u jump_id=%u generation_changed=%d",
                     gate == 1 ? "ACTIVE" : (gate == 2 ? "UNAVAILABLE" : "QUIET"),
                     load_ok, (unsigned)r.mapjump, (unsigned)r.mapjump_end,
                     (unsigned)r.mapjump_with_save, (unsigned)r.map_jump_id,
                     generation_changed);
            host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
            s->p23_gate_last = gate;
        }
    }
    in.map_ok = s->p23_raw_map_ok;
    in.direct_ok = s->p23_raw_pos_ok;
    in.cache_ok = (r.flags & X23_F_CACHE) != 0;
    in.agree = s->p23_cache_agree;
    in.map_id = r.map_id;
    in.x = x23_float_from_bits(r.direct[0]);
    in.y = x23_float_from_bits(r.direct[1]);
    in.z = x23_float_from_bits(r.direct[2]);
    cls = p23_classify(&in, &cand);
    /* Bridge over the 9 tight evidence windows: a direct sample just outside the
     * measured window keeps the last confirmed candidate for the same raw map so
     * the player point does not flicker away. */
    if (cls != P23_CLASS_OK && cls != P23_R_MAPJUMP_ACTIVE && cls != P23_R_READ_UNAVAILABLE &&
        s->p23_sticky_cand >= 0 && s->p23_sticky_cand < P23_CANDIDATE_COUNT &&
        in.map_ok && in.direct_ok &&
        in.x == in.x && in.y == in.y && in.z == in.z &&
        (in.x - in.x) == 0.0 && (in.y - in.y) == 0.0 && (in.z - in.z) == 0.0 &&
        in.map_id == p23_candidates[s->p23_sticky_cand].raw_map_id) {
        double sx = 0.0, sy = 0.0;
        if (p23_project_pct(s->p23_sticky_cand, in.x, in.z, &sx, &sy)) {
            cand = s->p23_sticky_cand;
            cls = P23_CLASS_OK;
        }
    }
    if (cls == P23_CLASS_OK && cand >= 0) s->p23_sticky_cand = cand;
    s->p23_classify = cls;
    s->p23_candidate = cls == P23_CLASS_OK ? cand : -1;

    /* P4.3 basemap-change gate: clear stale raster/marker as soon as a scene
     * generation, raw map, load flag or floor/window target changes; publish
     * the new basemap only after two matching post-load observations. */
    int p4_confirm_widx = -1;
    {
        int raw_ok = (r.flags & X23_F_MAP) != 0;
        int load_ok = (r.flags & X23_F_LOADSTATE) != 0;
        int trigger = 0, reason = 1;
        int was_wait = s->p4_wait;
        if (s->p4_last_raw_ok && (!raw_ok || (int)r.map_id != s->p4_last_raw)) trigger = 1;
        if (raw_ok) {
            s->p4_last_raw_ok = 1;
            s->p4_last_raw = (int)r.map_id;
        } else {
            s->p4_last_raw_ok = 0;
        }
        if (load_ok) {
            if (s->p4_last_load_ok && r.map_jump_id != s->p4_last_jump_id) trigger = 1;
            if (r.mapjump || r.mapjump_end) trigger = 1;
            s->p4_last_load_ok = 1;
            s->p4_last_jump_id = r.map_jump_id;
        } else {
            if (s->p4_last_load_ok) trigger = 1;
            s->p4_last_load_ok = 0;
        }
        if (trigger) {
            int fresh = s->p4_wait == 0;
            p4_gate_enter(s, reason);
            if (fresh) s->p4_wait_since_ns = now;
        } else if (!s->p4_wait && now >= s->p4_manual_hold_until_ns &&
                   cls == P23_CLASS_OK && cand >= 0) {
            int widx = p4_candidate_window(cand);
            int curw = p4m_window_index(xm_map_key(xm_map_id(s->edition, s->region, s->floor)));
            if (widx >= 0 && widx != curw) {
                p4_gate_enter(s, 2);
                s->p4_wait_since_ns = now;
            }
        }
        /* Timeout: never keep showing the old map pretending success.  The gate
         * stays in the loading state and reports timeout via p4_wait == 2. */
        if (s->p4_wait == 1 && s->p4_wait_since_ns &&
            now - s->p4_wait_since_ns > UINT64_C(8000000000))
            s->p4_wait = 2;
        if (!was_wait && s->p4_wait && host->log) {
            char msg[192];
            snprintf(msg, sizeof(msg),
                     "P4 basemap clear reason=%s raw_map=%u jump_id=%u old_window=%d",
                     s->p4_wait_reason == 2 ? "WINDOW_CHANGED" : "LOAD_OR_RAW",
                     (unsigned)r.map_id, (unsigned)r.map_jump_id,
                     p4m_window_index(xm_map_key(xm_map_id(s->edition, s->region, s->floor))));
            host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
        }
        if (s->p4_wait) {
            int widx = (cls == P23_CLASS_OK && cand >= 0) ? p4_candidate_window(cand) : -1;
            int quiet = load_ok && !(r.flags & X23_F_MAPJUMP);
            int match = widx >= 0 && raw_ok && quiet &&
                        (uint32_t)r.map_id == p23_candidates[cand].raw_map_id;
            if (match && s->p4_wait_frames > 0 && s->p4_wait_jump != r.map_jump_id) {
                s->p4_wait_frames = 0;
                s->p4_wait_target = -1;
            }
            if (match) {
                if (s->p4_wait_frames == 0 || s->p4_wait_target != widx ||
                    s->p4_wait_cand != cand || s->p4_wait_raw != (int)r.map_id) {
                    s->p4_wait_target = widx;
                    s->p4_wait_cand = cand;
                    s->p4_wait_raw = (int)r.map_id;
                    s->p4_wait_jump = r.map_jump_id;
                    s->p4_wait_frames = 1;
                    if (host->log) {
                        char msg[192];
                        snprintf(msg, sizeof(msg),
                                 "P4 basemap awaiting frame=1 target=%s raw_map=%u jump_id=%u",
                                 p4m_window_id(widx), (unsigned)r.map_id,
                                 (unsigned)r.map_jump_id);
                        host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
                    }
                } else {
                    s->p4_wait_frames = 2;
                    p4_confirm_widx = widx;
                    s->p4_confirms++;
                    if (host->log) {
                        char msg[192];
                        snprintf(msg, sizeof(msg),
                                 "P4 basemap confirm window=%s frames=2 raw_map=%u jump_id=%u",
                                 p4m_window_id(widx), (unsigned)r.map_id,
                                 (unsigned)r.map_jump_id);
                        host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
                    }
                }
            } else {
                s->p4_wait_frames = 0;
                s->p4_wait_target = -1;
                s->p4_wait_cand = -1;
                s->p4_wait_raw = 0;
                s->p4_wait_jump = 0;
            }
        }
    }

    if (cls == P23_CLASS_OK) {
        memset(&smp, 0, sizeof(smp));
        smp.struct_size = (uint32_t)sizeof(smp);
        smp.source = XCF_SOURCE_DIRECT;
        smp.status = XCF_SAMPLE_VALID;
        smp.visual_mode = XCF_VISUAL_MODE_NONE;
        smp.floor_id = p23_candidates[cand].follow_floor_id;
        smp.coordinate_space = XCF_COORD_GAME_WORLD_XZ;
        smp.sequence = ++s->p23_seq;
        smp.time_ns = now;
        smp.x = in.x; smp.y = in.y; smp.z = in.z;
        smp.reason = XCF_REASON_OK;
        copy_cstr(smp.map_key, sizeof(smp.map_key), p23_candidates[cand].map_key);
        d = xcf_observe(&s->follow, &smp, now);
    } else {
        d = xcf_invalidate(&s->follow, (xcf_reason)p23_reason_to_xcf(cls), now);
    }
    if (s->p23_resume_watch && host->log) {
        char msg[192];
        if (cls == P23_CLASS_OK && d.action == XCF_ACTION_PENDING && s->p23_resume_watch == 2) {
            snprintf(msg, sizeof(msg),
 "P4 page resume frame=1 state=PENDING fresh_consistent=1 old_sample_required_discard=1");
            host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
            s->p23_resume_watch = 3;
        } else if (cls == P23_CLASS_OK &&
                   (d.reason == XCF_REASON_SWITCHED || d.reason == XCF_REASON_LOCATION_UPDATED) &&
                   s->p23_resume_watch == 3) {
            snprintf(msg, sizeof(msg),
 "P4 page resume frame=2 state=CONFIRMED reason=%s valid=1",
                     xcf_reason_name((xcf_reason)d.reason));
            host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
            s->p23_resume_watch = 0;
        } else if (cls != P23_CLASS_OK) {
            s->p23_resume_watch = 2;
        }
    }
    follow_apply_decision(s, &d);
    if (p4_confirm_widx >= 0) p4_apply_candidate_window(s, p4_confirm_widx, s->p4_wait_cand);
}

static void p23_build_live(const State *s, P23Display *l, const xcf_status *fs) {
    double xp = 0.0, yp = 0.0;
    int cand, current;
    memset(l, 0, sizeof(*l));
    l->enabled = s->p23_enabled ? 1 : 0;
    l->paused = s->p23_paused ? 1 : 0;
    l->classify = s->p23_classify;
    l->candidate = s->p23_candidate;
    l->follow_reason = (int)fs->last_reason;
    l->follow_location_valid = fs->location_valid ? 1 : 0;
    l->follow_pending = (int)fs->pending_count;
    l->follow_pause = (int)fs->pause_mask;
    l->follow_sources = (int)fs->enabled_source_mask;
    if (s->p23_enabled && !s->p23_paused && fs->pause_mask == 0u) {
        l->raw_map_ok = s->p23_raw_map_ok;
        l->raw_map = s->p23_raw_map_ok ? (int)s->raw.map_id : 0;
        l->raw_pos_ok = s->p23_raw_pos_ok;
        l->raw_flags = s->p23_raw_flags;
        l->cache_agree = s->p23_cache_agree;
        if (s->p23_raw_pos_ok) {
            l->raw_xm = p23_milli((double)x23_float_from_bits(s->raw.direct[0]));
            l->raw_ym = p23_milli((double)x23_float_from_bits(s->raw.direct[1]));
            l->raw_zm = p23_milli((double)x23_float_from_bits(s->raw.direct[2]));
        }
    }
    if (!s->p23_enabled)
        l->reason = P23_R_DISABLED;
    else if (s->p23_paused)
        l->reason = P23_R_MANUAL_PAUSE;
    else if (fs->pause_mask & (XCF_PAUSE_BOOK | XCF_PAUSE_DETAIL | XCF_PAUSE_INPUT))
        l->reason = P23_R_PAGE_PAUSED;
    else if (s->p23_classify < 0)
        l->reason = s->p23_classify;
    else
        l->reason = (int)fs->last_reason;

    if (s->p23_enabled && !s->p23_paused && fs->pause_mask == 0u &&
        fs->location_valid && fs->target_map_id >= 0) {
        current = xm_map_id(s->edition, s->region, s->floor);
        cand = p23_candidate_by_map_key(fs->map_key);
        if (cand >= 0 && s->p23_map_id[cand] == fs->target_map_id &&
            current == fs->target_map_id &&
            p23_project_pct(cand, fs->x, fs->z, &xp, &yp)) {
            l->marker_valid = 1;
            l->marker_map = fs->target_map_id;
            l->marker_xm = p23_milli(xp);
            l->marker_ym = p23_milli(yp);
        }
    }
    l->marker_map = l->marker_valid ? l->marker_map : -1;
}

static int p23_display_structural(const P23Display *a, const P23Display *b) {
    return a->enabled != b->enabled || a->paused != b->paused ||
           a->raw_map_ok != b->raw_map_ok || a->raw_map != b->raw_map ||
           a->raw_pos_ok != b->raw_pos_ok || a->raw_flags != b->raw_flags ||
           a->cache_agree != b->cache_agree || a->classify != b->classify ||
           a->candidate != b->candidate || a->reason != b->reason ||
           a->marker_valid != b->marker_valid || a->marker_map != b->marker_map ||
           a->follow_reason != b->follow_reason ||
           a->follow_location_valid != b->follow_location_valid ||
           a->follow_pending != b->follow_pending || a->follow_pause != b->follow_pause ||
           a->follow_sources != b->follow_sources;
}

/* Presentation debounce: state/validity/reason changes are immediate; coordinate-only changes
 * are committed at most four times/second and only if the 0.001-rounded snapshot changed. */
static void p23_commit_display(State *s, uint64_t now, int force) {
    xcf_status fs;
    P23Display live;
    int structural;
    memset(&fs, 0, sizeof(fs));
    fs.current_map_id = -1;
    fs.target_map_id = -1;
    fs.last_reason = XCF_REASON_NO_VERIFIED_SOURCE;
    if (s->follow_ready) xcf_get_status(&s->follow, &fs);
    p23_build_live(s, &live, &fs);
    structural = !s->p23d_init || p23_display_structural(&s->p23d, &live);
    if (!force && !structural && now - s->p23d_ns < UINT64_C(250000000))
        return;
    s->p23d_ns = now;
    if (s->p23d_init && memcmp(&s->p23d, &live, sizeof(live)) == 0)
        return;
    s->p23d = live;
    s->p23d_init = 1;
    s->display_commits++;
}

/* Kept unchanged for the paused positioning state-machine path; P4.5 removed its
 * only UI caller (the retired follow-page toggles), so silence -Wunused-function. */
static void __attribute__((unused)) p23_after_control(State *s) {
    uint64_t now = mono_next_ns(s);
    follow_control(s, now);
    if (!s->p23_enabled)
        p23_clear_live(s, P23_R_DISABLED);
    else if (s->p23_paused)
        p23_clear_live(s, P23_R_MANUAL_PAUSE);
    else if (s->p23_classify == P23_R_DISABLED ||
             s->p23_classify == P23_R_MANUAL_PAUSE)
        p23_clear_live(s, P23_R_READ_UNAVAILABLE);
    if (!s->p23_enabled || s->p23_paused) p4_gate_idle(s);
    p23_commit_display(s, now, 1);
}

static void map_changed(State *s) {
    s->map_off = 0;
    s->map_pid = -1;
    close_map_overlays(s);
    map_set_home(s, 1.0, 0.5, 0.5);
    s->obs_valid = 0;
    s->rev++;
    {
        uint64_t now = mono_next_ns(s);
        s->p4_wait = 0;
        s->p4_wait_target = -1;
        s->p4_wait_frames = 0;
        s->p4_manual_hold_until_ns = now + (uint64_t)XCF_MANUAL_HOLD_NS;
        follow_manual_current(s, now);
    }
}

/* --------------------------------------------------------------------------------------------- */
/* cluster stats: used by the map tap handler (same zoom-adaptive cells/averages
 * as the map picture). */
typedef struct {
    int count;
    float sumx, sumy;
    int pid;
    int cat;
} TapCell;

static TapCell g_tap_cells[64 * 64];

static int map_cell_hit_stats(const State *s, int map, int grid, TapCell *cells) {
    XmMapFilter flt = map_filter_ctx(s);
    if (grid < 1 || grid > 64) grid = 16;
    for (int i = 0; i < grid * grid; ++i) {
        cells[i].count = 0;
        cells[i].sumx = cells[i].sumy = 0;
        cells[i].pid = -1;
        cells[i].cat = 0;
    }
    int n = xm_map_point_count_ex(map, &flt);
    int total = 0;
    for (int i = 0; i < n; ++i) {
        Xc2PointInfo p;
        if (!xm_map_point_filtered_ex(map, &flt, i, &p)) continue;
        int cx, cy;
        xc2_grid_cell_of(p.x, p.y, grid, &cx, &cy);
        int ci = cy * grid + cx;
        cells[ci].count++;
        cells[ci].sumx += p.x;
        cells[ci].sumy += p.y;
        cells[ci].pid = p.pid;
        cells[ci].cat = p.category;
        ++total;
    }
    return total;
}

/* Dropdown rows are drawn in map_hint but hit here, because map_hint is
 * a non-interactive image and mapview owns the taps in this rectangle. */
static void map_dropdown_handle_tap(State *s, int relx, int rely) {
    int g = s->dd_group;
    if (g != 1 && g != 3) { s->dd_group = 0; return; }
    int px, py, pw, ph;
    map_dropdown_rect(g, s->ui_w, &px, &py, &pw, &ph);
    if (!in_rect(relx, rely, px, py, pw, ph)) {
        s->dd_group = 0;
        close_map_popup(s);
        s->map_pid = -1;
        s->rev++;
        return;
    }
    int rx, ry, rw, rh;
    int rows = map_dropdown_rows(g);
    for (int row = 0; row < rows; ++row) {
        map_dropdown_row_rect(row, g, s->ui_w, &rx, &ry, &rw, &rh);
        if (!in_rect(relx, rely, rx, ry, rw, rh)) continue;
        if (row >= xm_filter_option_count(g)) return;
        uint32_t bit = xm_filter_option_bit(g, row);
        if (g == 1) s->enemy_mask ^= (int)bit;
        else s->collect_mask ^= (int)bit;
        s->map_pid = -1;
        close_map_popup(s);
        s->rev++;
        return;
    }
}

static int popup_layout_state(const State *s, int map, const XmMapFilter *flt,
                              P415Section *sections, int max_sections,
                              P415Summary *summary) {
    if (s->popup_pid >= 0)
        return p415_layout_point(map, s->popup_pid, flt, sections, max_sections, summary);
    return p415_layout_grid(map, 16, s->popup_cx, s->popup_cy, flt, sections,
                            max_sections, summary);
}

static void map_open_cluster_popup(State *s, int cx, int cy) {
    s->dd_group = 0;
    s->popup_kind = 2;
    s->popup_pid = -1;
    s->popup_cx = cx;
    s->popup_cy = cy;
    s->popup_grid = 16;
    s->popup_chest_idx = 0;
    s->popup_off = 0;
    s->popup_xoff = 0;
    s->map_pid = -1;
    s->rev++;
    {
        char msg[160];
        snprintf(msg, sizeof(msg),
                 "P4.17 popup open mode=cluster grid=16 cell=%d,%d", cx, cy);
        p416_log(msg);
    }
}

static void map_open_point_popup(State *s, int pid) {
    s->dd_group = 0;
    s->popup_kind = 2;
    s->popup_pid = pid;
    s->popup_cx = -1;
    s->popup_cy = -1;
    s->popup_grid = 0;
    s->popup_chest_idx = 0;
    s->popup_off = 0;
    s->popup_xoff = 0;
    s->map_pid = -1;
    s->rev++;
    {
        char msg[160];
        snprintf(msg, sizeof(msg),
                 "P4.17 popup open mode=split grid=independent pid=%d", pid);
        p416_log(msg);
    }
}

/* Unified table surface.  Rows are inert; the per-chest mark-open merged cell,
 * close, and blank-outside close are the only actions.  No detail jump, pager
 * or row navigation exists. */
static void map_table_handle_tap(State *s, int relx, int rely) {
    if (s->popup_kind == 0) return;
    int map = xm_map_id(s->edition, s->region, s->floor);
    XmMapFilter flt = map_filter_ctx(s);
    P415Section sections[P415_TABLE_MAX_SECTIONS];
    P415Summary sum;
    P415Metrics met;
    int got = popup_layout_state(s, map, &flt, sections,
                                 P415_TABLE_MAX_SECTIONS, &sum);
    if (got <= 0 || sum.total_entries <= 0) {
        close_map_popup(s);
        s->map_pid = -1;
        s->rev++;
        return;
    }
    p415_metrics(s->ui_w, &sum, &met);
    int px, py, pw, ph;
    map_multi_popup_rect(s->ui_w, met.popup_w, met.popup_h, &px, &py, &pw, &ph);
    if (!in_rect(relx, rely, px, py, pw, ph)) {
        close_map_popup(s);
        s->map_pid = -1;
        s->rev++;
        return;
    }
    P415ChestButton buttons[P415_TABLE_MAX_SECTIONS];
    int nb = p415_chest_button_layout(px, py, s->popup_off, &met, sections, got,
                                      &sum, buttons, P415_TABLE_MAX_SECTIONS);
    int clip_top = py + met.pad_y;
    int clip_bottom = py + met.popup_h - met.pad_y;
    for (int i = 0; i < nb; ++i) {
        if (buttons[i].y < clip_top ||
            buttons[i].y + buttons[i].h > clip_bottom) continue;
        if (!in_rect(relx, rely, buttons[i].x, buttons[i].y,
                     buttons[i].w, buttons[i].h)) continue;
        int slot = xc2_chest_lookup(xm_map_key(map), xm_map_floor(map),
                                    buttons[i].pid, buttons[i].entry_id);
        if (slot >= 0 && slot < xc2_chest_index_count()) {
            int old = xc2_chest_slot_open(s->chest_bits, slot);
            chest_set_manual(s, slot, !old);
        }
        return;
    }
    int rx, ry, rw, rh;
    p415_close_rect(&met, px, py, &rx, &ry, &rw, &rh);
    if (in_rect(relx, rely, rx, ry, rw, rh)) {
        close_map_popup(s);
        s->map_pid = -1;
        s->rev++;
        return;
    }
    /* Every tap on the table surface is inert; outside taps close above. */
}

static void do_maptap(State *s, int relx, int rely) {
    if (s->screen != SC_MAP || s->edition < 0) return;
    int view_w = xc2_map_view_w(s->ui_w);
    if (relx < 0 || rely < 0 || relx >= view_w || rely >= XC2_MAP_H) return;
    if (s->popup_kind) {
        map_table_handle_tap(s, relx, rely);
        return;
    }
    if (s->dd_group) {
        map_dropdown_handle_tap(s, relx, rely);
        return;
    }
    double z = s->home_z, panx = 0.0, pany = 0.0;
    if (s->obs_valid && s->obs_z > 0.0) {
        z = s->obs_z;
        panx = s->obs_px;
        pany = s->obs_py;
    } else {
        z = s->home_z;
        panx = (s->home_cx - 0.5 / z) * (double)view_w;
        pany = (s->home_cy - 0.5 / z) * (double)XC2_MAP_H;
    }
    int map = xm_map_id(s->edition, s->region, s->floor);
    XmMapFilter flt = map_filter_ctx(s);
    if (s->live_bucket) {
        /* Split: exact offline marker layout, 48 logical-pixel nearest hit. */
        static Xc2IndependentMarker markers[XC2_P417_MAX_MARKERS];
        int nm = xc2_independent_markers(map, view_w, &flt, markers,
                                         XC2_P417_MAX_MARKERS);
        int best = -1;
        long bestd = 0;
        for (int i = 0; i < nm; ++i) {
            double sx = ((double)markers[i].ix / (double)XC2_MAP_SCALE - panx) * z;
            double sy = ((double)markers[i].iy / (double)XC2_MAP_SCALE - pany) * z;
            long dx = (long)((double)relx - sx), dy = (long)((double)rely - sy);
            long d2 = dx * dx + dy * dy;
            if (d2 <= 48 * 48 && (best < 0 || d2 < bestd)) {
                best = i;
                bestd = d2;
            }
        }
        if (best < 0) return;
        map_open_point_popup(s, markers[best].pid);
        return;
    }
    int mw = xm_map_width(map), mh = xm_map_height(map);
    TapCell *cells = g_tap_cells;
    int total = map_cell_hit_stats(s, map, 16, cells);
    if (total == 0) return;
    int best = -1;
    long bestd = 0;
    for (int ci = 0; ci < 16 * 16; ++ci) {
        if (cells[ci].count == 0) continue;
        float ax = cells[ci].sumx / (float)cells[ci].count;
        float ay = cells[ci].sumy / (float)cells[ci].count;
        int px, py;
        map_pct_to_img(view_w, mw, mh, ax, ay, &px, &py);
        double sx = ((double)px / (double)XC2_MAP_SCALE - panx) * z;
        double sy = ((double)py / (double)XC2_MAP_SCALE - pany) * z;
        long dx = (long)((double)relx - sx), dy = (long)((double)rely - sy);
        long d2 = dx * dx + dy * dy;
        long rad = cells[ci].count > 1 ? 58 : 48;
        if (d2 <= rad * rad && (best < 0 || d2 < bestd)) {
            best = ci;
            bestd = d2;
        }
    }
    if (best < 0) return;
    int cx = best % 16, cy = best / 16;
    map_open_cluster_popup(s, cx, cy);
}

/* --------------------------------------------------------------------------------------------- */
/* tap handling per screen */
static void tap_map(State *s, int x, int y) {
    int rx, ry, rw, rh;
    int ui_w = (s->ui_w == XC2_W ? XC2_W : XC2_MAX_W);
    for (int i = 0; i < 5; ++i) {
        map_filter_rect(i, ui_w, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        if (i == 0 || i == 2 || i == 4) {
            if (s->filter != i || s->dd_group || s->popup_kind) {
                if (s->filter != i) s->map_off = 0;
                s->filter = i;
                s->map_pid = -1;
                close_map_overlays(s);
                s->rev++;
            }
            return;
        }
        if (s->filter != i) {
            s->filter = i;
            s->map_off = 0;
            s->map_pid = -1;
            close_map_overlays(s);
            s->dd_group = i;
            s->rev++;
        } else if (s->dd_group == i) {
            s->dd_group = 0;
            close_map_popup(s);
            s->map_pid = -1;
            s->rev++;
        } else {
            s->dd_group = i;
            close_map_popup(s);
            s->map_pid = -1;
            s->rev++;
        }
        return;
    }
    for (int i = 0; i < 2; ++i) {
        map_ed_rect(i, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        if (s->edition != i) {
            s->edition = i;
            s->region = 0;
            s->floor = 0;
            map_changed(s);
        } else if (s->dd_group || s->popup_kind) {
            close_map_overlays(s);
            s->map_pid = -1;
            s->rev++;
        }
        return;
    }
    /* Any other map-page control counts as outside the overlay: dismiss the
     * dropdown/popup first, then let the original control action run. */
    if (s->dd_group || s->popup_kind) {
        close_map_overlays(s);
        s->map_pid = -1;
        s->rev++;
    }
    /* P4.13 bottom-only three-column layout.  The entire left column is the
     * quick-layer hit area (left half = previous, right half = next); the
     * middle opens the map/region picker and the right opens the floor picker. */
    map_bottom_quick_prev_hit_rect(ui_w, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->floor > 0) {
            s->floor--;
            map_changed(s);
        }
        return;
    }
    map_bottom_quick_next_hit_rect(ui_w, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->floor + 1 < xm_region_map_count(s->edition, s->region)) {
            s->floor++;
            map_changed(s);
        }
        return;
    }
    map_bottom_map_hit_rect(ui_w, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        s->picker_edition = s->edition;
        push_screen(s, SC_REGION);
        return;
    }
    map_bottom_floor_hit_rect(ui_w, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        s->floor_off = (s->floor / 8) * 8;
        push_screen(s, SC_FLOOR);
        return;
    }
}

static void tap_book(State *s, int x, int y) {
    int rx, ry, rw, rh;
    int W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    int dx = W - XC2_W;
    book_home_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        doc_go_home(s);
        return;
    }
    for (int i = 0; i < 2; ++i) {
        book_ed_rect(i, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        if (s->book_edition != i) {
            s->book_edition = i;
            s->book_off = 0;
            s->rev++;
        }
        return;
    }
    book_search_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        memcpy(s->input, s->query, sizeof(s->input));
        s->input[63] = 0;
        s->input_target = INPUT_BOOK;
        push_screen(s, SC_KEYBOARD);
        return;
    }
    book_clear_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->query[0]) {
            s->query[0] = 0;
            s->book_off = 0;
            s->rev++;
        }
        return;
    }
    book_group_rect(&rx, &ry, &rw, &rh);
    rw += dx;
    if (in_rect(x, y, rx, ry, rw, rh)) {
        push_screen(s, SC_GROUP);
        return;
    }
    int ids[XC2_BOOK_ROWS];
    int total = 0;
    int got = xm_search_page(s->query, s->book_edition, s->book_group, s->book_off, XC2_BOOK_ROWS,
                             ids, &total);
    for (int i = 0; i < XC2_BOOK_ROWS; ++i) {
        book_row_rect(i, &rx, &ry, &rw, &rh);
        rw = W - 32;
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        if (i < got && ids[i]) open_detail(s, ids[i]);
        return;
    }
    book_pager_prev_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->book_off > 0) {
            s->book_off -= XC2_BOOK_ROWS;
            if (s->book_off < 0) s->book_off = 0;
            s->rev++;
        }
        return;
    }
    book_pager_next_rect(&rx, &ry, &rw, &rh);
    rx = W - 166;
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->book_off + XC2_BOOK_ROWS < total) {
            s->book_off += XC2_BOOK_ROWS;
            s->rev++;
        }
        return;
    }
}

static void tap_home(State *s, int x, int y) {
    int rx, ry, rw, rh, W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    home_search_rect(W, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        open_doc_search(s);
        return;
    }
    int nb = p4d_bucket_count();
    for (int i = 0; i < nb; ++i) {
        home_tile_rect(i, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            open_doc_bucket(s, i);
            return;
        }
    }
}

static void tap_doc18_area(State *s, int x, int y) {
    int W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    int rx, ry, rw, rh;
    int b = s->doc_bucket;
    if (p4d_state() != 1) return;
    doc18_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->doc_area >= 0) {
            s->doc_area = -1;
            s->doc_tab = 0;
            s->doc_off = 0;
            s->rev++;
        } else {
            pop_screen(s);
        }
        return;
    }
    doc18_search_rect(W, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        open_doc_search(s);
        return;
    }
    int ng = p4d_area_group_count(b);
    if (ng <= 0) return;
    if (s->doc_area < 0 || s->doc_area >= ng) {
        int start = s->doc_area_off;
        if (start < 0 || start >= ng) start = 0;
        for (int i = 0; i < 12; ++i) {
            if (start + i >= ng) break;
            doc18_region_tile_rect(i, W, &rx, &ry, &rw, &rh);
            if (!in_rect(x, y, rx, ry, rw, rh)) continue;
            s->doc_area = start + i;
            s->doc_tab = 0;
            s->doc_off = 0;
            s->rev++;
            return;
        }
        doc18_prev_rect(&rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            if (start >= 12) { s->doc_area_off = start - 12; s->rev++; }
            return;
        }
        doc18_next_rect(W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            if (start + 12 < ng) { s->doc_area_off = start + 12; s->rev++; }
        }
        return;
    }
    int area = s->doc_area;
    doc18_region_pick_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        s->doc_area = -1;
        s->doc_tab = 0;
        s->doc_off = 0;
        s->rev++;
        return;
    }
    if (b == 2) {
        for (int k = 0; k < 2; ++k) {
            doc18_type_tab_rect(k, &rx, &ry, &rw, &rh);
            if (!in_rect(x, y, rx, ry, rw, rh)) continue;
            if (s->doc_tab != k) {
                s->doc_tab = k;
                s->doc_off = 0;
                s->rev++;
            }
            return;
        }
    }
    int kind = b == 2 ? (s->doc_tab ? 1 : 0) : 0;
    if (kind > 1) kind = 0;
    int total = p4d_area_list_total(b, area, kind);
    doc18_list_prev_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->doc_off >= 7) { s->doc_off -= 7; s->rev++; }
        return;
    }
    doc18_list_next_rect(W, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->doc_off + 7 < total) { s->doc_off += 7; s->rev++; }
        return;
    }
    P4dEntry rows[7];
    int got = p4d_area_list_page(b, area, kind, s->doc_off, 7, rows, &total);
    for (int i = 0; i < 7; ++i) {
        doc18_list_row_rect(i, W, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        if (i < got && rows[i].id) open_detail(s, rows[i].id);
        return;
    }
}

static void open_doc_chest_entry(State *s, int id) {
    int map = -1, cx = 0, cy = 0;
    if (!d18_find_chest_cluster(id, &map, &cx, &cy)) {
        open_detail(s, id);
        return;
    }
    D18ChestRef refs[D18_MAX_CLUSTER_CHESTS];
    int n = d18_chest_cluster(map, cx, cy, refs, D18_MAX_CLUSTER_CHESTS);
    if (n < 1) {
        open_detail(s, id);
        return;
    }
    s->doc_chest_map = map;
    s->doc_chest_cx = cx;
    s->doc_chest_cy = cy;
    s->doc_chest_sel_pid = refs[0].pid;
    s->doc_chest_sel_id = refs[0].entry_id;
    for (int i = 0; i < n; ++i) {
        if (refs[i].entry_id == id) {
            s->doc_chest_sel_pid = refs[i].pid;
            s->doc_chest_sel_id = refs[i].entry_id;
            break;
        }
    }
    if (n >= 2) {
        s->doc_chest_kind = 1; /* collection list first; every chest is marked later in its own detail */
    } else {
        s->doc_chest_kind = 2;
    }
    s->rev++;
}

static void tap_doc18_chest(State *s, int x, int y) {
    int W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    int rx, ry, rw, rh;
    if (s->doc_chest_kind == 1) {
        D18ChestRef refs[D18_MAX_CLUSTER_CHESTS];
        int n = d18_chest_cluster(s->doc_chest_map, s->doc_chest_cx, s->doc_chest_cy,
                                  refs, D18_MAX_CLUSTER_CHESTS);
        if (n < 2) { s->doc_chest_kind = 0; s->rev++; return; }
        int px, py, pw, ph;
        doc18_collect_modal_rect(W, n, &px, &py, &pw, &ph);
        doc18_collect_close_rect(px, py, pw, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            s->doc_chest_kind = 0;
            s->rev++;
            return;
        }
        for (int i = 0; i < n && i < 5; ++i) {
            doc18_collect_row_rect_w(W, px, py, n, i, &rx, &ry, &rw, &rh);
            if (!in_rect(x, y, rx, ry, rw, rh)) continue;
            s->doc_chest_sel_pid = refs[i].pid;
            s->doc_chest_sel_id = refs[i].entry_id;
            s->doc_chest_kind = 2;
            s->rev++;
            return;
        }
        if (!in_rect(x, y, px, py, pw, ph)) {
            s->doc_chest_kind = 0;
            s->rev++;
        }
        return;
    }
    int px, py, pw, ph;
    int body_h = d18_chest_detail_body_h(s->doc_chest_sel_id, W);
    doc18_detail_modal_rect(W, body_h, &px, &py, &pw, &ph);
    doc18_detail_close_rect(px, py, pw, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        s->doc_chest_kind = 0;
        s->rev++;
        return;
    }
    D18ChestRef refs[D18_MAX_CLUSTER_CHESTS];
    int n = d18_chest_cluster(s->doc_chest_map, s->doc_chest_cx, s->doc_chest_cy,
                              refs, D18_MAX_CLUSTER_CHESTS);
    if (n > 1) {
        doc18_detail_back_rect(px, py, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            s->doc_chest_kind = 1;
            s->rev++;
            return;
        }
    }
    doc18_detail_mark_rect(px, py, pw, body_h, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        const char *key = xm_map_key(s->doc_chest_map);
        int slot = (key && key[0])
                       ? xc2_chest_lookup(key, xm_map_floor(s->doc_chest_map),
                                          s->doc_chest_sel_pid, s->doc_chest_sel_id)
                       : -1;
        if (slot >= 0 && slot < xc2_chest_index_count()) {
            int old = xc2_chest_slot_open(s->chest_bits, slot);
            chest_set_manual(s, slot, !old);
        }
        return;
    }
    if (!in_rect(x, y, px, py, pw, ph)) {
        s->doc_chest_kind = 0;
        s->rev++;
    }
}

static int doc_bucket_is_map(int b) {
    return b == 2 || b == 3 || b == 4 || b == 5 || b == 9;
}

static void open_detail_from_map(State *s, int id) {
    /* Keep the docs map popup state intact.  The top "返回" on the detail page
     * pops the screen and must restore the exact source popup (including its
     * map/floor/area/list page and target highlight).  "在地图查看" still clears
     * the popup explicitly. */
    if (!xm_doc_entry_visible(id)) return;
    s->doc_target_id = id;
    open_detail(s, id);
    s->detail_from_map = 1;
    s->rev++;
}

static void open_map_context_from_detail(State *s) {
    P4dEntry de;
    if (!p4d_entry_info(s->detail_id, &de) || !doc_bucket_is_map(de.bucket)) return;
    /* Return to an existing docs map context when the detail came from a
     * map popup.  This is the "在地图查看" return path, not a cross-layer jump. */
    if (s->detail_from_map && s->stack_n > 0 &&
        s->stack[s->stack_n - 1].screen == SC_DOC && s->doc_map >= 0 &&
        s->doc_bucket == de.bucket) {
        s->doc_target_id = s->detail_id;
        doc_clear_chest_popup(s);
        doc_clear_point_popup(s);
        s->detail_from_map = 0;
        s->rev++;
        pop_screen(s);
        return;
    }
    int n = xm_entry_map_count(s->detail_id);
    int first_map = -1;
    float fx = 0.0f, fy = 0.0f;
    if (n <= 0 || !xm_entry_map_point(s->detail_id, 0, &first_map, &fx, &fy) || first_map < 0)
        return;
    s->doc_bucket = de.bucket;
    s->doc_filter = 0;
    s->doc_area = -1;
    s->doc_tab = 0;
    s->doc_area_off = 0;
    s->doc_off = 0;
    s->doc_map_mode = 1;
    s->doc_target_id = s->detail_id;
    s->doc_map_ed = xm_map_edition(first_map) ? 1 : 0;
    s->doc_map = -1;
    s->doc_map_off = 0;
    s->doc_cat = -2;
    s->doc_cat_off = 0;
    doc_clear_chest_popup(s);
    doc_clear_point_popup(s);
    s->detail_from_map = 0;
    push_screen(s, SC_DOC);
    s->rev++;
}

static void doc_open_chest_marker(State *s, int map, int pid, int entry_id) {
    Xc2PointInfo pi;
    int cx = 0, cy = 0;
    if (!xm_point_get(map, pid, &pi)) return;
    d18_cell_of(pi.x, pi.y, &cx, &cy);
    D18ChestRef refs[D18_MAX_CLUSTER_CHESTS];
    int n = d18_chest_cluster(map, cx, cy, refs, D18_MAX_CLUSTER_CHESTS);
    s->doc_chest_map = map;
    s->doc_chest_cx = cx;
    s->doc_chest_cy = cy;
    s->doc_chest_sel_pid = pid;
    s->doc_chest_sel_id = entry_id;
    s->doc_chest_kind = n >= 2 ? 1 : 2;
    s->doc_target_id = entry_id;
    s->doc_point_kind = 0;
    s->rev++;
}

static void doc_open_point_popup(State *s, int map, int pid) {
    int ids[64];
    int n = d18_map_point_doc_entries(map, pid, s->doc_bucket, s->doc_area, ids, 64);
    if (n <= 0) return;
    s->doc_chest_kind = 0;
    s->doc_point_kind = (n == 1 && (s->doc_bucket == 4 || s->doc_bucket == 9)) ? 2 : 1;
    s->doc_point_map = map;
    s->doc_point_pid = pid;
    s->doc_point_off = 0;
    s->doc_target_id = ids[0];
    s->rev++;
}

static void tap_doc18_point_popup(State *s, int x, int y, int bucket) {
    int W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    int ids[64];
    int n = d18_map_point_doc_entries(s->doc_point_map, s->doc_point_pid,
                                      bucket, s->doc_area, ids, 64);
    if (n <= 0) { doc_clear_point_popup(s); s->rev++; return; }
    if (s->doc_point_kind == 2 && (bucket == 4 || bucket == 9)) {
        int content_h = bucket == 4 ? DOC18_COLLECT_FULL_H : DOC18_SALVAGE_FULL_H;
        int px, py, pw, ph, rx, ry, rw, rh;
        doc18_full_modal_rect(W, content_h, &px, &py, &pw, &ph);
        if (n > 1) {
            doc18_detail_back_rect(px, py, &rx, &ry, &rw, &rh);
            if (in_rect(x, y, rx, ry, rw, rh)) {
                s->doc_point_kind = 1;
                s->doc_point_off = 0;
                s->rev++;
                return;
            }
        }
        doc18_detail_close_rect(px, py, pw, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh) || !in_rect(x, y, px, py, pw, ph)) {
            doc_clear_point_popup(s);
            s->rev++;
            return;
        }
        if (bucket == 9) {
            int pages = p4d_salvage_page_count(s->doc_target_id);
            if (pages > 0) {
                int off = s->doc_point_off;
                if (off < 0) off = 0;
                if (off >= pages) off = pages - 1;
                doc18_full_prev_rect(px, py, pw, ph, &rx, &ry, &rw, &rh);
                if (in_rect(x, y, rx, ry, rw, rh) && off > 0) {
                    s->doc_point_off = off - 1;
                    s->rev++;
                    return;
                }
                doc18_full_next_rect(px, py, pw, ph, &rx, &ry, &rw, &rh);
                if (in_rect(x, y, rx, ry, rw, rh) && off + 1 < pages) {
                    s->doc_point_off = off + 1;
                    s->rev++;
                    return;
                }
            }
        }
        return;
    }
    if (n > 7) n = 7;
    int px, py, pw, ph;
    doc18_point_modal_rect(W, n, &px, &py, &pw, &ph);
    int rx, ry, rw, rh;
    doc18_point_close_rect(px, py, pw, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh) || !in_rect(x, y, px, py, pw, ph)) {
        doc_clear_point_popup(s);
        s->rev++;
        return;
    }
    for (int i = 0; i < n; ++i) {
        doc18_point_row_rect_w(px, py, pw, i, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        if (bucket == 4 || bucket == 9) {
            s->doc_target_id = ids[i];
            s->doc_point_kind = 2;
            s->doc_point_off = 0;
            s->rev++;
            return;
        }
        open_detail_from_map(s, ids[i]);
        return;
    }
}

static void tap_doc18_map_flow(State *s, int x, int y) {
    int W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    int b = s->doc_bucket, rx, ry, rw, rh;
    if (p4d_state() != 1) return;
    if (s->doc_area < 0 || s->doc_area >= p4d_area_group_count(b)) {
        doc18_map_back_rect(&rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) { pop_screen(s); return; }
        int groups[64];
        int ng = d18_region_visible_groups(b, groups, 64);
        int start = s->doc_area_off;
        if (start < 0 || start >= ng) start = 0;
        start = (start / 12) * 12;
        for (int i = 0; i < 12; ++i) {
            if (start + i >= ng) break;
            doc18_map_region_tile(i, W, &rx, &ry, &rw, &rh);
            if (!in_rect(x, y, rx, ry, rw, rh)) continue;
            s->doc_area = groups[start + i];
            s->doc_map = -1;
            s->doc_map_off = 0;
            s->rev++;
            return;
        }
        doc18_map_region_pager(1, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh) && start >= 12) {
            s->doc_area_off = start - 12; s->rev++; return;
        }
        doc18_map_region_pager(0, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh) && start + 12 < ng) {
            s->doc_area_off = start + 12; s->rev++; return;
        }
        return;
    }
    if (s->doc_map < 0) {
        doc18_map_back_rect(&rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            s->doc_area = -1; s->doc_map = -1; s->doc_map_off = 0; s->rev++; return;
        }
        for (int i = 0; i < 2; ++i) {
            doc18_map_range_rect(i, &rx, &ry, &rw, &rh);
            if (in_rect(x, y, rx, ry, rw, rh)) {
                s->doc_map_ed = i; s->doc_map_off = 0; s->rev++; return;
            }
        }
        int maps[128], points[128], entries[128];
        int ed = s->doc_map_ed ? 1 : 0;
        int count = d18_maps_for_region(b, s->doc_area, ed, maps, points, entries, 128);
        if (count <= 0) {
            int other = 1 - ed;
            if (d18_maps_for_region(b, s->doc_area, other, 0, 0, 0, 0) > 0) {
                doc18_map_empty_switch_rect(W, &rx, &ry, &rw, &rh);
                if (in_rect(x, y, rx, ry, rw, rh)) {
                    s->doc_map_ed = other; s->doc_map_off = 0; s->rev++;
                }
            }
            return;
        }
        int start = s->doc_map_off;
        if (start < 0) start = 0;
        if (start >= count) start = ((count - 1) / 6) * 6;
        start = (start / 6) * 6;
        for (int i = 0; i < 6; ++i) {
            if (start + i >= count) break;
            doc18_map_card_rect(i, W, &rx, &ry, &rw, &rh);
            if (!in_rect(x, y, rx, ry, rw, rh)) continue;
            s->doc_map = maps[start + i];
            s->doc_chest_kind = 0;
            s->doc_point_kind = 0;
            s->rev++;
            return;
        }
        doc18_map_list_pager(1, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh) && start >= 6) {
            s->doc_map_off = start - 6; s->rev++; return;
        }
        doc18_map_list_pager(0, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh) && start + 6 < count) {
            s->doc_map_off = start + 6; s->rev++; return;
        }
        return;
    }
    /* Map/level page. */
    doc18_map_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        s->doc_map = -1; s->doc_chest_kind = 0; s->doc_point_kind = 0; s->rev++; return;
    }
    doc18_map_view_back_ctrl(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        s->doc_map = -1; s->doc_chest_kind = 0; s->doc_point_kind = 0; s->rev++; return;
    }
    doc18_map_change_ctrl(W, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        s->doc_map = -1; s->doc_chest_kind = 0; s->doc_point_kind = 0; s->rev++; return;
    }
    int map = s->doc_map;
    int px, py, pw, ph, cx, cy, cw, ch;
    doc18_map_panel_rect(W, &px, &py, &pw, &ph);
    d18_map_content_rect(map, px + 8, py + 8, pw - 16, ph - 16, &cx, &cy, &cw, &ch);
    int n = xm_map_point_count(map, 0);
    int best = -1, best_d = 28 * 28, best_entry = 0;
    for (int i = 0; i < n; ++i) {
        Xc2PointInfo p;
        if (!xm_map_point_filtered(map, 0, i, &p)) continue;
        int ids[64];
        int cnt = d18_map_point_doc_entries(map, p.pid, b, s->doc_area, ids, 64);
        if (cnt <= 0) continue;
        int sx = cx + (int)(p.x / 100.0f * (float)cw + 0.5f);
        int sy = cy + (int)(p.y / 100.0f * (float)ch + 0.5f);
        int dx = x - sx, dy = y - sy;
        int d = dx * dx + dy * dy;
        if (d <= best_d) { best = p.pid; best_d = d; best_entry = ids[0]; }
    }
    if (best >= 0) {
        if (b == 3) doc_open_chest_marker(s, map, best, best_entry);
        else doc_open_point_popup(s, map, best);
    }
}

static void tap_doc_hub(State *s, int x, int y) {
    int W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    int b = s->doc_bucket, rx, ry, rw, rh;
    if (p4d_state() != 1) return;
    doc18_hub_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (b == 6) {
            if (s->doc_filter == 0) { pop_screen(s); return; }
            if (s->doc_cat == -2) {
                s->doc_filter = 0; s->doc_cat = -2; s->doc_cat_off = 0; s->doc_off = 0;
                s->rev++;
            } else {
                s->doc_cat = -2; s->doc_off = 0; s->rev++;
            }
        } else if (b == 12) {
            if (s->doc_cat == -2) { pop_screen(s); return; }
            s->doc_cat = -2; s->doc_off = 0; s->rev++;
        } else {
            pop_screen(s);
        }
        return;
    }
    if (b == 6 && s->doc_filter == 0) {
        for (int i = 0; i < 2; ++i) {
            doc18_entry_card_rect(i, W, &rx, &ry, &rw, &rh);
            if (!in_rect(x, y, rx, ry, rw, rh)) continue;
            s->doc_filter = i + 1;
            s->doc_cat = -2;
            s->doc_cat_off = 0;
            s->doc_off = 0;
            s->rev++;
            return;
        }
        return;
    }
    int filter = b == 6 ? (s->doc_filter == 2 ? 2 : 1) : 0;
    int is_cat_page = b == 12 ? (s->doc_cat == -2) : (b == 6 && s->doc_cat == -2);
    if (is_cat_page) {
        doc18_hub_all_rect(W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            s->doc_cat = -1; s->doc_off = 0; s->rev++; return;
        }
        int n = p4d_cat_group_count(b, filter);
        int start = s->doc_cat_off;
        if (start < 0 || start >= n) start = 0;
        start = (start / 12) * 12;
        for (int i = 0; i < 12; ++i) {
            if (start + i >= n) break;
            doc18_cat_tile_rect(i, W, &rx, &ry, &rw, &rh);
            if (!in_rect(x, y, rx, ry, rw, rh)) continue;
            s->doc_cat = start + i; s->doc_off = 0; s->rev++; return;
        }
        doc18_cat_pager(1, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh) && start >= 12) { s->doc_cat_off = start - 12; s->rev++; return; }
        doc18_cat_pager(0, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh) && start + 12 < n) { s->doc_cat_off = start + 12; s->rev++; return; }
        return;
    }
    if (b == 11) {
        int total = p4d_filter_total(11, 0);
        for (int i = 0; i < 7; ++i) {
            doc18_challenge_row_rect(i, W, &rx, &ry, &rw, &rh);
            if (!in_rect(x, y, rx, ry, rw, rh)) continue;
            P4dEntry row;
            int tot = 0;
            if (p4d_list_page(11, 0, s->doc_off + i, 1, &row, &tot) == 1)
                open_detail(s, row.id);
            return;
        }
        doc18_challenge_pager(1, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh) && s->doc_off >= 7) { s->doc_off -= 7; s->rev++; return; }
        doc18_challenge_pager(0, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh) && s->doc_off + 7 < total) { s->doc_off += 7; s->rev++; return; }
        return;
    }
    /* Flower / item / weapon list page. */
    if (in_rect(x, y, 24, 194, 320, 48) || in_rect(x, y, W - 284, 194, 260, 48)) {
        s->doc_cat = -2; s->doc_off = 0; s->rev++; return;
    }
    int total = p4d_cat_list_total(b, filter, s->doc_cat);
    for (int i = 0; i < 6; ++i) {
        doc18_hub_row_rect(i, W, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        P4dEntry row;
        int tot = 0;
        if (p4d_cat_list_page(b, filter, s->doc_cat, s->doc_off + i, 1, &row, &tot) == 1)
            open_detail(s, row.id);
        return;
    }
    doc18_hub_pager(1, W, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh) && s->doc_off >= 6) { s->doc_off -= 6; s->rev++; return; }
    doc18_hub_pager(0, W, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh) && s->doc_off + 6 < total) { s->doc_off += 6; s->rev++; return; }
}

static void tap_doc(State *s, int x, int y) {
    int rx, ry, rw, rh, W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    int b = s->doc_bucket;
    if ((b == 2 || b == 5) && !s->doc_map_mode) {
        tap_doc18_area(s, x, y);
        return;
    }
    if (b == 3 || b == 4 || b == 9 || ((b == 2 || b == 5) && s->doc_map_mode)) {
        if (b == 3 && s->doc_chest_kind) { tap_doc18_chest(s, x, y); return; }
        if (s->doc_point_kind) { tap_doc18_point_popup(s, x, y, b); return; }
        tap_doc18_map_flow(s, x, y);
        return;
    }
    if (b == 6 || b == 11 || b == 12) {
        tap_doc_hub(s, x, y);
        return;
    }
    if (s->doc_bucket == 3 && s->doc_chest_kind) {
        tap_doc18_chest(s, x, y);
        return;
    }
    doc_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        pop_screen(s);
        return;
    }
    int bucket = s->doc_bucket;
    int nf = p4d_filter_count(bucket);
    int first_filter = (bucket == 1) ? 1 : 0;
    int shown_filters = nf - first_filter;
    if (shown_filters < 1) shown_filters = 1;
    for (int i = first_filter; i < nf; ++i) {
        doc_filter_rect(i - first_filter, shown_filters, W, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        if (s->doc_filter != i) {
            s->doc_filter = i;
            s->doc_off = 0;
            s->rev++;
        }
        return;
    }
    P4dEntry rows[XC2_DOC_ROWS];
    int total = 0;
    int row_n = (bucket == 1) ? XC2_BLADE_ROWS : XC2_DOC_ROWS;
    int got = p4d_list_page(bucket, s->doc_filter, s->doc_off, row_n, rows, &total);
    for (int i = 0; i < row_n; ++i) {
        if (bucket == 1) blade_row_rect(i, W, &rx, &ry, &rw, &rh);
        else doc_row_rect_n(i, shown_filters, W, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        if (i < got && rows[i].id) {
            if (bucket == 3) open_doc_chest_entry(s, rows[i].id);
            else open_detail(s, rows[i].id);
        }
        return;
    }
    doc_prev_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->doc_off >= row_n) {
            s->doc_off -= row_n;
            s->rev++;
        }
        return;
    }
    doc_next_rect(W, &rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->doc_off + row_n < total) {
            s->doc_off += row_n;
            s->rev++;
        }
        return;
    }
}

static void do_map_jump(State *s) {
    int id = s->detail_id;
    if (xm_entry_map_count(id) <= 0) return;
    close_map_overlays(s);
    int map = 0;
    float x = 0, y = 0;
    if (!xm_entry_map_point(id, 0, &map, &x, &y)) return;
    s->edition = xm_map_edition(map);
    s->region = xm_map_region(map);
    s->floor = xm_map_floor(map);
    /* Keep the user's layer mask across map jumps (clear/all states included). */
    int mp = xm_map_id(s->edition, s->region, s->floor);
    int n = xm_map_point_count(mp, -1);
    int pid = -1, idx_found = 0;
    for (int i = 0; i < n; ++i) {
        Xc2PointInfo pi;
        if (!xm_map_point_filtered(mp, -1, i, &pi)) continue;
        if (pi.entry_id == id && abs_d((double)pi.x - x) < 0.05 && abs_d((double)pi.y - y) < 0.05) {
            pid = pi.pid;
            idx_found = i;
            break;
        }
    }
    if (pid < 0) {
        for (int i = 0; i < n; ++i) {
            Xc2PointInfo pi;
            if (!xm_map_point_filtered(mp, -1, i, &pi)) continue;
            if (pi.entry_id == id) {
                pid = pi.pid;
                idx_found = i;
                break;
            }
        }
    }
    s->map_pid = pid;
    s->map_off = pid >= 0 ? (idx_found / XC2_LIST_ROWS) * XC2_LIST_ROWS : 0;
    s->stack_n = 0;
    s->screen = SC_MAP;
    s->tab = 0;
    map_set_home(s, 2.4, x / 100.0, y / 100.0);
    s->obs_valid = 0;
    s->rev++;
    {
        uint64_t now = mono_next_ns(s);
        s->p4_wait = 0;
        s->p4_wait_target = -1;
        s->p4_wait_frames = 0;
        s->p4_manual_hold_until_ns = now + (uint64_t)XCF_MANUAL_HOLD_NS;
        follow_manual_current(s, now);
    }
}

static void tap_detail_special(State *s, int x, int y, const P4dEntry *de) {
    int rx, ry, rw, rh;
    int W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    int dx = s->ui_w - XC2_W;
    detail_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        pop_screen(s);
        return;
    }
    detail_mapjump_rect(&rx, &ry, &rw, &rh);
    rx += dx;
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (xm_entry_map_count(s->detail_id) > 0) open_map_context_from_detail(s);
        return;
    }
    if (de && de->bucket == 11) {
        int pages = xc2_special_detail_page_count(s->detail_id, W);
        detail_prev_rect(&rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            if (s->detail_page > 0) { s->detail_page--; s->rev++; }
            return;
        }
        detail_next_rect(&rx, &ry, &rw, &rh);
        rx += dx;
        if (in_rect(x, y, rx, ry, rw, rh)) {
            if (s->detail_page + 1 < pages) { s->detail_page++; s->rev++; }
            return;
        }
    }
}

static void tap_detail(State *s, int x, int y) {
    int rx, ry, rw, rh;
    int dx = s->ui_w - XC2_W;
    int local_mode = p4l_entry_state(s->detail_id) == P4L_OK;
    const char *blade_text = 0;
    int blade_tabs = 0;
    P4dEntry sde;
    if (p4d_entry_info(s->detail_id, &sde) &&
        (sde.bucket == 6 || sde.bucket == 11 || sde.bucket == 12)) {
        tap_detail_special(s, x, y, &sde);
        return;
    }
    if (local_mode) {
        P4dEntry bde;
        if (p4d_entry_info(s->detail_id, &bde) && bde.bucket == 1) {
            blade_text = p4l_text(s->detail_id);
            blade_tabs = blade_text ? xc2_blade_section_count(blade_text) : 0;
        }
    }
    int blade_local = blade_tabs > 0;
    detail_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        pop_screen(s);
        return;
    }
    detail_mapjump_rect(&rx, &ry, &rw, &rh);
    rx += dx;
    if (in_rect(x, y, rx, ry, rw, rh)) {
        open_map_context_from_detail(s);
        return;
    }
    /* Task image gallery: < / > cycle the packed 400x225 frames. */
    if (local_mode && !blade_local) {
        int gcnt = p4l_gallery_count(s->detail_id);
        if (gcnt > 1) {
            int gix = s->ui_w - 576;
            if (in_rect(x, y, gix + 8, 616, 60, 40)) {
                if (s->detail_img > 0) { s->detail_img--; s->rev++; }
                return;
            }
            if (in_rect(x, y, gix + 536 - 68, 616, 60, 40)) {
                if (s->detail_img < gcnt - 1) { s->detail_img++; s->rev++; }
                return;
            }
        }
    }
    if (blade_local) {
        xc2_blade_tab_left_rect(&rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            if (s->detail_tab_off > 0) {
                s->detail_tab_off--;
                s->rev++;
            }
            return;
        }
        xc2_blade_tab_right_rect(s->ui_w, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            Xc2BladeTabHit bh[32];
            int bnh = xc2_blade_tabs_layout(blade_text, s->detail_tab_off, s->ui_w, bh, 32);
            if (bnh > 0 && s->detail_tab_off + bnh < blade_tabs) {
                s->detail_tab_off++;
                s->rev++;
            }
            return;
        }
        Xc2BladeTabHit bh[32];
        int bnh = xc2_blade_tabs_layout(blade_text, s->detail_tab_off, s->ui_w, bh, 32);
        for (int k = 0; k < bnh; ++k) {
            if (!in_rect(x, y, bh[k].x, bh[k].y, bh[k].w, bh[k].h)) continue;
            if (s->detail_tab != bh[k].tab) {
                s->detail_tab = bh[k].tab;
                s->detail_page = 0;
                s->rev++;
            }
            return;
        }
    }
    int ntab = xm_tab_count(s->detail_id);
    detail_tab_left_rect(&rx, &ry, &rw, &rh);
    if (!local_mode && in_rect(x, y, rx, ry, rw, rh)) {
        if (s->detail_tab_off > 0) {
            s->detail_tab_off--;
            s->rev++;
        }
        return;
    }
    detail_tab_right_rect(&rx, &ry, &rw, &rh);
    rx += dx;
    if (!local_mode && in_rect(x, y, rx, ry, rw, rh)) {
        if (s->detail_tab_off < ntab - 1) {
            s->detail_tab_off++;
            s->rev++;
        }
        return;
    }
    if (!blade_local) {
        detail_raw_rect(&rx, &ry, &rw, &rh);
        rx += dx;
        if (in_rect(x, y, rx, ry, rw, rh)) {
            s->detail_raw = !s->detail_raw;
            s->detail_page = 0;
            s->rev++;
            return;
        }
        detail_spoiler_rect(&rx, &ry, &rw, &rh);
        rx += dx;
        if (in_rect(x, y, rx, ry, rw, rh)) {
            s->detail_reveal = !s->detail_reveal;
            s->detail_page = 0;
            s->rev++;
            return;
        }
    }
    if (!local_mode) {
        Xc2TabHit hits[48];
        int nh = xc2_detail_tabs_layout(s->detail_id, s->detail_tab_off, hits, 48);
        for (int i = 0; i < nh; ++i) {
            if (in_rect(x, y, hits[i].x, hits[i].y, hits[i].w, hits[i].h)) {
                if (s->detail_tab != hits[i].tab) {
                    s->detail_tab = hits[i].tab;
                    s->detail_page = 0;
                    s->rev++;
                }
                return;
            }
        }
    }
    detail_prev_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->detail_page > 0) {
            s->detail_page--;
            s->rev++;
        }
        return;
    }
    detail_next_rect(&rx, &ry, &rw, &rh);
    rx += dx;
    if (in_rect(x, y, rx, ry, rw, rh)) {
        int pages = detail_pages(s);
        if (s->detail_page < pages - 1) {
            s->detail_page++;
            s->rev++;
        }
        return;
    }
}

static void kb_key_tap(State *s, int row, int col) {
    static const char *row0 = "1234567890";
    static const char *row1 = "qwertyuiop";
    static const char *row2 = "asdfghjkl";
    static const char *row3 = "zxcvbnm";
    size_t len = strlen(s->input);
    char ch = 0;
    int action = 0; /* 1 backspace, 2 clear, 3 confirm */
    if (row == 0)
        ch = row0[col];
    else if (row == 1)
        ch = row1[col];
    else if (row == 2) {
        if (col < 9)
            ch = row2[col];
        else
            action = 1;
    } else {
        if (col < 7)
            ch = row3[col];
        else if (col == 7)
            action = 2;
        else if (col == 8)
            ch = ' ';
        else
            action = 3;
    }
    if (action == 1) {
        if (len > 0) {
            s->input[len - 1] = 0;
            s->rev++;
        }
    } else if (action == 2) {
        if (len > 0) {
            s->input[0] = 0;
            s->rev++;
        }
    } else if (action == 3) {
        memcpy(s->query, s->input, sizeof(s->query));
        s->query[63] = 0;
        s->book_off = 0;
        pop_screen(s);
    } else if (ch) {
        if (len < 55) {
            s->input[len] = ch;
            s->input[len + 1] = 0;
            s->rev++;
        }
    }
}

static void tap_keyboard(State *s, int x, int y) {
    int rx, ry, rw, rh;
    kb_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        pop_screen(s);
        return;
    }
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 10; ++col) {
            kb_key_rect(row, col, &rx, &ry, &rw, &rh);
            if (in_rect(x, y, rx, ry, rw, rh)) {
                kb_key_tap(s, row, col);
                return;
            }
        }
}

static void tap_region(State *s, int x, int y) {
    int rx, ry, rw, rh;
    region_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        pop_screen(s);
        return;
    }
    for (int i = 0; i < 2; ++i) {
        region_ed_rect(i, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            if (s->picker_edition != i) {
                s->picker_edition = i;
                s->rev++;
            }
            return;
        }
    }
    int ed = s->picker_edition;
    int n = xm_region_count(ed);
    if (n > 16) n = 16;
    for (int i = 0; i < n; ++i) {
        region_tile_rect(i, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        s->edition = ed;
        s->region = i;
        s->floor = 0;
        /* Keep the user's layer mask across map changes. */
        s->tab = 0;
        s->stack_n = 0;
        s->screen = SC_MAP;
        s->floor_off = 0;
        map_changed(s);
        return;
    }
}

static void tap_floor(State *s, int x, int y) {
    int rx, ry, rw, rh;
    floor_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        pop_screen(s);
        return;
    }
    int n = xm_region_map_count(s->edition, s->region);
    for (int i = 0; i < 8; ++i) {
        floor_tile_rect(i, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        int f = s->floor_off + i;
        if (f < 0 || f >= n) return;
        s->floor = f;
        /* Keep the user's layer mask across floor changes. */
        s->tab = 0;
        s->stack_n = 0;
        s->screen = SC_MAP;
        map_changed(s);
        return;
    }
    floor_prev_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->floor_off >= 8) {
            s->floor_off -= 8;
            s->rev++;
        }
        return;
    }
    floor_next_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        if (s->floor_off + 8 < n) {
            s->floor_off += 8;
            s->rev++;
        }
        return;
    }
}

static void tap_group(State *s, int x, int y) {
    int rx, ry, rw, rh;
    group_back_rect(&rx, &ry, &rw, &rh);
    if (in_rect(x, y, rx, ry, rw, rh)) {
        pop_screen(s);
        return;
    }
    int tiles = xm_group_count(s->book_edition) + 1;
    if (tiles > 16) tiles = 16;
    for (int i = 0; i < tiles; ++i) {
        group_tile_rect(i, &rx, &ry, &rw, &rh);
        if (!in_rect(x, y, rx, ry, rw, rh)) continue;
        int g = i - 1;
        s->book_group = g;
        s->book_off = 0;
        pop_screen(s);
        return;
    }
}

static void do_tap(State *s, int x, int y) {
    int W = s->ui_w == XC2_W ? XC2_W : XC2_MAX_W;
    for (int i = 0; i < XC2_TOP_TABS; ++i) {
        int rx, ry, rw, rh;
        top_tab_rect_w(i, W, &rx, &ry, &rw, &rh);
        if (in_rect(x, y, rx, ry, rw, rh)) {
            open_top(s, i);
            return;
        }
    }
    switch (s->screen) {
        case SC_MAP: tap_map(s, x, y); break;
        case SC_BOOK: tap_book(s, x, y); break;
        case SC_DETAIL: tap_detail(s, x, y); break;
        case SC_KEYBOARD: tap_keyboard(s, x, y); break;
        case SC_REGION: tap_region(s, x, y); break;
        case SC_FLOOR: tap_floor(s, x, y); break;
        case SC_GROUP: tap_group(s, x, y); break;
        case SC_HOME: tap_home(s, x, y); break;
        case SC_DOC: tap_doc(s, x, y); break;
        default: break;
    }
}

/* direction: 0 up, 1 down, 2 left, 3 right */
static void do_swipe(State *s, int dir) {
    if (s->screen == SC_DOC) {
        int db = s->doc_bucket;
        if (db == 3 || db == 4 || db == 9 || ((db == 2 || db == 5) && s->doc_map_mode)) {
            if (p4d_state() != 1) return;
            if (s->doc_area < 0 || s->doc_area >= p4d_area_group_count(db)) {
                int ng = d18_region_visible_count(db);
                int start = s->doc_area_off;
                if (start < 0 || start >= ng) start = 0;
                if (dir == 0 && start + 12 < ng) { s->doc_area_off = start + 12; s->rev++; }
                else if (dir == 1 && start >= 12) { s->doc_area_off = start - 12; s->rev++; }
                return;
            }
            if (s->doc_map < 0) {
                int count = d18_maps_for_region(db, s->doc_area, s->doc_map_ed ? 1 : 0,
                                                0, 0, 0, 0);
                int start = s->doc_map_off;
                if (start < 0 || start >= count) start = 0;
                start = (start / 6) * 6;
                if (dir == 0 && start + 6 < count) { s->doc_map_off = start + 6; s->rev++; }
                else if (dir == 1 && start >= 6) { s->doc_map_off = start - 6; s->rev++; }
            }
            return;
        }
        if (db == 6 || db == 11 || db == 12) {
            if (p4d_state() != 1) return;
            if (db == 6 && s->doc_filter == 0) return;
            if (db == 11) {
                int total = p4d_filter_total(11, 0);
                if (dir == 0 && s->doc_off + 7 < total) { s->doc_off += 7; s->rev++; }
                else if (dir == 1 && s->doc_off >= 7) { s->doc_off -= 7; s->rev++; }
                return;
            }
            int filter = db == 6 ? (s->doc_filter == 2 ? 2 : 1) : 0;
            if (s->doc_cat == -2) {
                int n = p4d_cat_group_count(db, filter);
                int start = s->doc_cat_off;
                if (start < 0 || start >= n) start = 0;
                start = (start / 12) * 12;
                if (dir == 0 && start + 12 < n) { s->doc_cat_off = start + 12; s->rev++; }
                else if (dir == 1 && start >= 12) { s->doc_cat_off = start - 12; s->rev++; }
            } else {
                int total = p4d_cat_list_total(db, filter, s->doc_cat);
                if (dir == 0 && s->doc_off + 6 < total) { s->doc_off += 6; s->rev++; }
                else if (dir == 1 && s->doc_off >= 6) { s->doc_off -= 6; s->rev++; }
            }
            return;
        }
        if (s->doc_bucket == 2 || s->doc_bucket == 5) {
            if (p4d_state() != 1) return;
            int b = s->doc_bucket;
            if (s->doc_area < 0 || s->doc_area >= p4d_area_group_count(b)) {
                int ng = p4d_area_group_count(b);
                if (dir == 0 && s->doc_area_off + 12 < ng) {
                    s->doc_area_off += 12;
                    s->rev++;
                } else if (dir == 1 && s->doc_area_off >= 12) {
                    s->doc_area_off -= 12;
                    s->rev++;
                }
                return;
            }
            int kind = b == 2 ? (s->doc_tab ? 1 : 0) : 0;
            int total = p4d_area_list_total(b, s->doc_area, kind);
            if (dir == 0 && s->doc_off + 7 < total) {
                s->doc_off += 7;
                s->rev++;
            } else if (dir == 1 && s->doc_off >= 7) {
                s->doc_off -= 7;
                s->rev++;
            }
            return;
        }
        if (s->doc_bucket == 3 && s->doc_chest_kind) return;
        int total = p4d_list_total(s->doc_bucket, s->doc_filter);
        if (dir == 0 && s->doc_off + XC2_DOC_ROWS < total) {
            s->doc_off += XC2_DOC_ROWS;
            s->rev++;
        } else if (dir == 1 && s->doc_off >= XC2_DOC_ROWS) {
            s->doc_off -= XC2_DOC_ROWS;
            s->rev++;
        }
        return;
    }
    if (s->screen == SC_BOOK) {
        int total = 0;
        xm_search_page(s->query, s->book_edition, s->book_group, 0, 0, 0, &total);
        if (dir == 0 && s->book_off + XC2_BOOK_ROWS < total) {
            s->book_off += XC2_BOOK_ROWS;
            s->rev++;
        } else if (dir == 1 && s->book_off > 0) {
            s->book_off -= XC2_BOOK_ROWS;
            if (s->book_off < 0) s->book_off = 0;
            s->rev++;
        }
        return;
    }
    if (s->screen == SC_MAP && s->popup_kind) {
        if (dir != 0 && dir != 1) return;
        int map = xm_map_id(s->edition, s->region, s->floor);
        XmMapFilter flt = map_filter_ctx(s);
        P415Section sections[P415_TABLE_MAX_SECTIONS];
        P415Summary sum;
        P415Metrics met;
        (void)popup_layout_state(s, map, &flt, sections,
                                 P415_TABLE_MAX_SECTIONS, &sum);
        p415_metrics(s->ui_w, &sum, &met);
        int max_off = p415_scroll_limit(&met);
        if (max_off <= 0) return;
        int off = s->popup_off;
        if (dir == 0) off += XC2_TABLE_SCROLL_STEP;
        else if (dir == 1) off -= XC2_TABLE_SCROLL_STEP;
        if (off < 0) off = 0;
        if (off > max_off) off = max_off;
        s->popup_xoff = 0;
        if (off != s->popup_off) {
            s->popup_off = off;
            s->rev++;
        }
        return;
    }
    if (s->screen == SC_MAP) {
        int map = xm_map_id(s->edition, s->region, s->floor);
        XmMapFilter flt = map_filter_ctx(s);
        int count = xm_map_point_count_ex(map, &flt);
        if (dir == 0 && s->map_off + XC2_LIST_ROWS < count) {
            s->map_off += XC2_LIST_ROWS;
            s->rev++;
        } else if (dir == 1 && s->map_off > 0) {
            s->map_off -= XC2_LIST_ROWS;
            if (s->map_off < 0) s->map_off = 0;
            s->rev++;
        }
        return;
    }
    if (s->screen == SC_DETAIL) {
        P4dEntry sde;
        if (p4d_entry_info(s->detail_id, &sde) &&
            (sde.bucket == 6 || sde.bucket == 11 || sde.bucket == 12)) {
            if (sde.bucket == 11) {
                int pages = xc2_special_detail_page_count(s->detail_id,
                                                           s->ui_w == XC2_W ? XC2_W : XC2_MAX_W);
                if (dir == 0 && s->detail_page + 1 < pages) { s->detail_page++; s->rev++; }
                else if (dir == 1 && s->detail_page > 0) { s->detail_page--; s->rev++; }
            }
            return;
        }
        int ntab = xm_tab_count(s->detail_id);
        if (dir == 2) { /* swipe left: next tab */
            if (s->detail_tab + 1 < ntab) {
                s->detail_tab++;
                if (s->detail_tab >= s->detail_tab_off + 4) s->detail_tab_off = s->detail_tab;
                s->detail_page = 0;
                s->rev++;
            }
        } else if (dir == 3) {
            if (s->detail_tab > 0) {
                s->detail_tab--;
                if (s->detail_tab < s->detail_tab_off) s->detail_tab_off = s->detail_tab;
                s->detail_page = 0;
                s->rev++;
            }
        } else if (dir == 0) {
            int pages = detail_pages(s);
            if (s->detail_page < pages - 1) {
                s->detail_page++;
                s->rev++;
            }
        } else if (dir == 1) {
            if (s->detail_page > 0) {
                s->detail_page--;
                s->rev++;
            }
        }
        return;
    }
    if (s->screen == SC_FLOOR) {
        int n = xm_region_map_count(s->edition, s->region);
        if (dir == 0 && s->floor_off + 8 < n) {
            s->floor_off += 8;
            s->rev++;
        } else if (dir == 1 && s->floor_off >= 8) {
            s->floor_off -= 8;
            s->rev++;
        }
    }
}

/* --------------------------------------------------------------------------------------------- */
/* ABI callbacks */
static EdenDsmodBool SupportsBuild(const char *build_hex) {
    if (!build_hex) return EDEN_DSMOD_FALSE;
    size_t n = strlen(build_hex);
    if (n != 64) return EDEN_DSMOD_FALSE;
    for (size_t i = 0; i < n; ++i)
        if (!is_hex(build_hex[i])) return EDEN_DSMOD_FALSE;
    const char *want = XC2_BUILD_PREFIX;
    for (size_t i = 0; i < 16; ++i)
        if (upper_hex(build_hex[i]) != upper_hex(want[i])) return EDEN_DSMOD_FALSE;
    return EDEN_DSMOD_TRUE;
}

static void reset_state(void) {
    memset(&g, 0, sizeof(g));
    g.rev = 1;
    g.screen = SC_MAP;
    g.tab = 0;
    g.edition = 0;
    g.region = 0;
    g.floor = 0;
    g.filter = 3; /* P4.3 bug B: first entry defaults to 采集/宝箱 (low-noise layer) */
    g.enemy_mask = (int)xm_filter_default_mask(1);
    g.collect_mask = (int)xm_filter_default_mask(3);
    g.dd_group = 0;
    g.popup_kind = 0;
    g.popup_pid = -1;
    g.popup_cx = -1;
    g.popup_cy = -1;
    g.popup_off = 0;
    g.popup_xoff = 0;
    g.popup_grid = -1;
    g.popup_chest_idx = 0;
    g.live_bucket = 0;
    g.view_zoom_valid = 0;
    g.last_view_zoom = 0.0;
    g.recluster_count = 0;
    g.chest_loaded = 0;
    g.chest_apply_chunk = -1;
    g.map_off = 0;
    g.map_pid = -1;
    g.book_edition = 0;
    g.book_group = -1;
    g.home_z = 1.0;
    g.home_cx = 0.5;
    g.home_cy = 0.5;
    g.reset_token = 1;
    g.saved_valid = 0;
    g.obs_valid = 0;
    g.stack_n = 0;
    g.p23_enabled = 0;
    g.p23_paused = 0;
    g.ui_w = XC2_MAX_W;
    g.p4_wait_target = -1;
    g.p4_wait_cand = -1;
    g.p4_confirmed_target = -1;
    g.doc_bucket = -1;
    g.doc_area = -1;
    g.doc_tab = 0;
    g.doc_area_off = 0;
    g.doc_chest_kind = 0;
    g.doc_chest_map = -1;
    g.doc_chest_cx = -1;
    g.doc_chest_cy = -1;
    g.doc_chest_sel_pid = -1;
    g.doc_chest_sel_id = 0;
    g.doc_map_mode = 0;
    g.doc_target_id = 0;
    g.doc_map_ed = 0;
    g.doc_map = -1;
    g.doc_map_off = 0;
    g.doc_cat = -2;
    g.doc_cat_off = 0;
    g.doc_point_kind = 0;
    g.doc_point_map = -1;
    g.doc_point_pid = -1;
    g.doc_point_off = 0;
    g.detail_from_map = 0;
    g.p23_candidate = -1;
    g.p23_classify = P23_R_DISABLED;
    g.p23_sticky_cand = -1;
    g.p4_wait_since_ns = 0;
    for (int i = 0; i < P23_CANDIDATE_COUNT; ++i) g.p23_map_id[i] = -1;
}

static void *Create(const EdenDsmodHostApi *host, const char *config_json) {
    (void)config_json;
    if (!host) return NULL;
    if (host->abi_version != EDEN_DSMOD_MODULE_ABI_VERSION) return NULL;
    if (host->abi_hash != EDEN_DSMOD_MODULE_ABI_HASH) return NULL;
    if (host->struct_size < sizeof(EdenDsmodHostApi)) return NULL;
    if (host->title_id != XC2_TITLE_ID) return NULL;
    if (memcmp(host->build_id, kBuildPrefixBytes, 8) != 0) return NULL;
    if (!host->publish_i64 || !host->publish_text || !host->read_romfs) return NULL;
    reset_state();
    xm_tick_begin(host);
    if (!xm_ready()) {
        if (host->log) host->log(host->userdata, EDEN_DSMOD_LOG_ERROR,
                                 "XC2-Duo P2.3 data backend did not become ready");
        return NULL;
    }
    g.ready = 1;
    (void)xc2_chest_index_ensure();
    p23_resolve_maps(&g);
    p23_fill_specs(&g);
    {
        xcf_config fcfg;
        xcf_config_init(&fcfg);
        fcfg.region = follow_region_const();
        fcfg.maps = g.follow_maps;
        fcfg.map_count = P23_CANDIDATE_COUNT;
        int all_maps = 1;
        for (int i = 0; i < P23_CANDIDATE_COUNT; ++i)
            if (g.p23_map_id[i] < 0) all_maps = 0;
        g.follow_ready = (all_maps && xcf_p23_init_direct_jp(&g.follow, &fcfg)) ? 1 : 0;
        if (g.follow_ready) {
            uint64_t now = mono_next_ns(&g);
            follow_control(&g, now);
            p23_commit_display(&g, now, 1);
        }
    }
    if (host->log) {
        char msg[200];
        snprintf(msg, sizeof(msg),
                 "XC2-Duo P4 %s v%s created: read-only preview candidate, default off (data %s)",
                 XC2_REGION, XC2_VERSION, xm_version());
        host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
    }
    return &g;
}

static void Destroy(void *inst) {
    if (inst == &g) g.ready = 0;
}

static void Sample(void *inst, const EdenDsmodHostApi *host) {
    State *s = (State *)inst;
    if (!s || s != &g || !s->ready || !host) return;
    if (!host->publish_i64 || !host->publish_text) return;
    g_host_copy = *host;
    g_host_copy_ok = 1;
    xm_tick_begin(host);
    if (host->get_i64) {
        int64_t alt = host->get_i64(host->userdata, "@screen.canvas_alt", 0);
        s->ui_w = alt ? XC2_W : XC2_MAX_W;
    }
    /* Track the host pan_zoom view (published names use the @view_* snapshot keys). */
    if (host->get_f64) {
        double z = host->get_f64(host->userdata, "@view_zoom:mapview", -1.0);
        double px = host->get_f64(host->userdata, "@view_pan_x:mapview", -1.0);
        double py = host->get_f64(host->userdata, "@view_pan_y:mapview", -1.0);
        if (z > 0.01 && z < 100.0) {
            /* The host stores pan as left after a gesture (may overshoot); DrawImage clamps
             * it to [0, W - W/z] when painting. Track the drawn (clamped) pan so hit testing
             * and the restored view agree with what the player actually sees. */
            int view_w = xc2_map_view_w(s->ui_w);
            double max_px = (double)view_w - (double)view_w / z;
            double max_py = (double)XC2_MAP_H - (double)XC2_MAP_H / z;
            if (max_px < 0.0) max_px = 0.0;
            if (max_py < 0.0) max_py = 0.0;
            if (px < 0.0) px = 0.0;
            if (py < 0.0) py = 0.0;
            if (px > max_px) px = max_px;
            if (py > max_py) py = max_py;
            s->obs_valid = 1;
            s->obs_z = z;
            s->obs_px = px;
            s->obs_py = py;
        }
    }
    chest_sync_from_host(s, host);
    {
        double zl = (s->obs_valid && s->obs_z > 0.01) ? s->obs_z : s->home_z;
        int nb = xc2_zoom_mode_next(s->live_bucket, zl);
        if (s->zoom_snap_wait > 0) {
            s->zoom_snap_wait--;
            if (nb != s->live_bucket) nb = s->live_bucket;
        }
        int zoom_moved = 0;
        if (!s->view_zoom_valid) {
            s->view_zoom_valid = 1;
            s->last_view_zoom = zl;
        } else {
            zoom_moved = abs_d(zl - s->last_view_zoom) > 0.005;
        }
        int had_overlay = s->popup_kind || s->dd_group;
        if (nb != s->live_bucket) {
            close_map_overlays(s);
            s->map_pid = -1;
            s->live_bucket = nb;
            s->recluster_count++;
            s->rev++;
            char msg[192];
            snprintf(msg, sizeof(msg),
                     "P4.17 zoom recompute mode=%s zoom_x1000=%d recomputes=%d "
                     "popup_cleared=%d",
                     nb ? "split" : "cluster", (int)(zl * 1000.0 + 0.5),
                     s->recluster_count, had_overlay);
            p416_log(msg);
        } else if (had_overlay && zoom_moved) {
            close_map_overlays(s);
            s->map_pid = -1;
            s->rev++;
            char msg[160];
            snprintf(msg, sizeof(msg),
                     "P4.17 zoom changed mode=%s zoom_x1000=%d popup_cleared=1",
                     nb ? "split" : "cluster", (int)(zl * 1000.0 + 0.5));
            p416_log(msg);
        }
        s->last_view_zoom = zl;
    }
    {
        uint64_t now = mono_next_ns(s);
        follow_control(s, now);
        {
            uint32_t pm = follow_pause_for_screen(s->screen);
            if (s->p23_enabled && !s->p23_paused && pm != 0u) {
                if (!s->p23_page_logged && host->log) {
                    char msg[192];
                    snprintf(msg, sizeof(msg),
 "P4 page pause screen=%d pause_mask=%u read_source=PAUSED old_marker=cleared",
                             s->screen, (unsigned)pm);
                    host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
                }
                s->p23_page_logged = 1;
                s->p23_resume_watch = 2;
            } else if (s->p23_page_logged && pm == 0u) {
                if (host->log) {
                    char msg[192];
                    snprintf(msg, sizeof(msg),
 "P4 page resume screen=%d read_source=ACTIVE old_sample_discarded=1 waiting=2 fresh consistent frames",
                             s->screen);
                    host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
                }
                s->p23_page_logged = 0;
                s->p23_resume_watch = 2;
            }
        }
        p23_observe(s, host, now);
        p23_commit_display(s, now, 0);
    }
    char ui_key[2048];
    char map_key[2048];
    char hint_key[2048];
    build_ui_key(s, ui_key, sizeof(ui_key));
    build_map_key(s, map_key, sizeof(map_key));
    build_hint_key(s, hint_key, sizeof(hint_key));
    if (!s->last_ui_key[0] || strcmp(ui_key, s->last_ui_key) != 0) {
        copy_cstr(s->last_ui_key, sizeof(s->last_ui_key), ui_key);
        s->ui_keys_emitted++;
    }
    if (!s->last_map_key[0] || strcmp(map_key, s->last_map_key) != 0) {
        copy_cstr(s->last_map_key, sizeof(s->last_map_key), map_key);
        s->map_keys_emitted++;
    }
    if (!s->last_hint_key[0] || strcmp(hint_key, s->last_hint_key) != 0) {
        copy_cstr(s->last_hint_key, sizeof(s->last_hint_key), hint_key);
        s->hint_keys_emitted++;
    }
    char state_text[512];
    snprintf(state_text, sizeof(state_text),
             "screen=%d tab=%d ed=%d reg=%d flr=%d flt=%d moff=%d pid=%d bid=%d bgrp=%d boff=%d "
             "did=%d dtab=%d dpg=%d draw=%d drev=%d stk=%d dck=%d df=%d doff=%d ui=%d p4wait=%d "
             "em=%d cm=%d ddg=%d pop=%d pkind=%d pcx=%d pcy=%d poff=%d pxoff=%d "
             "zb=%d pg=%d chest=%d/%d",
             s->screen, s->tab, s->edition, s->region, s->floor, s->filter, s->map_off, s->map_pid,
             s->book_edition, s->book_group, s->book_off, s->detail_id, s->detail_tab,
             s->detail_page, s->detail_raw, s->detail_reveal, s->stack_n,
             s->doc_bucket, s->doc_filter, s->doc_off,
             s->ui_w == XC2_W ? XC2_W : XC2_MAX_W, s->p4_wait,
             s->enemy_mask, s->collect_mask, s->dd_group, s->popup_pid,
             s->popup_kind, s->popup_cx, s->popup_cy, s->popup_off, s->popup_xoff,
             s->live_bucket, s->popup_grid, s->chest_loaded, chest_is_saved(s));
    /* Diagnostics for the local host-simulation tests: recompute only when a tap/action
     * changed state (not every tick). */
    static int s_diag_rev = -1;
    static int d_book_total = 0, d_map_count = 0, d_tabs = 0, d_pages = 0;
    static int d_map_popup_count = 0, d_map_popup_lines = 0;
    static int d_map_popup_chests = 0, d_popup_chest_slot = -1, d_popup_chest_open = 0;
    static int d_doc_total = 0, d_doc_first = 0;
    static char d_tabname[128] = "";
    static int d_blade_sections = 0, d_blade_section = -1;
    static char d_blade_section_name[64] = "";
    static int d_blade_vis = 0;
    static int d_blade_tab_x[8], d_blade_tab_w[8];
    if (s_diag_rev != s->rev) {
        s_diag_rev = s->rev;
        d_book_total = 0;
        d_map_count = 0;
        d_map_popup_count = 0;
        d_map_popup_lines = 0;
        d_map_popup_chests = 0;
        d_popup_chest_slot = -1;
        d_popup_chest_open = 0;
        d_tabs = 0;
        d_pages = 0;
        d_doc_total = 0;
        d_doc_first = 0;
        d_tabname[0] = 0;
        d_blade_sections = 0;
        d_blade_section = -1;
        d_blade_section_name[0] = 0;
        d_blade_vis = 0;
        if (s->screen == SC_BOOK || s->screen == SC_KEYBOARD) {
            int t = 0;
            xm_search_page(s->query, s->book_edition, s->book_group, 0, 0, 0, &t);
            d_book_total = t;
        }
        if (s->screen == SC_MAP) {
            int map = xm_map_id(s->edition, s->region, s->floor);
            XmMapFilter flt = map_filter_ctx(s);
            d_map_count = xm_map_point_count_ex(map, &flt);
            if (s->popup_kind == 2) {
                P415Section sections[P415_TABLE_MAX_SECTIONS];
                P415Summary sum;
                int got = popup_layout_state(s, map, &flt, sections,
                                             P415_TABLE_MAX_SECTIONS, &sum);
                d_map_popup_count = sum.total_entries;
                d_map_popup_lines = sum.collect_rows + sum.chest_rows + sum.other;
                d_map_popup_chests = 0;
                for (int i = 0; i < got; ++i) {
                    if (sections[i].kind != P415_SECTION_CHEST) continue;
                    int slot = xc2_chest_lookup(xm_map_key(map), xm_map_floor(map),
                                                sections[i].pid, sections[i].entry_id);
                    if (d_map_popup_chests == 0) d_popup_chest_slot = slot;
                    d_map_popup_chests++;
                }
                if (d_map_popup_chests > 0) {
                    d_popup_chest_open = xc2_chest_slot_open(s->chest_bits,
                                                             d_popup_chest_slot);
                }
            }
        }
        if (s->screen == SC_DETAIL && s->detail_id > 0) {
            d_tabs = xm_tab_count(s->detail_id);
            const char *tn = xm_tab_title(s->detail_id, s->detail_tab);
            snprintf(d_tabname, sizeof(d_tabname), "%s", tn ? tn : "");
            d_pages = detail_pages(s);
            P4dEntry bde;
            if (p4d_entry_info(s->detail_id, &bde) && bde.bucket == 1) {
                const char *bt = p4l_text(s->detail_id);
                if (bt) d_blade_sections = xc2_blade_section_count(bt);
                if (d_blade_sections > 0) {
                    d_blade_section = s->detail_tab;
                    if (d_blade_section < 0 || d_blade_section >= d_blade_sections) d_blade_section = 0;
                    xc2_blade_section_name(bt, d_blade_section, d_blade_section_name,
                                           sizeof(d_blade_section_name));
                    Xc2BladeTabHit bh[8];
                    d_blade_vis = xc2_blade_tabs_layout(bt, s->detail_tab_off, s->ui_w, bh, 8);
                    for (int bi = 0; bi < d_blade_vis; ++bi) {
                        d_blade_tab_x[bi] = bh[bi].x;
                        d_blade_tab_w[bi] = bh[bi].w;
                    }
                }
            }
        }
        if (s->screen == SC_HOME || s->screen == SC_DOC) {
            P4dEntry de;
            if (p4d_list_page(s->doc_bucket, s->doc_filter, s->doc_off, 1, &de, &d_doc_total))
                d_doc_first = de.id;
        }
    }
    host->publish_i64(host->userdata, "xc2.ready", 1);
    host->publish_i64(host->userdata, "xc2.rev", s->rev);
    host->publish_i64(host->userdata, "xc2.screen", s->screen);
    host->publish_i64(host->userdata, "xc2.tab", s->tab);
    host->publish_i64(host->userdata, "xc2.map.on", s->screen == SC_MAP ? 1 : 0);
    host->publish_i64(host->userdata, "xc2.map.rst", s->reset_token);
    host->publish_f64(host->userdata, "xc2.map.hz", s->home_z);
    host->publish_f64(host->userdata, "xc2.map.hcx", s->home_cx);
    host->publish_f64(host->userdata, "xc2.map.hcy", s->home_cy);
    host->publish_i64(host->userdata, "xc2.map.pid", s->map_pid);
    host->publish_i64(host->userdata, "xc2.map.enemy_mask", s->enemy_mask);
    host->publish_i64(host->userdata, "xc2.map.collect_mask", s->collect_mask);
    host->publish_i64(host->userdata, "xc2.map.dd_group", s->dd_group);
    host->publish_i64(host->userdata, "xc2.map.popup_pid", s->popup_pid);
    host->publish_i64(host->userdata, "xc2.map.popup_kind", s->popup_kind);
    host->publish_i64(host->userdata, "xc2.map.popup_closed", s->popup_kind == 0 ? 1 : 0);
    host->publish_i64(host->userdata, "xc2.map.popup_cx", s->popup_cx);
    host->publish_i64(host->userdata, "xc2.map.popup_cy", s->popup_cy);
    host->publish_i64(host->userdata, "xc2.map.popup_off", s->popup_off);
    host->publish_i64(host->userdata, "xc2.map.popup_xoff", s->popup_xoff);
    host->publish_i64(host->userdata, "xc2.map.popup_count", d_map_popup_count);
    host->publish_i64(host->userdata, "xc2.map.popup_lines", d_map_popup_lines);
    {
        Xc2ZoomProfile zp;
        xc2_zoom_profile_bucket(s->live_bucket, &zp);
        host->publish_i64(host->userdata, "xc2.map.zoom_bucket", s->live_bucket);
        host->publish_i64(host->userdata, "xc2.map.cluster_mode", s->live_bucket);
        host->publish_i64(host->userdata, "xc2.map.grid", zp.grid);
        host->publish_i64(host->userdata, "xc2.map.recluster_count", s->recluster_count);
        host->publish_i64(host->userdata, "xc2.chest.loaded", s->chest_loaded);
        host->publish_i64(host->userdata, "xc2.chest.saved", chest_is_saved(s) ? 1 : 0);
        host->publish_i64(host->userdata, "xc2.chest.index", xc2_chest_index_count());
        host->publish_i64(host->userdata, "xc2.chest.apply_chunk", s->chest_apply_chunk);
        host->publish_i64(host->userdata, "xc2.chest.value",
                          s->chest_apply_chunk >= 0 ? (int64_t)s->chest_apply_bits : 0);
        for (int ci = 0; ci < XC2_P416_CHEST_CHUNKS; ++ci) {
            char pkey[48];
            snprintf(pkey, sizeof(pkey), "xc2.chest.pending%d", ci);
            host->publish_i64(host->userdata, pkey, ci == s->chest_apply_chunk ? 1 : 0);
        }
        host->publish_i64(host->userdata, "xc2.chest.popup.count", d_map_popup_chests);
        host->publish_i64(host->userdata, "xc2.chest.popup.slot", d_popup_chest_slot);
        host->publish_i64(host->userdata, "xc2.chest.popup.open", d_popup_chest_open);
        host->publish_i64(host->userdata, "xc2.chest.popup.index", 0);
    }
    host->publish_i64(host->userdata, "xc2.book.off", s->book_off);
    host->publish_i64(host->userdata, "xc2.map.off", s->map_off);
    host->publish_i64(host->userdata, "xc2.detail.id", s->detail_id);
    host->publish_i64(host->userdata, "xc2.detail.tab", s->detail_tab);
    host->publish_i64(host->userdata, "xc2.detail.pages", s->detail_page);
    host->publish_i64(host->userdata, "xc2.detail.raw", s->detail_raw);
    host->publish_i64(host->userdata, "xc2.detail.reveal", s->detail_reveal);
    host->publish_i64(host->userdata, "xc2.detail.tabs", d_tabs);
    host->publish_i64(host->userdata, "xc2.detail.pages_total", d_pages);
    host->publish_i64(host->userdata, "xc2.book.total", d_book_total);
    host->publish_i64(host->userdata, "xc2.doc.bucket", s->doc_bucket);
    host->publish_i64(host->userdata, "xc2.doc.filter", s->doc_filter);
    host->publish_i64(host->userdata, "xc2.doc.offset", s->doc_off);
    host->publish_i64(host->userdata, "xc2.doc.total", d_doc_total);
    host->publish_i64(host->userdata, "xc2.doc.first", d_doc_first);
    host->publish_i64(host->userdata, "xc2.map.count", d_map_count);
    host->publish_text(host->userdata, "xc2.detail.tabname", d_tabname);
    host->publish_i64(host->userdata, "xc2.detail.blade.sections", d_blade_sections);
    host->publish_i64(host->userdata, "xc2.detail.blade.section", d_blade_section);
    host->publish_text(host->userdata, "xc2.detail.blade.section_name", d_blade_section_name);
    host->publish_i64(host->userdata, "xc2.detail.blade.visible", d_blade_vis);
    host->publish_i64(host->userdata, "xc2.detail.blade.offset",
                      d_blade_sections > 0 ? s->detail_tab_off : -1);
    for (int bi = 0; bi < d_blade_vis && bi < 8; ++bi) {
        char bkey[64];
        snprintf(bkey, sizeof(bkey), "xc2.detail.blade.visible%d.x", bi);
        host->publish_i64(host->userdata, bkey, d_blade_tab_x[bi]);
        snprintf(bkey, sizeof(bkey), "xc2.detail.blade.visible%d.w", bi);
        host->publish_i64(host->userdata, bkey, d_blade_tab_w[bi]);
    }
    host->publish_text(host->userdata, "xc2.ui.src", ui_key);
    host->publish_text(host->userdata, "xc2.map.src", map_key);
    host->publish_text(host->userdata, "xc2.map.hint.src", hint_key);
    {
        int curmap = xm_map_id(s->edition, s->region, s->floor);
        int bw = xm_map_width(curmap), bh = xm_map_height(curmap);
        const char *cur_key = xm_map_key(curmap);
        int bmst = p4m_query_map(cur_key, bw, bh);
        int p4wi = p4m_window_index(cur_key);
        P4mWindowMeta wm;
        P4mProjection proj;
        int proj_st = P4M_BAD_PROJECTION;
        int p4_visible = 0;
        memset(&wm, 0, sizeof(wm));
        memset(&proj, 0, sizeof(proj));
        if (p4wi >= 0) (void)p4m_window_meta(p4wi, &wm);
        if (p4wi >= 0 && s->p23d.marker_valid && s->p23d.marker_map == curmap)
            proj_st = p4m_project_world(p4wi, (double)s->p23d.raw_xm / 1000.0,
                                        (double)s->p23d.raw_ym / 1000.0,
                                        (double)s->p23d.raw_zm / 1000.0, &proj);
        if (s->p4_wait) {
            bmst = P4M_LOADING_WAIT;
            proj_st = P4M_LOADING_WAIT;
        }
        if (bmst == P4M_OK && s->p23d.marker_valid && s->p23d.marker_map == curmap &&
            proj_st == P4M_OK && !s->p4_wait)
            p4_visible = 1;
        host->publish_i64(host->userdata, "xc2.basemap.count", p4m_catalog_count());
        host->publish_i64(host->userdata, "xc2.map.basemap", bmst == P4M_OK ? 1 : 0);
        host->publish_text(host->userdata, "xc2.basemap.cur", p4m_state_name(bmst));
        host->publish_i64(host->userdata, "xc2.p4.window.count", p4m_catalog_count());
        host->publish_i64(host->userdata, "xc2.p4.images.declared", p4m_declared_image_count());
        host->publish_i64(host->userdata, "xc2.p4.window", p4wi);
        host->publish_text(host->userdata, "xc2.p4.window_id", p4wi >= 0 ? p4m_window_id(p4wi) : "");
        host->publish_i64(host->userdata, "xc2.p4.raw_map", wm.raw_map_id);
        host->publish_i64(host->userdata, "xc2.p4.floor.index", wm.floor_index);
        host->publish_i64(host->userdata, "xc2.p4.floor.count", wm.floor_count);
        host->publish_i64(host->userdata, "xc2.p4.ui_map_index", wm.ui_map_index);
        host->publish_i64(host->userdata, "xc2.p4.image.ok", bmst == P4M_OK ? 1 : 0);
        host->publish_text(host->userdata, "xc2.p4.image.state", p4m_state_name(bmst));
        host->publish_i64(host->userdata, "xc2.p4.marker.visible", p4_visible);
        host->publish_i64(host->userdata, "xc2.p4.project.ok", proj_st == P4M_OK ? 1 : 0);
        host->publish_text(host->userdata, "xc2.p4.project.state", p4m_state_name(proj_st));
        host->publish_f64(host->userdata, "xc2.p4.project.source_x", proj.source_x);
        host->publish_f64(host->userdata, "xc2.p4.project.source_y", proj.source_y);
        host->publish_f64(host->userdata, "xc2.p4.project.image_x", proj.image_x);
        host->publish_f64(host->userdata, "xc2.p4.project.image_y", proj.image_y);
        host->publish_f64(host->userdata, "xc2.p4.project.percent_x", proj.percent_x);
        host->publish_f64(host->userdata, "xc2.p4.project.percent_y", proj.percent_y);
        host->publish_i64(host->userdata, "xc2.p4.local.count", p4l_count());
        host->publish_i64(host->userdata, "xc2.p4.local.images", p4l_image_count());
        host->publish_text(host->userdata, "xc2.p4.local.state",
                           p4l_catalog_state() == 1 ? "OK" :
                           (p4l_catalog_state() == 0 ? "NO_CATALOG" : "BAD_CATALOG"));
        host->publish_text(host->userdata, "xc2.p4.local.detail.state",
                           s->screen == SC_DETAIL ? p4l_state_name(p4l_entry_state(s->detail_id)) : "");
        host->publish_i64(host->userdata, "xc2.p4.local.detail.image",
                          s->screen == SC_DETAIL && p4l_has_image(s->detail_id) ? 1 : 0);
        host->publish_text(host->userdata, "xc2.p4.docs.state",
                           p4d_state() == 1 ? "OK" :
                           (p4d_state() == 0 ? "NO_INDEX" : "BAD_INDEX"));
        host->publish_i64(host->userdata, "xc2.p4.docs.count",
                          p4d_record_count());
        host->publish_i64(host->userdata, "xc2.p4.docs.buckets",
                          p4d_state() == 1 ? p4d_bucket_count() : 0);
        host->publish_i64(host->userdata, "xc2.p4.docs.total", p4d_record_count());
        host->publish_text(host->userdata, "xc2.p4.pointdetails.state",
                           p4m_point_details_state() == 1 ? "OK" :
                           (p4m_point_details_state() == 0 ? "NO_RESOURCE" : "BAD_RESOURCE"));
        host->publish_i64(host->userdata, "xc2.p4.pointdetails.count",
                          p4m_point_details_count());
        host->publish_i64(host->userdata, "xc2.p4.switch.waiting", s->p4_wait);
        host->publish_i64(host->userdata, "xc2.p4.switch.frames", s->p4_wait_frames);
        host->publish_i64(host->userdata, "xc2.p4.switch.target", s->p4_wait_target);
        host->publish_text(host->userdata, "xc2.p4.switch.target_id",
                           s->p4_wait_target >= 0 ? p4m_window_id(s->p4_wait_target) : "");
        host->publish_i64(host->userdata, "xc2.p4.switch.clears", s->p4_clears);
        host->publish_i64(host->userdata, "xc2.p4.switch.confirms", s->p4_confirms);
        host->publish_i64(host->userdata, "xc2.p4.switch.reason", s->p4_wait_reason);
        host->publish_text(host->userdata, "xc2.p4.switch.state",
                           s->p4_wait ? "LOADING_WAIT" :
                           (s->p4_confirmed_target >= 0 ? "CONFIRMED" : "IDLE"));
        host->publish_i64(host->userdata, "xc2.ui.width",
                          s->ui_w == XC2_W ? XC2_W : XC2_MAX_W);
    }
    {
        host->publish_i64(host->userdata, "xc2.follow.ready", s->follow_ready ? 1 : 0);
        host->publish_i64(host->userdata, "xc2.follow.reason", s->p23d.follow_reason);
        host->publish_i64(host->userdata, "xc2.follow.sources", s->p23d.follow_sources);
        host->publish_i64(host->userdata, "xc2.follow.location", s->p23d.follow_location_valid);
        host->publish_i64(host->userdata, "xc2.follow.pending", s->p23d.follow_pending);
        host->publish_i64(host->userdata, "xc2.follow.pause", s->p23d.follow_pause);
        host->publish_text(host->userdata, "xc2.follow.reason_name",
                           xcf_reason_name((xcf_reason)s->p23d.follow_reason));
        host->publish_text(host->userdata, "xc2.follow.direct",
 "P4 map-preview direct read: JP 3.0.1 only; measured windows only; default off.");
        host->publish_text(host->userdata, "xc2.follow.visual",
                           "视觉定位未验证、未启用；仅使用已有离线示意图。");
 host->publish_text(host->userdata, "xc2.follow.direct_code", "P4_JP301_DIRECT_READONLY");
        host->publish_text(host->userdata, "xc2.follow.visual_code", "VISUAL_DISABLED");
    }
    host->publish_i64(host->userdata, "xc2.p23.enabled", s->p23d.enabled);
    host->publish_i64(host->userdata, "xc2.p23.paused", s->p23d.paused);
    host->publish_i64(host->userdata, "xc2.p23.raw_map_ok", s->p23d.raw_map_ok);
    host->publish_i64(host->userdata, "xc2.p23.raw_map", s->p23d.raw_map);
    host->publish_i64(host->userdata, "xc2.p23.raw_pos_ok", s->p23d.raw_pos_ok);
    host->publish_i64(host->userdata, "xc2.p23.raw_flags", s->p23d.raw_flags);
    host->publish_i64(host->userdata, "xc2.p23.cache_agree", s->p23d.cache_agree);
    host->publish_i64(host->userdata, "xc2.p23.load.valid",
                      (s->raw.flags & X23_F_LOADSTATE) != 0);
    host->publish_i64(host->userdata, "xc2.p23.load.mapjump", s->raw.mapjump);
    host->publish_i64(host->userdata, "xc2.p23.load.end", s->raw.mapjump_end);
    host->publish_i64(host->userdata, "xc2.p23.load.withsave", s->raw.mapjump_with_save);
    host->publish_i64(host->userdata, "xc2.p23.load.jump_id", (int64_t)s->raw.map_jump_id);
    host->publish_i64(host->userdata, "xc2.p23.classify", s->p23d.classify);
    host->publish_i64(host->userdata, "xc2.p23.candidate", s->p23d.candidate);
    host->publish_i64(host->userdata, "xc2.p23.reason", s->p23d.reason);
    host->publish_text(host->userdata, "xc2.p23.classify_name",
                       p23_reason_name(s->p23d.classify));
    host->publish_text(host->userdata, "xc2.p23.reason_name",
                       s->p23d.reason < 0 ? p23_reason_name(s->p23d.reason) :
                       xcf_reason_name((xcf_reason)s->p23d.reason));
    host->publish_f64(host->userdata, "xc2.p23.raw.x", (double)s->p23d.raw_xm / 1000.0);
    host->publish_f64(host->userdata, "xc2.p23.raw.y", (double)s->p23d.raw_ym / 1000.0);
    host->publish_f64(host->userdata, "xc2.p23.raw.z", (double)s->p23d.raw_zm / 1000.0);
    host->publish_i64(host->userdata, "xc2.p23.marker.valid", s->p23d.marker_valid);
    host->publish_i64(host->userdata, "xc2.p23.marker.map", s->p23d.marker_map);
    host->publish_i64(host->userdata, "xc2.p23.marker.ui_map",
                      s->p23d.candidate >= 0 ? s->p23_map_id[s->p23d.candidate] : -1);
    host->publish_f64(host->userdata, "xc2.p23.marker.pct_x",
                      (double)s->p23d.marker_xm / 1000.0);
    host->publish_f64(host->userdata, "xc2.p23.marker.pct_y",
                      (double)s->p23d.marker_ym / 1000.0);
    host->publish_i64(host->userdata, "xc2.p23.map.f03", s->p23_map_id[0]);
    host->publish_i64(host->userdata, "xc2.p23.map.f01", s->p23_map_id[1]);
    host->publish_i64(host->userdata, "xc2.p23.map.f05", s->p23_map_id[2]);
    host->publish_i64(host->userdata, "xc2.p23.map.f06", s->p23_map_id[3]);
    host->publish_i64(host->userdata, "xc2.p23.map.c03", s->p23_map_id[4]);
    host->publish_i64(host->userdata, "xc2.p23.map.f07", s->p23_map_id[5]);
    host->publish_i64(host->userdata, "xc2.p23.map.f08", s->p23_map_id[6]);
    host->publish_i64(host->userdata, "xc2.p23.map.g02", s->p23_map_id[7]);
    host->publish_i64(host->userdata, "xc2.p23.map.g05", s->p23_map_id[8]);
    host->publish_i64(host->userdata, "xc2.p23.ui.keys", s->ui_keys_emitted);
    host->publish_i64(host->userdata, "xc2.p23.map.keys", s->map_keys_emitted);
    host->publish_i64(host->userdata, "xc2.p23.hint.keys", s->hint_keys_emitted);
    host->publish_i64(host->userdata, "xc2.p23.display.commits", s->display_commits);
    host->publish_text(host->userdata, "xc2.state", state_text);
    host->publish_text(host->userdata, "xc2.state.query", s->query);
    host->publish_text(host->userdata, "xc2.state.input", s->input);
}

static void Tick(void *inst, const EdenDsmodHostApi *host) {
    (void)inst;
    (void)host;
}

static void Configure(void *inst, const EdenDsmodHostExtensions *ext) {
    (void)inst;
    (void)ext;
}

static EdenDsmodBool OnAction(void *inst, const char *action, int64_t argument) {
    State *s = (State *)inst;
    if (!s || s != &g || !s->ready || !action) return EDEN_DSMOD_FALSE;
    xm_tick_begin(0);
    if (str_eq(action, "tap") || str_eq(action, "maptap")) {
        uint64_t u = (uint64_t)argument;
        int x = (int)(int32_t)(u >> 32);
        int y = (int)(int32_t)(u & 0xffffffffu);
        if (str_eq(action, "tap")) {
            do_tap(s, x, y);
        } else {
            do_maptap(s, x, y);
        }
        return EDEN_DSMOD_TRUE;
    }
    if (str_eq(action, "swipe_u")) {
        do_swipe(s, 0);
        return EDEN_DSMOD_TRUE;
    }
    if (str_eq(action, "swipe_d")) {
        do_swipe(s, 1);
        return EDEN_DSMOD_TRUE;
    }
    if (str_eq(action, "swipe_l")) {
        do_swipe(s, 2);
        return EDEN_DSMOD_TRUE;
    }
    if (str_eq(action, "swipe_r")) {
        do_swipe(s, 3);
        return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}

static EdenDsmodBool LoadImage(void *inst, const EdenDsmodHostApi *host, const char *key,
                               void *receiver, EdenDsmodImageSink sink) {
    if (!inst || inst != &g || !host || !key || !sink) return EDEN_DSMOD_FALSE;
    xm_worker_begin(host);
    const char *ui_prefix = "module:xc2p23:u/";
    const char *map_prefix = "module:xc2p23:m/";
    const char *hint_prefix = "module:xc2p23:h/";
    size_t upl = strlen(ui_prefix);
    size_t mpl = strlen(map_prefix);
    if (strlen(key) >= upl && memcmp(key, ui_prefix, upl) == 0) {
        const char *hex = key + upl;
        size_t n = strlen(hex);
        if (n != 2 * sizeof(Xc2Wire)) return EDEN_DSMOD_FALSE;
        Xc2Wire w;
        if (!hex_decode(hex, n, (uint8_t *)&w)) return EDEN_DSMOD_FALSE;
        Xc2Spec sp;
        wire_to_spec(&w, &sp);
        xc2_render_ui(g_ui_buf, &sp);
        {
            int uw = xc2_ui_width(&sp);
            sink(receiver, uw, XC2_H, g_ui_buf, (size_t)uw * (size_t)XC2_H * 4u);
        }
        return EDEN_DSMOD_TRUE;
    }
    if (strlen(key) >= mpl && memcmp(key, map_prefix, mpl) == 0) {
        const char *hex = key + mpl;
        size_t n = strlen(hex);
        if (n != 2 * sizeof(Xc2MapWire)) return EDEN_DSMOD_FALSE;
        Xc2MapWire w;
        if (!hex_decode(hex, n, (uint8_t *)&w)) return EDEN_DSMOD_FALSE;
        Xc2Spec sp;
        map_wire_to_spec(&w, &sp);
        xc2_render_map(g_map_buf, &sp);
        {
            int view_w = xc2_map_view_w(sp.ui_w);
            sink(receiver, view_w * XC2_MAP_SCALE, XC2_MAP_IMG_H, g_map_buf,
                 (size_t)view_w * (size_t)XC2_MAP_SCALE * (size_t)XC2_MAP_IMG_H * 4u);
        }
        return EDEN_DSMOD_TRUE;
    }
    size_t hpl = strlen(hint_prefix);
    if (strlen(key) >= hpl && memcmp(key, hint_prefix, hpl) == 0) {
        const char *hex = key + hpl;
        size_t n = strlen(hex);
        if (n != 2 * sizeof(Xc2MapWire)) return EDEN_DSMOD_FALSE;
        Xc2MapWire w;
        if (!hex_decode(hex, n, (uint8_t *)&w)) return EDEN_DSMOD_FALSE;
        Xc2Spec sp;
        map_wire_to_spec(&w, &sp);
        xc2_render_hint(g_hint_buf, &sp);
        {
            int view_w = xc2_map_view_w(sp.ui_w);
            sink(receiver, view_w, XC2_MAP_H, g_hint_buf,
                 (size_t)view_w * (size_t)XC2_MAP_H * 4u);
        }
        return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}

#ifdef XC2_P1_HOSTTEST
/* Extra hooks for the ctypes host simulator (not exported from the real module by exports.map). */
__attribute__((visibility("default"))) const char *xc2p1_test_state(void) {
    static char buf[320];
    snprintf(buf, sizeof(buf),
             "screen=%d tab=%d ed=%d reg=%d flr=%d flt=%d moff=%d pid=%d bid=%d bgrp=%d boff=%d "
             "did=%d dtab=%d dpg=%d draw=%d drev=%d stk=%d",
             g.screen, g.tab, g.edition, g.region, g.floor, g.filter, g.map_off, g.map_pid,
             g.book_edition, g.book_group, g.book_off, g.detail_id, g.detail_tab, g.detail_page,
             g.detail_raw, g.detail_reveal, g.stack_n);
    return buf;
}
#endif

/* ---- exported ABI tables ------------------------------------------------------------------ */
static const EdenDsmodModuleApi kModuleApi = {
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    XC2_TITLE_ID,
    XC2_MODULE_NAME,
    (uint64_t)(EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_EXTENSIONS |
               EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN),
    &SupportsBuild,
    &Create,
    &Destroy,
    &Sample,
    &Tick,
};

static const EdenDsmodModuleExtensions kExtensions = {
    EDEN_DSMOD_EXT_VERSION,
    sizeof(EdenDsmodModuleExtensions),
    EDEN_DSMOD_EXT_HASH,
    &Configure,
    &OnAction,
    &LoadImage,
};

#if defined(_WIN32)
#define XC2_EXPORT __declspec(dllexport)
#else
#define XC2_EXPORT __attribute__((visibility("default")))
#endif

XC2_EXPORT const EdenDsmodModuleApi *eden_dsmod_get_module(uint32_t host_abi_version,
                                                           uint64_t host_abi_hash) {
    if (host_abi_version != EDEN_DSMOD_MODULE_ABI_VERSION ||
        host_abi_hash != EDEN_DSMOD_MODULE_ABI_HASH)
        return NULL;
    return &kModuleApi;
}

XC2_EXPORT const EdenDsmodModuleExtensions *eden_dsmod_get_extensions(uint32_t version,
                                                                      uint64_t abi_hash) {
    if (version != EDEN_DSMOD_EXT_VERSION || abi_hash != EDEN_DSMOD_EXT_HASH) return NULL;
    return &kExtensions;
}
