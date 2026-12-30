/*
 * XC2 Duo P2/B follow policy, implementation for public API v1.
 * Pure C99, no heap, no threads, no platform calls. Production has no verified
 * source. See API.md and EVIDENCE.md.
 */
#include "xc2_follow.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define XCF_STATE_MAGIC UINT32_C(0x58434631) /* "XCF1" */

typedef struct xcf_internal {
    uint32_t magic;
    uint32_t region;
    uint32_t enabled_source_mask;
    uint32_t pause_mask;
    uint32_t has_now;
    uint32_t has_floor;
    uint32_t have_input;
    uint32_t loc_valid;
    uint32_t pending_count; /* 0 or 1, never two pending observations */
    uint32_t current_valid;
    uint32_t has_switched;
    uint32_t has_manual;
    uint32_t last_reason;
    uint64_t last_now_ns;
    uint64_t sample_floor_ns;
    uint64_t last_input_sequence;
    uint64_t last_input_time_ns;
    uint64_t confirmed_at_ns;
    uint64_t last_switch_ns;
    uint64_t manual_hold_until_ns;
    int32_t current_floor_id;
    int32_t current_map_id;
    int32_t loc_map_id;
    int32_t pending_map_id;
    char current_map_key[XCF_MAP_KEY_CAP];
    xcf_sample loc;
    xcf_sample pending;
    const xcf_map_spec *maps;
    size_t map_count;
    uint64_t max_sample_age_ns;
} xcf_internal;

typedef char xcf_state_size_check[
    (sizeof(xcf_internal) <= sizeof(((xcf_state *)0)->opaque)) ? 1 : -1];
typedef char xcf_state_align_check[
    ((offsetof(xcf_state, opaque) % sizeof(uint64_t)) == 0) ? 1 : -1];

typedef struct xcf_region_row {
    uint32_t region;
    const char *title_id_hex;
    const char *game_version;
    const char *build_prefix;
} xcf_region_row;

static const xcf_region_row xcf_regions[] = {
    {XCF_REGION_JP, "0100F3400332C000", "3.0.1 / v1048576", "A1B349C65F6EC42D"},
    {XCF_REGION_INTL, "0100E95004038000", "2.1.0 / v983040", "F77F1559371C0EC6"}
};

static xcf_internal *xcf_in(xcf_state *state)
{
    xcf_internal *x;
    if (!state)
        return NULL;
    x = (xcf_internal *)(void *)state->opaque;
    return x->magic == XCF_STATE_MAGIC ? x : NULL;
}

static const xcf_internal *xcf_cin(const xcf_state *state)
{
    const xcf_internal *x;
    if (!state)
        return NULL;
    x = (const xcf_internal *)(const void *)state->opaque;
    return x->magic == XCF_STATE_MAGIC ? x : NULL;
}

static int xcf_finite(double v)
{
    /* Reject NaN and infinities without requiring a libm symbol. */
    return v == v && (v - v) == 0.0;
}

static size_t xcf_key_len(const char *key, size_t cap)
{
    size_t n;
    if (!key)
        return cap;
    for (n = 0; n < cap; ++n) {
        if (key[n] == '\0')
            return n;
    }
    return cap;
}

static int xcf_key_eq(const char *a, const char *b, size_t cap)
{
    size_t i;
    for (i = 0; i < cap; ++i) {
        if (a[i] != b[i])
            return 0;
        if (a[i] == '\0')
            return 1;
    }
    return 0;
}

static void xcf_copy_key(char dst[XCF_MAP_KEY_CAP], const char *src, size_t len)
{
    memset(dst, 0, XCF_MAP_KEY_CAP);
    if (len >= XCF_MAP_KEY_CAP)
        len = XCF_MAP_KEY_CAP - 1;
    if (len)
        memcpy(dst, src, len);
}

static xcf_sample xcf_normalized_sample(const xcf_sample *src, size_t key_len)
{
    xcf_sample s = *src;
    /* Do not copy bytes after the key terminator: they must not leak into logs. */
    xcf_copy_key(s.map_key, src->map_key, key_len);
    return s;
}

static xcf_decision xcf_decision_new(uint32_t action, uint32_t reason, uint64_t now)
{
    xcf_decision d;
    memset(&d, 0, sizeof(d));
    d.struct_size = (uint32_t)sizeof(d);
    d.action = action;
    d.reason = reason;
    d.floor_id = XCF_FLOOR_UNKNOWN;
    d.target_map_id = -1;
    d.decided_at_ns = now;
    return d;
}

static xcf_decision xcf_decision_for(const xcf_internal *x, uint32_t action,
                                     uint32_t reason, const xcf_sample *s,
                                     int32_t target_map_id, uint64_t now)
{
    xcf_decision d = xcf_decision_new(action, reason, now);
    (void)x;
    if (s && (action == XCF_ACTION_LOCATION || action == XCF_ACTION_SWITCH)) {
        d.source = s->source;
        d.coordinate_space = s->coordinate_space;
        d.visual_mode = s->visual_mode;
        d.floor_id = s->floor_id;
        d.target_map_id = target_map_id;
        d.x = s->x;
        d.y = s->y;
        d.z = s->z;
        d.sample_time_ns = s->time_ns;
        memcpy(d.map_key, s->map_key, sizeof(d.map_key));
    }
    return d;
}

static xcf_decision xcf_fail(xcf_internal *x, uint32_t reason, uint64_t now)
{
    xcf_decision d = xcf_decision_new(XCF_ACTION_CLEAR, reason, now);
    x->loc_valid = 0;
    x->pending_count = 0;
    memset(&x->loc, 0, sizeof(x->loc));
    memset(&x->pending, 0, sizeof(x->pending));
    x->loc_map_id = -1;
    x->pending_map_id = -1;
    x->last_reason = reason;
    return d;
}

static xcf_decision xcf_clock_reversed(xcf_internal *x, uint64_t now)
{
    return xcf_fail(x, XCF_REASON_TIME_REVERSED, now);
}

static uint64_t xcf_saturating_add(uint64_t a, uint64_t b)
{
    return a > UINT64_MAX - b ? UINT64_MAX : a + b;
}

static int xcf_valid_pause_mask(uint32_t mask)
{
    return (mask & ~XCF_PAUSE_ALL) == 0u;
}

static int xcf_source_valid(uint32_t source)
{
    return source == XCF_SOURCE_DIRECT || source == XCF_SOURCE_VISUAL;
}

static int xcf_one_source(uint32_t mask)
{
    return mask == 0u || mask == XCF_SOURCE_DIRECT || mask == XCF_SOURCE_VISUAL;
}

static int xcf_valid_reason(uint32_t reason)
{
    return (reason > (uint32_t)XCF_REASON_OK &&
            reason <= (uint32_t)XCF_REASON_P23_LAYER_UNVERIFIED);
}

static int xcf_map_spec_usable(const xcf_map_spec *m, uint32_t source)
{
    uint32_t required;
    if (!m || !xcf_finite(m->consistency_tolerance) ||
        m->consistency_tolerance < 0.0)
        return 0;
    if (!xcf_finite(m->min_x) || !xcf_finite(m->max_x) ||
        !xcf_finite(m->min_y) || !xcf_finite(m->max_y) ||
        !xcf_finite(m->min_z) || !xcf_finite(m->max_z))
        return 0;
    if (m->min_x > m->max_x || m->min_y > m->max_y || m->min_z > m->max_z)
        return 0;
    if (source == XCF_SOURCE_DIRECT) {
        if (m->coordinate_space != XCF_COORD_GAME_WORLD_XZ)
            return 0;
        required = XCF_MAP_VERIFY_DIRECT_REQUIRED;
    } else if (source == XCF_SOURCE_VISUAL) {
        if (m->coordinate_space != XCF_COORD_MAP_IMAGE_PX)
            return 0;
        if (m->min_z != 0.0 || m->max_z != 0.0)
            return 0;
        required = XCF_MAP_VERIFY_VISUAL_REQUIRED;
    } else {
        return 0;
    }
    return (m->validation_mask & required) == required;
}

static const xcf_map_spec *xcf_find_spec(const xcf_internal *x, const xcf_sample *s,
                                         int *matched_but_unverified)
{
    size_t i;
    *matched_but_unverified = 0;
    if (!x->maps || x->map_count == 0)
        return NULL;
    for (i = 0; i < x->map_count; ++i) {
        const xcf_map_spec *m = &x->maps[i];
        if (m->floor_id != s->floor_id ||
            m->coordinate_space != s->coordinate_space ||
            !xcf_key_eq(m->map_key, s->map_key, XCF_MAP_KEY_CAP))
            continue;
        if (xcf_map_spec_usable(m, s->source))
            return m;
        *matched_but_unverified = 1;
    }
    return NULL;
}

static xcf_internal *xcf_begin_control(xcf_state *state, uint64_t now_ns,
                                       xcf_decision *failed)
{
    xcf_internal *x = xcf_in(state);
    if (!x) {
        *failed = xcf_decision_new(XCF_ACTION_CLEAR, XCF_REASON_INVALID_SAMPLE, now_ns);
        return NULL;
    }
    if (x->has_now && now_ns < x->last_now_ns) {
        *failed = xcf_clock_reversed(x, now_ns);
        return NULL;
    }
    x->has_now = 1;
    x->last_now_ns = now_ns;
    return x;
}

void xcf_config_init(xcf_config *cfg)
{
    if (!cfg)
        return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->struct_size = (uint32_t)sizeof(*cfg);
    cfg->region = XCF_REGION_UNKNOWN;
    cfg->max_sample_age_ns = XCF_DEFAULT_MAX_SAMPLE_AGE_NS;
}

int xcf_init(xcf_state *state, const xcf_config *cfg)
{
    xcf_internal *x;
    if (!state || !cfg || cfg->struct_size != (uint32_t)sizeof(*cfg))
        return 0;
    if (!cfg->maps && cfg->map_count != 0)
        return 0;
    if (cfg->map_count > (size_t)-1 / sizeof(xcf_map_spec))
        return 0;
    if (cfg->region != XCF_REGION_UNKNOWN && cfg->region != XCF_REGION_JP &&
        cfg->region != XCF_REGION_INTL)
        return 0;
    x = (xcf_internal *)(void *)state->opaque;
    memset(x, 0, sizeof(*x));
    x->magic = XCF_STATE_MAGIC;
    x->region = cfg->region;
    x->max_sample_age_ns = cfg->max_sample_age_ns;
    x->maps = cfg->maps;
    x->map_count = cfg->map_count;
    x->loc_map_id = -1;
    x->pending_map_id = -1;
    x->current_map_id = -1;
    x->current_floor_id = XCF_FLOOR_UNKNOWN;
    x->last_reason = XCF_REASON_NO_VERIFIED_SOURCE;
    return 1;
}

int xcf_p23_init_direct_jp(xcf_state *state, const xcf_config *cfg)
{
    static const char *const keys[2] = {
        "p23:jp301:m3:ma02a_f03", "p23:jp301:m3:ma02a_f01"
    };
    static const int32_t floors[2] = {3003, 3001};
    int seen0 = 0, seen1 = 0;
    size_t i;
    xcf_internal *x;
    if (!state || !cfg || cfg->struct_size != (uint32_t)sizeof(*cfg) ||
        cfg->region != XCF_REGION_JP || !cfg->maps || cfg->map_count < 2u)
        return 0;
    for (i = 0; i < cfg->map_count; ++i) {
        const xcf_map_spec *m = &cfg->maps[i];
        size_t j;
        if (!xcf_map_spec_usable(m, XCF_SOURCE_DIRECT) ||
            m->validation_mask != XCF_MAP_VERIFY_DIRECT_REQUIRED || m->ui_map_id < 0)
            return 0;
        for (j = 0; j < i; ++j) {
            if (xcf_key_eq(cfg->maps[j].map_key, m->map_key, XCF_MAP_KEY_CAP) ||
                (cfg->maps[j].ui_map_id == m->ui_map_id &&
                 cfg->maps[j].floor_id == m->floor_id))
                return 0;
        }
        if (i == 0 && xcf_key_eq(m->map_key, keys[0], XCF_MAP_KEY_CAP) &&
            m->floor_id == floors[0])
            seen0 = 1;
        else if (i == 1 && xcf_key_eq(m->map_key, keys[1], XCF_MAP_KEY_CAP) &&
                 m->floor_id == floors[1])
            seen1 = 1;
    }
    if (!seen0 || !seen1 || !xcf_init(state, cfg))
        return 0;
    x = xcf_in(state);
    if (!x) return 0;
    x->enabled_source_mask = XCF_SOURCE_DIRECT;
    x->last_reason = XCF_REASON_OK;
    return 1;
}

#ifdef XCF_FOLLOW_TEST_HOOKS
int xcf_test_init(xcf_state *state, const xcf_config *cfg, uint32_t source_mask)
{
    xcf_internal *x;
    if (!xcf_one_source(source_mask) || !xcf_init(state, cfg))
        return 0;
    x = xcf_in(state);
    if (!x)
        return 0;
    x->enabled_source_mask = source_mask;
    if (source_mask == 0u)
        x->last_reason = XCF_REASON_NO_VERIFIED_SOURCE;
    else
        x->last_reason = XCF_REASON_OK;
    return 1;
}
#endif

xcf_decision xcf_tick(xcf_state *state, uint64_t now_ns)
{
    xcf_internal *x;
    xcf_decision failed;
    uint64_t age;
    x = xcf_begin_control(state, now_ns, &failed);
    if (!x)
        return failed;
    if ((x->pause_mask != 0u) || x->enabled_source_mask == 0u) {
        if (x->loc_valid || x->pending_count) {
            uint32_t reason = x->pause_mask ? XCF_REASON_PAUSED :
                                             XCF_REASON_NO_VERIFIED_SOURCE;
            return xcf_fail(x, reason, now_ns);
        }
        return xcf_decision_new(XCF_ACTION_NONE, x->last_reason, now_ns);
    }
    if (x->loc_valid) {
        if (now_ns < x->loc.time_ns)
            return xcf_clock_reversed(x, now_ns);
        age = now_ns - x->loc.time_ns;
        if (age > x->max_sample_age_ns)
            return xcf_fail(x, XCF_REASON_STALE, now_ns);
    }
    if (x->pending_count) {
        if (now_ns < x->pending.time_ns)
            return xcf_clock_reversed(x, now_ns);
        age = now_ns - x->pending.time_ns;
        if (age > x->max_sample_age_ns)
            return xcf_fail(x, XCF_REASON_STALE, now_ns);
    }
    return xcf_decision_new(XCF_ACTION_NONE, x->last_reason, now_ns);
}

xcf_decision xcf_set_pause(xcf_state *state, uint32_t pause_mask, uint64_t now_ns)
{
    xcf_internal *x;
    xcf_decision failed;
    uint32_t was_paused;
    x = xcf_begin_control(state, now_ns, &failed);
    if (!x)
        return failed;
    if (!xcf_valid_pause_mask(pause_mask))
        return xcf_fail(x, XCF_REASON_INVALID_SAMPLE, now_ns);
    was_paused = x->pause_mask;
    x->pause_mask = pause_mask;
    if (pause_mask != 0u) {
        /* P2.9: leaving the live follow page for handbook, detail or input must
         * not let the cached "same current map" fast path revalidate from one
         * post-resume read. Drop the cached map and switch state on entry to a
         * page pause; after return two fresh consistent samples are required. */
        if ((pause_mask & (XCF_PAUSE_BOOK | XCF_PAUSE_DETAIL | XCF_PAUSE_INPUT)) != 0u) {
            x->current_valid = 0;
            x->current_floor_id = XCF_FLOOR_UNKNOWN;
            x->current_map_id = -1;
            memset(x->current_map_key, 0, sizeof(x->current_map_key));
            x->has_switched = 0;
            x->last_switch_ns = 0;
        }
        x->sample_floor_ns = now_ns;
        x->has_floor = 1;
        return xcf_fail(x, XCF_REASON_PAUSED, now_ns);
    }
    if (was_paused != 0u) {
        x->sample_floor_ns = now_ns;
        x->has_floor = 1;
        return xcf_fail(x, XCF_REASON_RESUME_DISCARDED, now_ns);
    }
    return xcf_decision_new(XCF_ACTION_NONE, XCF_REASON_OK, now_ns);
}

xcf_decision xcf_manual_select(xcf_state *state, const char *map_key, int32_t floor_id,
                               int32_t ui_map_id, uint64_t now_ns)
{
    xcf_internal *x;
    xcf_decision failed;
    size_t len;
    x = xcf_begin_control(state, now_ns, &failed);
    if (!x)
        return failed;
    len = xcf_key_len(map_key, XCF_MAP_KEY_CAP);
    if (len == 0u || len >= XCF_MAP_KEY_CAP || ui_map_id < 0)
        return xcf_fail(x, XCF_REASON_INVALID_SAMPLE, now_ns);
    x->loc_valid = 0;
    x->pending_count = 0;
    memset(&x->loc, 0, sizeof(x->loc));
    memset(&x->pending, 0, sizeof(x->pending));
    x->loc_map_id = -1;
    x->pending_map_id = -1;
    x->current_valid = 1;
    xcf_copy_key(x->current_map_key, map_key, len);
    x->current_floor_id = floor_id;
    x->current_map_id = ui_map_id;
    x->has_manual = 1;
    x->manual_hold_until_ns = xcf_saturating_add(now_ns, XCF_MANUAL_HOLD_NS);
    x->sample_floor_ns = now_ns;
    x->has_floor = 1;
    x->last_reason = XCF_REASON_MANUAL_SELECTION;
    return xcf_decision_new(XCF_ACTION_CLEAR, XCF_REASON_MANUAL_SELECTION, now_ns);
}

xcf_decision xcf_invalidate(xcf_state *state, xcf_reason reason, uint64_t now_ns)
{
    xcf_internal *x;
    xcf_decision failed;
    x = xcf_begin_control(state, now_ns, &failed);
    if (!x)
        return failed;
    if ((uint32_t)reason > (uint32_t)XCF_REASON_P23_LAYER_UNVERIFIED ||
        reason == XCF_REASON_OK)
        reason = XCF_REASON_SCENE_RESET;
    x->sample_floor_ns = now_ns;
    x->has_floor = 1;
    /*
     * P2.7 scene/load reset: a map jump or jump-id generation change means the
     * old scene must not get the "same current map" fast path afterwards.  Drop
     * the cached map and switch cooldown so the first post-load valid frame is
     * pending and only the second can restore a marker.
     */
    if (reason == XCF_REASON_SCENE_RESET) {
        x->current_valid = 0;
        x->current_floor_id = XCF_FLOOR_UNKNOWN;
        x->current_map_id = -1;
        memset(x->current_map_key, 0, sizeof(x->current_map_key));
        x->has_switched = 0;
        x->last_switch_ns = 0;
        /* A real scene reload is stronger evidence than a manual map browse:
         * after the load the first two fresh consistent samples must be able
         * to select the newly loaded floor without inheriting the old 5 s
         * manual-selection hold.  Ordinary manual selection still keeps it. */
        x->has_manual = 0;
        x->manual_hold_until_ns = 0;
    }
    return xcf_fail(x, (uint32_t)reason, now_ns);
}

xcf_decision xcf_observe(xcf_state *state, const xcf_sample *sample, uint64_t now_ns)
{
    xcf_internal *x;
    xcf_decision failed;
    const xcf_map_spec *spec;
    xcf_sample clean;
    size_t key_len;
    uint32_t required_space;
    uint32_t required_validation;
    uint64_t age;
    int matched_but_unverified = 0;
    int same_current;
    double dx, dy, dz;

    if (!state || !sample) {
        return xcf_decision_new(XCF_ACTION_CLEAR, XCF_REASON_INVALID_SAMPLE, now_ns);
    }
    x = xcf_begin_control(state, now_ns, &failed);
    if (!x)
        return failed;
    if (x->pause_mask != 0u)
        return xcf_fail(x, XCF_REASON_PAUSED, now_ns);
    if (x->enabled_source_mask == 0u)
        return xcf_fail(x, XCF_REASON_NO_VERIFIED_SOURCE, now_ns);
    if (sample->struct_size != (uint32_t)sizeof(*sample) ||
        sample->reserved != 0u ||
        !xcf_source_valid(sample->source))
        return xcf_fail(x, XCF_REASON_INVALID_SAMPLE, now_ns);
    if ((x->enabled_source_mask & sample->source) == 0u)
        return xcf_fail(x, XCF_REASON_SOURCE_MISMATCH, now_ns);

    /* Time gate: future, pre-pause/pre-manual floor, and stale inputs clear. */
    if (sample->time_ns > now_ns)
        return xcf_fail(x, XCF_REASON_TIME_REVERSED, now_ns);
    if (x->has_floor && sample->time_ns <= x->sample_floor_ns)
        return xcf_fail(x, XCF_REASON_OUT_OF_ORDER, now_ns);
    age = now_ns - sample->time_ns;
    if (age > x->max_sample_age_ns)
        return xcf_fail(x, XCF_REASON_STALE, now_ns);

    /* Duplicate/out-of-order: neither sequence nor timestamp may repeat for two
     * "different" samples. A repeat of the still-fresh latest sample is ignored. */
    if (x->have_input) {
        if (sample->sequence == x->last_input_sequence ||
            sample->time_ns == x->last_input_time_ns) {
            x->last_reason = XCF_REASON_DUPLICATE;
            return xcf_decision_new(XCF_ACTION_NONE, XCF_REASON_DUPLICATE, now_ns);
        }
        if (sample->sequence < x->last_input_sequence ||
            sample->time_ns < x->last_input_time_ns)
            return xcf_fail(x, XCF_REASON_OUT_OF_ORDER, now_ns);
    }
    x->have_input = 1;
    x->last_input_sequence = sample->sequence;
    x->last_input_time_ns = sample->time_ns;

    /* Visibility is authoritative even if a hidden sample still carries coordinates. */
    if (sample->source == XCF_SOURCE_VISUAL) {
        if (sample->visual_mode == XCF_VISUAL_HIDDEN)
            return xcf_fail(x, XCF_REASON_VISUAL_HIDDEN, now_ns);
        if (sample->visual_mode == XCF_VISUAL_UNKNOWN ||
            (sample->visual_mode != XCF_VISUAL_TOP_RIGHT &&
             sample->visual_mode != XCF_VISUAL_CENTER &&
             sample->visual_mode != XCF_VISUAL_CENTER_ZOOM))
            return xcf_fail(x, XCF_REASON_VISUAL_MODE_UNKNOWN, now_ns);
    } else if (sample->visual_mode != XCF_VISUAL_MODE_NONE) {
        return xcf_fail(x, XCF_REASON_INVALID_SAMPLE, now_ns);
    }
    if (sample->status != XCF_SAMPLE_VALID) {
        if (sample->status == XCF_SAMPLE_UNAVAILABLE)
            return xcf_fail(x, XCF_REASON_SOURCE_UNAVAILABLE, now_ns);
        if (xcf_valid_reason(sample->reason))
            return xcf_fail(x, sample->reason, now_ns);
        return xcf_fail(x, XCF_REASON_INVALID_SAMPLE, now_ns);
    }

    if (sample->floor_id == XCF_FLOOR_UNKNOWN)
        return xcf_fail(x, XCF_REASON_FLOOR_UNKNOWN, now_ns);
    key_len = xcf_key_len(sample->map_key, XCF_MAP_KEY_CAP);
    if (key_len == 0u || key_len >= XCF_MAP_KEY_CAP)
        return xcf_fail(x, XCF_REASON_INVALID_SAMPLE, now_ns);
    required_space = sample->source == XCF_SOURCE_DIRECT ?
                     XCF_COORD_GAME_WORLD_XZ : XCF_COORD_MAP_IMAGE_PX;
    if (sample->coordinate_space != required_space)
        return xcf_fail(x, XCF_REASON_UNIT_MISMATCH, now_ns);

    spec = xcf_find_spec(x, sample, &matched_but_unverified);
    if (!spec)
        return xcf_fail(x, matched_but_unverified ? XCF_REASON_MAP_UNVERIFIED :
                                                    XCF_REASON_MAP_UNKNOWN, now_ns);
    required_validation = sample->source == XCF_SOURCE_DIRECT ?
                          XCF_MAP_VERIFY_DIRECT_REQUIRED :
                          XCF_MAP_VERIFY_VISUAL_REQUIRED;
    if ((spec->validation_mask & required_validation) != required_validation)
        return xcf_fail(x, XCF_REASON_MAP_UNVERIFIED, now_ns);
    if (spec->ui_map_id < 0)
        return xcf_fail(x, XCF_REASON_MAP_UNMAPPED, now_ns);

    if (!xcf_finite(sample->x) || !xcf_finite(sample->y) ||
        !xcf_finite(sample->z))
        return xcf_fail(x, XCF_REASON_INVALID_COORD, now_ns);
    if (sample->source == XCF_SOURCE_VISUAL && sample->z != 0.0)
        return xcf_fail(x, XCF_REASON_INVALID_COORD, now_ns);
    if (sample->x < spec->min_x || sample->x > spec->max_x ||
        sample->y < spec->min_y || sample->y > spec->max_y ||
        sample->z < spec->min_z || sample->z > spec->max_z)
        return xcf_fail(x, XCF_REASON_OUT_OF_BOUNDS, now_ns);

    clean = xcf_normalized_sample(sample, key_len);
    same_current = x->current_valid &&
                   x->current_floor_id == clean.floor_id &&
                   xcf_key_eq(x->current_map_key, clean.map_key, XCF_MAP_KEY_CAP);
    if (same_current) {
        x->loc = clean;
        x->loc_valid = 1;
        x->loc_map_id = spec->ui_map_id;
        x->pending_count = 0;
        memset(&x->pending, 0, sizeof(x->pending));
        x->pending_map_id = -1;
        x->confirmed_at_ns = now_ns;
        x->last_reason = XCF_REASON_LOCATION_UPDATED;
        return xcf_decision_for(x, XCF_ACTION_LOCATION, XCF_REASON_LOCATION_UPDATED,
                                &clean, spec->ui_map_id, now_ns);
    }

    /* Only switching is rate limited. Never queue a pending sample through a hold. */
    if (x->has_switched && now_ns - x->last_switch_ns < XCF_COOLDOWN_NS)
        return xcf_fail(x, XCF_REASON_COOLDOWN, now_ns);
    if (x->has_manual && now_ns < x->manual_hold_until_ns)
        return xcf_fail(x, XCF_REASON_MANUAL_HOLD, now_ns);

    if (x->pending_count == 1u &&
        x->pending.source == clean.source &&
        x->pending.coordinate_space == clean.coordinate_space &&
        x->pending.floor_id == clean.floor_id &&
        x->pending_map_id == spec->ui_map_id &&
        xcf_key_eq(x->pending.map_key, clean.map_key, XCF_MAP_KEY_CAP)) {
        dx = x->pending.x - clean.x;
        dy = x->pending.y - clean.y;
        dz = x->pending.z - clean.z;
        if (dx < 0.0) dx = -dx;
        if (dy < 0.0) dy = -dy;
        if (dz < 0.0) dz = -dz;
        if (dx <= spec->consistency_tolerance &&
            dy <= spec->consistency_tolerance &&
            dz <= spec->consistency_tolerance) {
            x->loc = clean;
            x->loc_valid = 1;
            x->loc_map_id = spec->ui_map_id;
            x->pending_count = 0;
            memset(&x->pending, 0, sizeof(x->pending));
            x->pending_map_id = -1;
            x->confirmed_at_ns = now_ns;
            x->current_valid = 1;
            xcf_copy_key(x->current_map_key, clean.map_key, key_len);
            x->current_floor_id = clean.floor_id;
            x->current_map_id = spec->ui_map_id;
            x->has_switched = 1;
            x->last_switch_ns = now_ns;
            x->last_reason = XCF_REASON_SWITCHED;
            return xcf_decision_for(x, XCF_ACTION_SWITCH, XCF_REASON_SWITCHED,
                                    &clean, spec->ui_map_id, now_ns);
        }
    }

    x->pending = clean;
    x->pending_count = 1u;
    x->pending_map_id = spec->ui_map_id;
    x->loc_valid = 0;
    x->loc_map_id = -1;
    memset(&x->loc, 0, sizeof(x->loc));
    x->last_reason = XCF_REASON_AWAITING_CONFIRMATION;
    return xcf_decision_for(x, XCF_ACTION_PENDING, XCF_REASON_AWAITING_CONFIRMATION,
                            NULL, -1, now_ns);
}

void xcf_get_status(const xcf_state *state, xcf_status *out)
{
    const xcf_internal *x;
    if (!out)
        return;
    memset(out, 0, sizeof(*out));
    out->struct_size = (uint32_t)sizeof(*out);
    out->current_floor_id = XCF_FLOOR_UNKNOWN;
    out->floor_id = XCF_FLOOR_UNKNOWN;
    out->current_map_id = -1;
    out->target_map_id = -1;
    out->last_reason = XCF_REASON_INVALID_SAMPLE;
    x = xcf_cin(state);
    if (!x)
        return;
    out->region = x->region;
    out->enabled_source_mask = x->enabled_source_mask;
    out->pause_mask = x->pause_mask;
    out->location_valid = x->loc_valid;
    out->location_source = x->loc_valid ? x->loc.source : XCF_SOURCE_NONE;
    out->coordinate_space = x->loc_valid ? x->loc.coordinate_space : XCF_COORD_NONE;
    out->visual_mode = x->loc_valid ? x->loc.visual_mode : XCF_VISUAL_MODE_NONE;
    out->pending_count = x->pending_count;
    out->has_current_map = x->current_valid;
    out->current_floor_id = x->current_floor_id;
    out->current_map_id = x->current_map_id;
    out->last_reason = x->last_reason;
    memcpy(out->current_map_key, x->current_map_key, sizeof(out->current_map_key));
    if (x->loc_valid) {
        out->floor_id = x->loc.floor_id;
        out->target_map_id = x->loc_map_id;
        out->x = x->loc.x;
        out->y = x->loc.y;
        out->z = x->loc.z;
        out->sample_time_ns = x->loc.time_ns;
        out->confirmed_at_ns = x->confirmed_at_ns;
        memcpy(out->map_key, x->loc.map_key, sizeof(out->map_key));
    }
}

int xcf_get_region_evidence(uint32_t region, xcf_region_evidence *out)
{
    size_t i;
    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    out->struct_size = (uint32_t)sizeof(*out);
    out->region = region;
    for (i = 0; i < sizeof(xcf_regions) / sizeof(xcf_regions[0]); ++i) {
        if (xcf_regions[i].region == region) {
            out->title_id_hex = xcf_regions[i].title_id_hex;
            out->game_version = xcf_regions[i].game_version;
            out->build_prefix = xcf_regions[i].build_prefix;
            return 1;
        }
    }
    return 0;
}

int xcf_get_capability_info(uint32_t region, uint32_t host, xcf_capability_info *out)
{
    xcf_region_evidence ev;
    int known;
    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    out->struct_size = (uint32_t)sizeof(*out);
    out->region = region;
    out->host = host;
    known = xcf_get_region_evidence(region, &ev);
    out->baseline_known = (uint32_t)(known != 0);
    out->build_prefix = ev.build_prefix ? ev.build_prefix : "";
    out->game_version = ev.game_version ? ev.game_version : "";
    /* Both source switches are hard-coded off: no current renderer/adapter has
     * passed the required evidence gate. */
    out->direct_enabled = 0u;
    out->visual_enabled = 0u;
    if (host == XCF_HOST_PEANUTS) {
        out->direct_code = "PEANUTS_SNAPSHOT_NO_POSITION_V1";
        out->direct_reason_zh =
            "Peanuts 原生快照只有帧/构建/运行状态；可配置调试链与扫描不是已验证的位置来源，无该地区/构建的地图键、楼层、坐标证据；未启用直接定位。";
    } else if (host == XCF_HOST_EDEN) {
        out->direct_code = "EDEN_GENERIC_READ_NO_VERIFIED_PROFILE_V1";
        out->direct_reason_zh =
            "Eden 只有通用只读内存 ABI；尚无该地区/构建已验证的地图键、楼层、坐标结构与偏移；未启用直接定位。";
    } else {
        out->direct_code = "HOST_UNVERIFIED";
        out->direct_reason_zh = "宿主未验证，未启用直接定位。";
    }
    out->visual_code = "NO_VERIFIED_XC2_HUD_TEXTURE_CALIBRATION_V1";
    if (known) {
        out->visual_reason_zh =
            "未验证该地区/构建的 XC2 HUD 纹理、裁切区域、四档可见模式与坐标方向；未启用视觉定位或自动切图。";
    } else {
        out->visual_reason_zh = "地区或构建基线未验证，未启用视觉定位或自动切图。";
    }
    return known;
}

const char *xcf_reason_name(xcf_reason reason)
{
    switch (reason) {
    case XCF_REASON_OK: return "OK";
    case XCF_REASON_NO_VERIFIED_SOURCE: return "NO_VERIFIED_SOURCE";
    case XCF_REASON_SOURCE_MISMATCH: return "SOURCE_MISMATCH";
    case XCF_REASON_PAUSED: return "PAUSED";
    case XCF_REASON_RESUME_DISCARDED: return "RESUME_DISCARDED";
    case XCF_REASON_STALE: return "STALE";
    case XCF_REASON_TIME_REVERSED: return "TIME_REVERSED";
    case XCF_REASON_OUT_OF_ORDER: return "OUT_OF_ORDER";
    case XCF_REASON_DUPLICATE: return "DUPLICATE";
    case XCF_REASON_INVALID_SAMPLE: return "INVALID_SAMPLE";
    case XCF_REASON_SOURCE_UNAVAILABLE: return "SOURCE_UNAVAILABLE";
    case XCF_REASON_VISUAL_HIDDEN: return "VISUAL_HIDDEN";
    case XCF_REASON_VISUAL_MODE_UNKNOWN: return "VISUAL_MODE_UNKNOWN";
    case XCF_REASON_INVALID_COORD: return "INVALID_COORD";
    case XCF_REASON_OUT_OF_BOUNDS: return "OUT_OF_BOUNDS";
    case XCF_REASON_FLOOR_UNKNOWN: return "FLOOR_UNKNOWN";
    case XCF_REASON_MAP_UNKNOWN: return "MAP_UNKNOWN";
    case XCF_REASON_MAP_UNVERIFIED: return "MAP_UNVERIFIED";
    case XCF_REASON_MAP_UNMAPPED: return "MAP_UNMAPPED";
    case XCF_REASON_UNIT_MISMATCH: return "UNIT_MISMATCH";
    case XCF_REASON_COOLDOWN: return "COOLDOWN";
    case XCF_REASON_MANUAL_HOLD: return "MANUAL_HOLD";
    case XCF_REASON_AWAITING_CONFIRMATION: return "AWAITING_CONFIRMATION";
    case XCF_REASON_SWITCHED: return "SWITCHED";
    case XCF_REASON_LOCATION_UPDATED: return "LOCATION_UPDATED";
    case XCF_REASON_SCENE_RESET: return "SCENE_RESET";
    case XCF_REASON_MANUAL_SELECTION: return "MANUAL_SELECTION";
    case XCF_REASON_P23_DISABLED: return "USER_DISABLED";
    case XCF_REASON_P23_MANUAL_PAUSE: return "MANUAL_PAUSE";
    case XCF_REASON_P23_CACHE_MISMATCH: return "CACHE_MISMATCH";
    case XCF_REASON_P23_MAP_UNSUPPORTED: return "RAW_MAP_UNSUPPORTED";
    case XCF_REASON_P23_LAYER_UNVERIFIED: return "LAYER_UNVERIFIED";
    default: return "UNKNOWN";
    }
}

int xcf_ro_read(const xcf_ro_reader *reader, uint64_t address, void *output, size_t size)
{
    uint64_t n;
    if (!reader || !reader->read_memory || !output || size == 0u || address == 0u)
        return 0;
    n = (uint64_t)size;
    if (n > UINT64_MAX - address || (uint64_t)size != n)
        return 0;
    if (reader->is_mapped &&
        !reader->is_mapped(reader->userdata, address, n))
        return 0;
    return reader->read_memory(reader->userdata, address, output, size) ? 1 : 0;
}

int xcf_direct_profile_available(uint32_t region, uint32_t host)
{
    (void)region;
    (void)host;
    return 0;
}

int xcf_visual_profile_available(uint32_t region, uint32_t host)
{
    (void)region;
    (void)host;
    return 0;
}
