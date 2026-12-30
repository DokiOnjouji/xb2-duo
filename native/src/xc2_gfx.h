/* XC2-Duo P1: small self-contained RGBA framebuffer primitives (no game art, no libc headers). */
#ifndef XC2_GFX_H
#define XC2_GFX_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint8_t *p; /* RGBA8, top-left origin, row-major */
    int w;
    int h;
} Xc2Fb;

/* 0xAARRGGBB colours */
void fb_fill(Xc2Fb *fb, int x, int y, int w, int h, uint32_t argb);
void fb_blend_px(Xc2Fb *fb, int x, int y, uint32_t argb);
void fb_clear(Xc2Fb *fb, uint32_t argb);
void fb_round_rect(Xc2Fb *fb, int x, int y, int w, int h, int r, uint32_t fill, uint32_t border,
                   int bw);
void fb_circle(Xc2Fb *fb, int cx, int cy, int r, uint32_t argb);
void fb_ring(Xc2Fb *fb, int cx, int cy, int r, int thickness, uint32_t argb);
void fb_line(Xc2Fb *fb, int x0, int y0, int x1, int y1, int thickness, uint32_t argb);
void fb_triangle(Xc2Fb *fb, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t argb);
void fb_vgradient(Xc2Fb *fb, int x, int y, int w, int h, uint32_t top, uint32_t bottom);
/* Nearest-neighbour blit of a straight-alpha RGBA8 image into the destination rect, blended
 * over the framebuffer (clipped to the framebuffer bounds). Used for optional own basemaps. */
void fb_draw_rgba(Xc2Fb *fb, int dx, int dy, int dw, int dh, const uint8_t *src, int sw, int sh);

static inline uint32_t rgb(uint32_t hex) { return 0xFF000000u | (hex & 0xFFFFFFu); }

#endif
