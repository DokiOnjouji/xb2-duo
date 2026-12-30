/*
 * XC2 Duo P2/B follow policy public contract, API v1.
 * Pure C99 (also C++), no platform or module-ABI includes.
 *
 * Production has no verified direct or visual source. xcf_init() therefore keeps
 * every source disabled; synthetic tests use the separate XCF_FOLLOW_TEST_HOOKS
 * build-time entry. See API.md before integrating.
 */
#ifndef XC2_FOLLOW_H
#define XC2_FOLLOW_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XCF_API_VERSION 1u
#define XCF_MAP_KEY_CAP 64u
#define XCF_CONFIRMATIONS_REQUIRED 2u
#define XCF_COOLDOWN_NS UINT64_C(3500000000)
#define XCF_MANUAL_HOLD_NS UINT64_C(5000000000)
#define XCF_DEFAULT_MAX_SAMPLE_AGE_NS UINT64_C(2000000000)
#define XCF_FLOOR_UNKNOWN INT32_MIN

enum {
    XCF_REGION_UNKNOWN = 0,
    XCF_REGION_JP = 1,
    XCF_REGION_INTL = 2
};

enum {
    XCF_HOST_UNKNOWN = 0,
    XCF_HOST_EDEN = 1,
    XCF_HOST_PEANUTS = 2
};

enum {
    XCF_SOURCE_NONE = 0,
    XCF_SOURCE_DIRECT = 1u << 0,
    XCF_SOURCE_VISUAL = 1u << 1
};

enum {
    XCF_SAMPLE_VALID = 0,
    XCF_SAMPLE_UNAVAILABLE = 1,
    XCF_SAMPLE_INVALID = 2
};

enum {
    XCF_COORD_NONE = 0,
    XCF_COORD_GAME_WORLD_XZ = 1, /* doubles x,y,z: world X/Y(vertical)/Z */
    XCF_COORD_MAP_IMAGE_PX = 2  /* doubles x,y: calibrated map image px; z == 0 */
};

enum {
    XCF_VISUAL_MODE_NONE = 0,
    XCF_VISUAL_TOP_RIGHT = 1,
    XCF_VISUAL_CENTER = 2,
    XCF_VISUAL_CENTER_ZOOM = 3,
    XCF_VISUAL_HIDDEN = 4,
    XCF_VISUAL_UNKNOWN = 5
};

enum {
    XCF_PAUSE_BOOK = 1u << 0,
    XCF_PAUSE_DETAIL = 1u << 1,
    XCF_PAUSE_INPUT = 1u << 2,
    /* P2.3 additions: user switch off and an explicit pause/resume button. */
    XCF_PAUSE_USER = 1u << 3,
    XCF_PAUSE_MANUAL = 1u << 4,
    XCF_PAUSE_ALL = XCF_PAUSE_BOOK | XCF_PAUSE_DETAIL | XCF_PAUSE_INPUT |
                    XCF_PAUSE_USER | XCF_PAUSE_MANUAL
};

enum {
    XCF_MAP_VERIFY_KEY = 1u << 0,
    XCF_MAP_VERIFY_FLOOR = 1u << 1,
    XCF_MAP_VERIFY_DIRECTION = 1u << 2,
    XCF_MAP_VERIFY_BOUNDS = 1u << 3,
    XCF_MAP_VERIFY_Y_RANGE = 1u << 4,
    XCF_MAP_VERIFY_VISUAL_ALL_MODES = 1u << 5,
    XCF_MAP_VERIFY_DIRECT_REQUIRED =
        XCF_MAP_VERIFY_KEY | XCF_MAP_VERIFY_FLOOR | XCF_MAP_VERIFY_DIRECTION |
        XCF_MAP_VERIFY_BOUNDS | XCF_MAP_VERIFY_Y_RANGE,
    XCF_MAP_VERIFY_VISUAL_REQUIRED =
        XCF_MAP_VERIFY_KEY | XCF_MAP_VERIFY_FLOOR | XCF_MAP_VERIFY_DIRECTION |
        XCF_MAP_VERIFY_BOUNDS | XCF_MAP_VERIFY_VISUAL_ALL_MODES
};

typedef enum xcf_reason {
    XCF_REASON_OK = 0,
    XCF_REASON_NO_VERIFIED_SOURCE,
    XCF_REASON_SOURCE_MISMATCH,
    XCF_REASON_PAUSED,
    XCF_REASON_RESUME_DISCARDED,
    XCF_REASON_STALE,
    XCF_REASON_TIME_REVERSED,
    XCF_REASON_OUT_OF_ORDER,
    XCF_REASON_DUPLICATE,
    XCF_REASON_INVALID_SAMPLE,
    XCF_REASON_SOURCE_UNAVAILABLE,
    XCF_REASON_VISUAL_HIDDEN,
    XCF_REASON_VISUAL_MODE_UNKNOWN,
    XCF_REASON_INVALID_COORD,
    XCF_REASON_OUT_OF_BOUNDS,
    XCF_REASON_FLOOR_UNKNOWN,
    XCF_REASON_MAP_UNKNOWN,
    XCF_REASON_MAP_UNVERIFIED,
    XCF_REASON_MAP_UNMAPPED,
    XCF_REASON_UNIT_MISMATCH,
    XCF_REASON_COOLDOWN,
    XCF_REASON_MANUAL_HOLD,
    XCF_REASON_AWAITING_CONFIRMATION,
    XCF_REASON_SWITCHED,
    XCF_REASON_LOCATION_UPDATED,
    XCF_REASON_SCENE_RESET,
    XCF_REASON_MANUAL_SELECTION,
    /* P2.3 fail-closed reasons.  They are still cleared like every other error. */
    XCF_REASON_P23_DISABLED,
    XCF_REASON_P23_MANUAL_PAUSE,
    XCF_REASON_P23_CACHE_MISMATCH,
    XCF_REASON_P23_MAP_UNSUPPORTED,
    XCF_REASON_P23_LAYER_UNVERIFIED
} xcf_reason;

typedef enum xcf_action {
    XCF_ACTION_NONE = 0,
    XCF_ACTION_LOCATION,
    XCF_ACTION_SWITCH,
    XCF_ACTION_CLEAR,
    XCF_ACTION_PENDING
} xcf_action;

/*
 * One normalized observation. Keep struct fields zero-initialized before filling.
 * map_key must be NUL-terminated; values in the 64-byte buffer are always read
 * bounded. sequence and time_ns both must strictly advance between consumed inputs.
 */
typedef struct xcf_sample {
    uint32_t struct_size;
    uint32_t source;
    uint32_t status;
    uint32_t visual_mode;
    int32_t floor_id;
    uint32_t coordinate_space;
    uint32_t reserved;
    uint64_t sequence;
    uint64_t time_ns;
    double x;
    double y;
    double z;
    uint32_t reason;
    char map_key[XCF_MAP_KEY_CAP];
} xcf_sample;

/* One validated (game map key, floor, coordinate space) catalog entry. */
typedef struct xcf_map_spec {
    char map_key[XCF_MAP_KEY_CAP];
    int32_t floor_id;
    int32_t ui_map_id;
    uint32_t coordinate_space;
    uint32_t validation_mask;
    double min_x, max_x;
    double min_y, max_y;
    double min_z, max_z;
    double consistency_tolerance;
} xcf_map_spec;

typedef struct xcf_config {
    uint32_t struct_size;
    uint32_t region; /* XCF_REGION_JP or XCF_REGION_INTL; unknown keeps sources off */
    uint64_t max_sample_age_ns;
    const xcf_map_spec *maps;
    size_t map_count;
} xcf_config;

typedef struct xcf_decision {
    uint32_t struct_size;
    uint32_t action;
    uint32_t reason;
    uint32_t source;
    uint32_t coordinate_space;
    uint32_t visual_mode;
    int32_t floor_id;
    int32_t target_map_id;
    double x;
    double y;
    double z;
    uint64_t sample_time_ns;
    uint64_t decided_at_ns;
    char map_key[XCF_MAP_KEY_CAP];
} xcf_decision;

typedef struct xcf_region_evidence {
    uint32_t struct_size;
    uint32_t region;
    const char *title_id_hex;
    const char *game_version;
    const char *build_prefix;
} xcf_region_evidence;

typedef struct xcf_capability_info {
    uint32_t struct_size;
    uint32_t region;
    uint32_t host;
    uint32_t baseline_known;
    uint32_t direct_enabled;
    uint32_t visual_enabled;
    const char *build_prefix;
    const char *game_version;
    const char *direct_code;
    const char *direct_reason_zh;
    const char *visual_code;
    const char *visual_reason_zh;
} xcf_capability_info;

typedef struct xcf_status {
    uint32_t struct_size;
    uint32_t region;
    uint32_t enabled_source_mask;
    uint32_t pause_mask;
    uint32_t location_valid;
    uint32_t location_source;
    uint32_t coordinate_space;
    uint32_t visual_mode;
    uint32_t pending_count;
    uint32_t has_current_map;
    int32_t current_floor_id;
    int32_t current_map_id;
    int32_t floor_id;
    int32_t target_map_id;
    uint32_t last_reason;
    double x;
    double y;
    double z;
    uint64_t sample_time_ns;
    uint64_t confirmed_at_ns;
    char current_map_key[XCF_MAP_KEY_CAP];
    char map_key[XCF_MAP_KEY_CAP];
} xcf_status;

/* Opaque, fixed-size, caller-owned storage. Do not inspect or memset it. */
typedef union xcf_state_align {
    void *ptr_alignment;
    uint64_t u64_alignment;
    double f64_alignment;
    long double widest_alignment;
} xcf_state_align;

typedef struct xcf_state {
    xcf_state_align alignment;
    unsigned char opaque[1024];
} xcf_state;

void xcf_config_init(xcf_config *cfg);
int xcf_init(xcf_state *state, const xcf_config *cfg);
/*
 * P2.3 production entry for the single evidence-supported profile: JP 3.0.1
 * direct reads with the two experimental map-3 windows.  It accepts exactly
 * two fully validated direct specs with the known P2.3 keys/floor ids and no
 * visual source.  Older generic xcf_init() deliberately remains disabled.
 */
int xcf_p23_init_direct_jp(xcf_state *state, const xcf_config *cfg);
xcf_decision xcf_tick(xcf_state *state, uint64_t now_ns);
xcf_decision xcf_observe(xcf_state *state, const xcf_sample *sample, uint64_t now_ns);
xcf_decision xcf_set_pause(xcf_state *state, uint32_t pause_mask, uint64_t now_ns);
xcf_decision xcf_manual_select(xcf_state *state, const char *map_key, int32_t floor_id,
                               int32_t ui_map_id, uint64_t now_ns);
xcf_decision xcf_invalidate(xcf_state *state, xcf_reason reason, uint64_t now_ns);
void xcf_get_status(const xcf_state *state, xcf_status *out);

int xcf_get_region_evidence(uint32_t region, xcf_region_evidence *out);
int xcf_get_capability_info(uint32_t region, uint32_t host, xcf_capability_info *out);
const char *xcf_reason_name(xcf_reason reason);

/* Read-only memory helper (no write callback exists). */
typedef struct xcf_ro_reader {
    void *userdata;
    int (*is_mapped)(void *userdata, uint64_t address, uint64_t size);
    int (*read_memory)(void *userdata, uint64_t address, void *output, size_t size);
} xcf_ro_reader;

/*
 * Fail-closed, read-only exact read. Rejects null pointers, zero size, overflow and
 * any range reported unmapped. If is_mapped is NULL, read_memory must fail on bad
 * ranges. Never retries with a write; never calls any other host callback.
 */
int xcf_ro_read(const xcf_ro_reader *reader, uint64_t address, void *output, size_t size);

/*
 * Adapter evidence gate. No current region/host profile can open a source.
 * A future profile must also supply independently reviewed offsets/calibration
 * and a real adapter; this function is not a runtime toggle.
 */
int xcf_direct_profile_available(uint32_t region, uint32_t host);
int xcf_visual_profile_available(uint32_t region, uint32_t host);

#ifdef XCF_FOLLOW_TEST_HOOKS
/*
 * TEST BUILDS ONLY. Not exported or present unless both the test and the
 * implementation are compiled with XCF_FOLLOW_TEST_HOOKS. source_mask is 0 or
 * exactly one of XCF_SOURCE_DIRECT / XCF_SOURCE_VISUAL.
 */
int xcf_test_init(xcf_state *state, const xcf_config *cfg, uint32_t source_mask);
#endif

#ifdef __cplusplus
}
#endif

#endif /* XC2_FOLLOW_H */
