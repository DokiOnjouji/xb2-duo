/*
 * XC2-Duo P2.3 read-only source, adapted from the P2.2 diagnostic probe.
 *
 * Only host->is_mapped/read_memory are called.  No write_memory, guest call,
 * ROM/fs/save/texture or network callback exists in this file.  Every output is
 * cleared at entry; a failed/partial/torn read never keeps a previous sample.
 */
#include "xc2_p23_reader.h"

#include <stddef.h>
#include <string.h>

#define X23_TITLE_ID UINT64_C(0x0100F3400332C000)
#define X23_OFF_GAME_ENV_INSTANCE UINT64_C(0x00D6CBD8)
#define X23_OFF_GAME_ENV_MAP_ID UINT64_C(0x0000000C)
#define X23_OFF_GAME_ENV_LOAD_STATE UINT64_C(0x00000008)
#define X23_LOAD_STATE_SIZE UINT64_C(0x10)
#define X23_OFF_FORMATION_INSTANCE UINT64_C(0x00D6CC10)
#define X23_OFF_FORMATION_FOLLOW0_POS UINT64_C(0x00000140)
#define X23_OFF_FORMATION_PLAYER0_HANDLE UINT64_C(0x00000268)
#define X23_OFF_OBJ_MANAGER_THIS UINT64_C(0x00EACEE8)
#define X23_OFF_OBJINFO_DATA UINT64_C(0x00000020)
#define X23_OBJINFO_SIZE UINT64_C(0x00000420)
#define X23_OFF_OBJINFO_USED_BITS UINT64_C(0x00420020)
#define X23_OFF_OBJINFO_HANDLE UINT64_C(0x00000008)
#define X23_OFF_OBJINFO_OBJ UINT64_C(0x00000018)
#define X23_OFF_OBJ_COMPONENTS UINT64_C(0x00000038)
#define X23_OFF_COMPONENT_FRAME UINT64_C(0x00000010)
#define X23_OFF_FRAME_WORLD_POS UINT64_C(0x00000040)
#define X23_MIN_MAIN_SIZE (X23_OFF_OBJ_MANAGER_THIS + UINT64_C(8))

static const uint8_t kBuildPrefix[8] = {
    0xA1, 0xB3, 0x49, 0xC6, 0x5F, 0x6E, 0xC4, 0x2D
};

static int x23_add_u64(uint64_t a, uint64_t b, uint64_t *out) {
    if (!out || a > UINT64_MAX - b) return 0;
    *out = a + b;
    return 1;
}

static int x23_add_checked(uint64_t base, uint64_t offset, uint64_t *out) {
    if (!base || !out || base > UINT64_MAX - offset) return 0;
    *out = base + offset;
    return 1;
}

static int x23_read_guest(const EdenDsmodHostApi *host, uint64_t address, void *out,
                          size_t size) {
    if (!host || !out || !size || !address || !host->is_mapped || !host->read_memory)
        return 0;
    if (address > UINT64_MAX - (uint64_t)size) return 0;
    if (!host->is_mapped(host->userdata, address, size)) return 0;
    return host->read_memory(host->userdata, address, out, size) != 0;
}

static int x23_read_main(const EdenDsmodHostApi *host, uint64_t offset, void *out,
                         size_t size) {
    uint64_t address;
    if (!host || !out || !size || !host->main_base) return 0;
    if (offset > host->main_size || (uint64_t)size > host->main_size - offset) return 0;
    if (!x23_add_u64(host->main_base, offset, &address)) return 0;
    return x23_read_guest(host, address, out, size);
}

static int x23_read_main_u64(const EdenDsmodHostApi *host, uint64_t offset,
                             uint64_t *out) {
    return x23_read_main(host, offset, out, sizeof(*out));
}

int x23_finite_bits(uint32_t bits) {
    return (bits & UINT32_C(0x7F800000)) != UINT32_C(0x7F800000);
}

float x23_float_from_bits(uint32_t bits) {
    union { uint32_t u; float f; } v;
    v.u = bits;
    return v.f;
}

static int x23_read_vec3_stable(const EdenDsmodHostApi *host, uint64_t address,
                                uint32_t out[3]) {
    uint32_t a[4], b[4];
    if (!host || !out) return 0;
    if (!x23_read_guest(host, address, a, sizeof(a))) return 0;
    if (!x23_read_guest(host, address, b, sizeof(b))) return 0;
    if (a[0] != b[0] || a[1] != b[1] || a[2] != b[2]) return 0;
    if (!x23_finite_bits(a[0]) || !x23_finite_bits(a[1]) || !x23_finite_bits(a[2]))
        return 0;
    out[0] = a[0]; out[1] = a[1]; out[2] = a[2];
    return 1;
}

static int x23_read_map_id(const EdenDsmodHostApi *host, uint32_t *out) {
    uint64_t env = 0, address = 0;
    uint32_t first = 0, second = 0;
    if (!host || !out) return 0;
    if (!x23_read_main_u64(host, X23_OFF_GAME_ENV_INSTANCE, &env)) return 0;
    if (!x23_add_checked(env, X23_OFF_GAME_ENV_MAP_ID, &address)) return 0;
    if (!x23_read_guest(host, address, &first, sizeof(first))) return 0;
    if (!x23_read_guest(host, address, &second, sizeof(second))) return 0;
    if (first != second) return 0;
    *out = first;
    return 1;
}

/*
 * Read GfGameEnv::m_mapjump / m_mapjumpEnd / m_mapjumpWithSaveData, m_mapJumpID
 * and m_fadeTimer as one stable read-only block.  The first three are C++ bool
 * fields, so any byte other than 0/1 makes the whole gate fail closed.  The
 * block is read twice and must match byte-for-byte.  No game code is invoked.
 */
static int x23_read_load_state(const EdenDsmodHostApi *host, X23Reading *r) {
    uint64_t env = 0, env2 = 0, address = 0;
    uint8_t a[16], b[16];
    uint32_t fade_bits = 0, map_jump_id = 0;
    if (!host || !r) return 0;
    if (!x23_read_main_u64(host, X23_OFF_GAME_ENV_INSTANCE, &env) ||
        !x23_read_main_u64(host, X23_OFF_GAME_ENV_INSTANCE, &env2) || !env || env != env2)
        return 0;
    if (!x23_add_checked(env, X23_OFF_GAME_ENV_LOAD_STATE, &address)) return 0;
    if (address > UINT64_MAX - X23_LOAD_STATE_SIZE) return 0;
    if (!x23_read_guest(host, address, a, sizeof(a))) return 0;
    if (!x23_read_guest(host, address, b, sizeof(b))) return 0;
    if (memcmp(a, b, sizeof(a)) != 0) return 0;
    if (a[0] > 1 || a[1] > 1 || a[2] > 1) return 0;
    memcpy(&map_jump_id, a + 8, sizeof(map_jump_id));
    memcpy(&fade_bits, a + 12, sizeof(fade_bits));
    if (!x23_finite_bits(fade_bits)) return 0;
    r->mapjump = a[0];
    r->mapjump_end = a[1];
    r->mapjump_with_save = a[2];
    r->map_jump_id = map_jump_id;
    r->fade_timer_bits = fade_bits;
    r->flags |= X23_F_LOADSTATE;
    if (a[0] || a[1]) r->flags |= X23_F_MAPJUMP;
    return 1;
}

static int x23_resolve_direct(const EdenDsmodHostApi *host, uint64_t handle,
                              uint32_t out[3]) {
    uint64_t manager = 0, slot_info = 0, info_handle = 0, obj = 0;
    uint64_t component = 0, frame = 0, address = 0, bits_address = 0;
    uint64_t slot_offset, slot;
    uint32_t used_word = 0;
    if (!host || !handle || handle == UINT64_MAX) return 0;
    if (!x23_read_main_u64(host, X23_OFF_OBJ_MANAGER_THIS, &manager) || !manager)
        return 0;
    slot = handle & UINT64_C(0xFFF);
    if (!x23_add_checked(manager, X23_OFF_OBJINFO_USED_BITS +
                         (slot >> 5) * UINT64_C(4), &bits_address))
        return 0;
    if (!x23_read_guest(host, bits_address, &used_word, sizeof(used_word))) return 0;
    if (!(used_word & (UINT32_C(1) << (slot & 31)))) return 0;
    slot_offset = slot * X23_OBJINFO_SIZE;
    if (!x23_add_u64(slot_offset, X23_OFF_OBJINFO_DATA, &slot_offset)) return 0;
    if (!x23_add_checked(manager, slot_offset, &slot_info)) return 0;
    if (!x23_add_checked(slot_info, X23_OFF_OBJINFO_HANDLE, &address)) return 0;
    if (!x23_read_guest(host, address, &info_handle, sizeof(info_handle))) return 0;
    if (info_handle != handle) return 0;
    if (!x23_add_checked(slot_info, X23_OFF_OBJINFO_OBJ, &address)) return 0;
    if (!x23_read_guest(host, address, &obj, sizeof(obj)) || !obj) return 0;
    if (!x23_add_checked(obj, X23_OFF_OBJ_COMPONENTS, &address)) return 0;
    if (!x23_read_guest(host, address, &component, sizeof(component)) || !component)
        return 0;
    if (!x23_add_checked(component, X23_OFF_COMPONENT_FRAME, &address)) return 0;
    if (!x23_read_guest(host, address, &frame, sizeof(frame)) || !frame) return 0;
    if (!x23_add_checked(frame, X23_OFF_FRAME_WORLD_POS, &address)) return 0;
    return x23_read_vec3_stable(host, address, out);
}

static void x23_probe_once(const EdenDsmodHostApi *host, X23Reading *r) {
    uint64_t formation = 0, handle = 0, address = 0;
    uint32_t cached[3] = {0, 0, 0}, direct[3] = {0, 0, 0};
    int cache_ok = 0, direct_ok = 0;
    if (!host || !r) return;
    if (x23_read_map_id(host, &r->map_id)) r->flags |= X23_F_MAP;
    (void)x23_read_load_state(host, r);
    if (!x23_read_main_u64(host, X23_OFF_FORMATION_INSTANCE, &formation) || !formation)
        return;
    if (!x23_add_checked(formation, X23_OFF_FORMATION_PLAYER0_HANDLE, &address)) return;
    if (!x23_read_guest(host, address, &handle, sizeof(handle))) return;
    if (!handle || handle == UINT64_MAX) return;
    if (x23_add_checked(formation, X23_OFF_FORMATION_FOLLOW0_POS, &address) &&
        x23_read_vec3_stable(host, address, cached))
        cache_ok = 1;
    direct_ok = x23_resolve_direct(host, handle, direct);
    if (direct_ok) {
        r->direct[0] = direct[0]; r->direct[1] = direct[1]; r->direct[2] = direct[2];
        r->flags |= X23_F_DIRECT;
    }
    if (cache_ok) {
        r->cache[0] = cached[0]; r->cache[1] = cached[1]; r->cache[2] = cached[2];
        r->flags |= X23_F_CACHE;
    }
    if (direct_ok && cache_ok && direct[0] == cached[0] &&
        direct[1] == cached[1] && direct[2] == cached[2])
        r->flags |= X23_F_AGREE;
}

void x23_read(const EdenDsmodHostApi *host, X23Reading *out) {
    if (!out) return;
    out->map_id = 0;
    out->direct[0] = out->direct[1] = out->direct[2] = 0;
    out->cache[0] = out->cache[1] = out->cache[2] = 0;
    out->flags = 0;
    out->mapjump = 0;
    out->mapjump_end = 0;
    out->mapjump_with_save = 0;
    out->map_jump_id = 0;
    out->fade_timer_bits = 0;
    if (!host || host->abi_version != EDEN_DSMOD_MODULE_ABI_VERSION ||
        host->abi_hash != EDEN_DSMOD_MODULE_ABI_HASH || host->title_id != X23_TITLE_ID)
        return;
    for (int i = 0; i < 8; ++i)
        if (host->build_id[i] != kBuildPrefix[i]) return;
    if (!host->main_base || host->main_size < X23_MIN_MAIN_SIZE) return;
    if (!host->is_mapped || !host->read_memory) return;
    x23_probe_once(host, out);
}
