/*
 * XC2-Duo P2.3 experimental JP 3.0.1 locator policy.
 *
 * This is deliberately NOT a general world->map solution.  It only accepts the
 * raw game map numbers measured on the JP 3.0.1 acceptance build (3 and 6), and
 * only inside small experimental windows around recorded acceptance samples.
 * Everything else fails closed.  The windows are evidence envelopes, not
 * calibrated floor boundaries and not a claim about the whole area.
 */
#ifndef XC2_P23_LOCATOR_H
#define XC2_P23_LOCATOR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define P23_CANDIDATE_COUNT 9

enum {
    P23_CLASS_OK = 0,
    P23_R_DISABLED = -1,
    P23_R_MANUAL_PAUSE = -2,
    P23_R_READ_UNAVAILABLE = -3,
    P23_R_CACHE_MISMATCH = -4,
    P23_R_INVALID_COORD = -5,
    P23_R_RAW_MAP_UNSUPPORTED = -6,
    P23_R_LAYER_UNVERIFIED = -7,
    P23_R_OUTSIDE_VERIFIED = -8,
    P23_R_MAPJUMP_ACTIVE = -9,
    P23_R_PAGE_PAUSED = -10
};

typedef struct {
    const char *ui_key;       /* P1 map key: ma02a_f03 / ma02a_f01 */
    const char *map_key;      /* follow-policy key; not a game map key */
    const char *label;        /* short label for the follow page */
    int32_t follow_floor_id;  /* evidence-window id, NOT a game floor number */
    uint32_t raw_map_id;      /* measured raw game map number for this window */
    double lower_x, upper_x;  /* Mapinfo source bounds */
    double lower_z, upper_z;
    unsigned source_width, source_height;
    /* Small evidence windows, in raw game X/Y/Z. */
    double min_x, max_x;
    double min_y, max_y;
    double min_z, max_z;
} P23Candidate;

typedef struct {
    int map_ok;
    int direct_ok;
    int cache_ok;
    int agree;
    int load_state_ok;
    int mapjump_active;
    uint32_t map_id;
    double x, y, z;
} P23ClassInput;

extern const P23Candidate p23_candidates[P23_CANDIDATE_COUNT];

/* Returns P23_CLASS_OK and writes 0/1 to *candidate, or a negative P23_R_* reason. */
int p23_classify(const P23ClassInput *in, int *candidate);
int p23_candidate_by_map_key(const char *key);
int p23_project_pct(int candidate, double x, double z, double *xp, double *yp);
int p23_milli(double v);
int p23_reason_to_xcf(int p23_reason);
const char *p23_reason_name(int p23_reason);
const char *p23_reason_zh(int p23_reason, int follow_reason, int enabled, int paused);

#ifdef __cplusplus
}
#endif

#endif
