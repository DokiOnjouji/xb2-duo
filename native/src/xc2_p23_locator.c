#include "xc2_p23_locator.h"
#include "xc2_follow.h"

#include <stddef.h>

/*
 * Source bounds are copied from data/maps.json (itself built from the existing
 * offline Mapinfo, source field only).  The acceptance record P22-JP.md has:
 *   map 3 + ( 17.503, 15.383,  6.744)  canteen
 *   map 3 + ( -1.265, 16.052, -6.874)  inn counter / still / hidden HUD
 *   map 3 + (  7.374, -6.000, -1.630)  central exchange after stairs
 *
 * Evidence windows: axis-aligned hull of the measured samples plus 1.0 on
 * X/Y/Z.  These margins are a deliberately blunt safety choice, not measured
 * tolerances or a claim about unseen terrain / floor thresholds.  The P2.6
 * additions are ma02a_f05, ma02a_f06 (both raw map 3) and ma05a_c_03
 * (Torigoth, raw map 6).  P2.9 adds two separately measured Gormott upper-level
 * windows (ma05a_f02 lookout and ma05a_f05 spine boundary).  Each window is
 * independent and fails closed.
 */
const P23Candidate p23_candidates[P23_CANDIDATE_COUNT] = {
    {
        "ma02a_f03", "p23:jp301:m3:ma02a_f03", "商会·实测上层窗", 3003, 3u,
        -57.0, 95.0, -38.78085, 40.57231, 304u, 160u,
        -2.265, 18.503,
        14.383, 17.052,
        -7.874, 7.744
    },
    {
        "ma02a_f01", "p23:jp301:m3:ma02a_f01", "商会·实测下层窗", 3001, 3u,
        -91.5, 128.5, -121.4843, 118.5157, 440u, 481u,
        6.374, 8.374,
        -8.000, -4.000,
        -2.630, -0.630
    },
    {
        "ma02a_f05", "p23:jp301:m3:ma02a_f05", "商会·实测飞行甲板窗", 3005, 3u,
        -120.5, 135.5, -70.30455, 67.65265, 512u, 277u,
        2.685, 6.607,
        26.423, 28.423,
        7.267, 10.545
    },
    {
        "ma02a_f06", "p23:jp301:m3:ma02a_f06", "商会·实测操舵室窗", 3006, 3u,
        -2.0, 86.0, -25.62831, 26.37169, 176u, 105u,
        15.873, 19.380,
        36.833, 38.838,
        -1.718, 2.759
    },
    {
        "ma05a_c_03", "p23:jp301:m6:ma05a_c_03", "古拉·实测托里格拱门窗", 3007, 6u,
        135.0, 755.0, 123.6898, 488.6898, 1100u, 648u,
        157.512, 161.705,
        -9.648, -7.372,
        208.833, 212.675
    },
    {
        "ma02a_f07", "p23:jp301:m3:ma02a_f07", "商会·实测集市窗", 3008, 3u,
        5.0, 57.0, -14.9633, 14.0367, 104u, 66u,
        5.312, 9.095,
        -7.000, -5.000,
        10.094, 13.792
    },
    {
        "ma02a_f08", "p23:jp301:m3:ma02a_f08", "商会·实测仓库窗", 3009, 3u,
        -8.0, 88.0, -19.96267, 20.11966, 192u, 84u,
        66.767, 70.254,
        -8.740, -6.740,
        -13.728, -10.423
    },
    {
        "ma05a_f02", "p23:jp301:m6:ma05a_f02", "古拉·实测上层右半身眺望窗", 3010, 6u,
        -680.5, 907.5, -552.8474, 507.7294, 1100u, 735u,
        -398.918, -395.602,
        26.418, 28.444,
        278.696, 280.845
    },
    {
        "ma05a_f05", "p23:jp301:m6:ma05a_f05", "古拉·实测上层左半身脊椎窗", 3011, 6u,
        -892.0, 288.0, -1052.665, -488.9182, 1100u, 526u,
        63.829, 66.453,
        83.057, 85.242,
        -538.035, -533.229
    }
};

static int p23_finite(double v) {
    return v == v && (v - v) == 0.0;
}

int p23_classify(const P23ClassInput *in, int *candidate) {
    int c;
    const P23Candidate *w;
    if (candidate) *candidate = -1;
    if (!in || !candidate) return P23_R_READ_UNAVAILABLE;
    /* This gate is independent of the coordinate sample and executes before
     * every map/window decision.  Missing/invalid load state fails closed. */
    if (!in->load_state_ok) return P23_R_READ_UNAVAILABLE;
    if (in->mapjump_active) return P23_R_MAPJUMP_ACTIVE;
    /* CACHE_MISMATCH is diagnostic only now: the direct world position + map is
     * the position source.  A missing/不同意 cache copy must never hide the
     * player point or stop map-switch confirmation. */
    if (!in->map_ok || !in->direct_ok) return P23_R_READ_UNAVAILABLE;
    if (!p23_finite(in->x) || !p23_finite(in->y) || !p23_finite(in->z))
        return P23_R_INVALID_COORD;
    {
        int map_supported = 0, y_supported = 0;
        c = -1;
        for (int i = 0; i < P23_CANDIDATE_COUNT; ++i) {
            if (in->map_id != p23_candidates[i].raw_map_id) continue;
            map_supported = 1;
            if (in->y >= p23_candidates[i].min_y && in->y <= p23_candidates[i].max_y) {
                y_supported = 1;
                /* Y bands may overlap (f01/f07/f08 at Argentum ground level).
                 * Pick a window that also contains X/Z; otherwise the final
                 * answer below is OUTSIDE_VERIFIED, not LAYER_UNVERIFIED. */
                if (in->x >= p23_candidates[i].min_x && in->x <= p23_candidates[i].max_x &&
                    in->z >= p23_candidates[i].min_z && in->z <= p23_candidates[i].max_z) {
                    c = i;
                    break;
                }
            }
        }
        if (!map_supported) return P23_R_RAW_MAP_UNSUPPORTED;
        if (c < 0) return y_supported ? P23_R_OUTSIDE_VERIFIED : P23_R_LAYER_UNVERIFIED;
    }

    w = &p23_candidates[c];
    if (in->x < w->min_x || in->x > w->max_x ||
        in->z < w->min_z || in->z > w->max_z)
        return P23_R_OUTSIDE_VERIFIED;
    *candidate = c;
    return P23_CLASS_OK;
}

int p23_candidate_by_map_key(const char *key) {
    int i;
    if (!key) return -1;
    for (i = 0; i < P23_CANDIDATE_COUNT; ++i) {
        const char *a = p23_candidates[i].map_key;
        const char *b = key;
        while (*a && *a == *b) { ++a; ++b; }
        if (*a == '\0' && *b == '\0') return i;
    }
    return -1;
}

int p23_project_pct(int candidate, double x, double z, double *xp, double *yp) {
    const P23Candidate *w;
    double dx, dz;
    if (candidate < 0 || candidate >= P23_CANDIDATE_COUNT || !xp || !yp) return 0;
    w = &p23_candidates[candidate];
    dx = w->upper_x - w->lower_x;
    dz = w->upper_z - w->lower_z;
    if (!(dx > 0.0) || !(dz > 0.0)) return 0;
    /* Mapinfo source rectangle, positive X right and positive Z down. */
    *xp = (x - w->lower_x) / dx * 100.0;
    *yp = (z - w->lower_z) / dz * 100.0;
    return *xp == *xp && *yp == *yp && *xp >= 0.0 && *xp <= 100.0 &&
           *yp >= 0.0 && *yp <= 100.0;
}

int p23_milli(double v) {
    double s = v * 1000.0;
    return s >= 0.0 ? (int)(s + 0.5) : -(int)(-s + 0.5);
}

int p23_reason_to_xcf(int p23_reason) {
    switch (p23_reason) {
        case P23_R_DISABLED: return XCF_REASON_P23_DISABLED;
        case P23_R_MANUAL_PAUSE: return XCF_REASON_P23_MANUAL_PAUSE;
        case P23_R_READ_UNAVAILABLE: return XCF_REASON_SOURCE_UNAVAILABLE;
        case P23_R_CACHE_MISMATCH: return XCF_REASON_P23_CACHE_MISMATCH;
        case P23_R_INVALID_COORD: return XCF_REASON_INVALID_COORD;
        case P23_R_RAW_MAP_UNSUPPORTED: return XCF_REASON_P23_MAP_UNSUPPORTED;
        case P23_R_LAYER_UNVERIFIED: return XCF_REASON_P23_LAYER_UNVERIFIED;
        case P23_R_OUTSIDE_VERIFIED: return XCF_REASON_OUT_OF_BOUNDS;
        case P23_R_MAPJUMP_ACTIVE: return XCF_REASON_SCENE_RESET;
        case P23_R_PAGE_PAUSED: return XCF_REASON_PAUSED;
        default: return XCF_REASON_INVALID_SAMPLE;
    }
}

const char *p23_reason_name(int p23_reason) {
    switch (p23_reason) {
        case P23_CLASS_OK: return "OK";
        case P23_R_DISABLED: return "USER_DISABLED";
        case P23_R_MANUAL_PAUSE: return "MANUAL_PAUSE";
        case P23_R_READ_UNAVAILABLE: return "READ_UNAVAILABLE";
        case P23_R_CACHE_MISMATCH: return "CACHE_MISMATCH";
        case P23_R_INVALID_COORD: return "INVALID_COORD";
        case P23_R_RAW_MAP_UNSUPPORTED: return "RAW_MAP_UNSUPPORTED";
        case P23_R_LAYER_UNVERIFIED: return "LAYER_UNVERIFIED";
        case P23_R_OUTSIDE_VERIFIED: return "OUTSIDE_VERIFIED";
        case P23_R_MAPJUMP_ACTIVE: return "MAPJUMP_ACTIVE";
        case P23_R_PAGE_PAUSED: return "PAGE_PAUSED";
        default: return "UNKNOWN";
    }
}

const char *p23_reason_zh(int p23_reason, int follow_reason, int enabled, int paused) {
    if (!enabled) return "用户开关关闭";
    if (paused) return "已手动暂停";
    if (p23_reason < 0) {
        switch (p23_reason) {
            case P23_R_READ_UNAVAILABLE: return "加载中或读源不可用，已清除标记";
            case P23_R_CACHE_MISMATCH: return "直接坐标与缓存不一致，已清除标记";
            case P23_R_INVALID_COORD: return "坐标不是有限数，已清除标记";
            case P23_R_RAW_MAP_UNSUPPORTED: return "原始地图号不在实测范围，已清除标记";
            case P23_R_LAYER_UNVERIFIED: return "Y 不在任一实测小窗，层未验证，已清除标记";
            case P23_R_OUTSIDE_VERIFIED: return "X/Z 超出实测小窗，区域未验证，已清除标记";
            case P23_R_MAPJUMP_ACTIVE: return "检测到地图跳转/加载，已清除标记";
            case P23_R_PAGE_PAUSED: return "页面切换暂停中，已停止读源并清除旧点";
            default: return "读源无效，已清除标记";
        }
    }
    switch ((xcf_reason)follow_reason) {
        case XCF_REASON_LOCATION_UPDATED: return "定位有效，玩家标记已更新";
        case XCF_REASON_SWITCHED: return "已跟随切层并显示玩家标记";
        case XCF_REASON_AWAITING_CONFIRMATION: return "读到候选层，等待第 2 次一致确认";
        case XCF_REASON_MANUAL_HOLD: return "手动选图保护中，暂不自动切图";
        case XCF_REASON_COOLDOWN: return "自动切层冷却中";
        case XCF_REASON_RESUME_DISCARDED: return "已恢复，旧样本已丢弃，等待新样本";
        case XCF_REASON_PAUSED: return "页面切换暂停中，已清除标记";
        case XCF_REASON_STALE: return "样本已过期，已清除标记";
        case XCF_REASON_DUPLICATE: return "重复样本已忽略";
        case XCF_REASON_TIME_REVERSED: return "时间倒退，已清除标记";
        case XCF_REASON_OUT_OF_ORDER: return "样本乱序，已清除标记";
        case XCF_REASON_NO_VERIFIED_SOURCE: return "实验定位源尚未启用";
        case XCF_REASON_MANUAL_SELECTION: return "已手动选图，旧标记已清除";
        case XCF_REASON_SOURCE_UNAVAILABLE: return "读源暂不可用，已清除标记";
        default: return "等待有效样本";
    }
}
