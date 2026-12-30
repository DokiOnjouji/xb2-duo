/* Read-only JP 3.0.1 diagnostic reader inherited from plugins-p22/native/xc2_p22_probe.c. */
#ifndef XC2_P23_READER_H
#define XC2_P23_READER_H

#include <stdint.h>
#include "dsmod_module_abi.h"

#define X23_F_MAP 1u
#define X23_F_DIRECT 2u
#define X23_F_CACHE 4u
#define X23_F_AGREE 8u
#define X23_F_LOADSTATE 16u
#define X23_F_MAPJUMP 32u

typedef struct {
    uint32_t map_id;
    uint32_t direct[3]; /* IEEE-754 float bits x, y, z */
    uint32_t cache[3];
    uint32_t flags;
    /* Read-only GfGameEnv map-jump/load-state bytes (+0x8..+0xB). */
    uint8_t mapjump;
    uint8_t mapjump_end;
    uint8_t mapjump_with_save;
    uint32_t map_jump_id;
    uint32_t fade_timer_bits;
} X23Reading;

/* Uses only is_mapped/read_memory.  On every call all outputs are cleared first. */
void x23_read(const EdenDsmodHostApi *host, X23Reading *out);
int x23_finite_bits(uint32_t bits);
float x23_float_from_bits(uint32_t bits);

#endif
