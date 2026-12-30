/* XC2-Duo P1 framebuffer primitives. */
#include "xc2_gfx.h"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static int iabs(int v) { return v < 0 ? -v : v; }

static void px_blend(uint8_t *p, uint32_t argb) {
    unsigned a = (argb >> 24) & 0xFFu;
    if (a == 0) return;
    unsigned r = (argb >> 16) & 0xFFu, g = (argb >> 8) & 0xFFu, b = argb & 0xFFu;
    if (a >= 255) {
        p[0] = (uint8_t)r;
        p[1] = (uint8_t)g;
        p[2] = (uint8_t)b;
        p[3] = 255;
        return;
    }
    unsigned inv = 255u - a;
    p[0] = (uint8_t)((r * a + (unsigned)p[0] * inv + 127u) / 255u);
    p[1] = (uint8_t)((g * a + (unsigned)p[1] * inv + 127u) / 255u);
    p[2] = (uint8_t)((b * a + (unsigned)p[2] * inv + 127u) / 255u);
    p[3] = 255;
}

void fb_blend_px(Xc2Fb *fb, int x, int y, uint32_t argb) {
    if (!fb || !fb->p || (unsigned)x >= (unsigned)fb->w || (unsigned)y >= (unsigned)fb->h) return;
    px_blend(fb->p + ((size_t)y * (size_t)fb->w + (size_t)x) * 4u, argb);
}

void fb_fill(Xc2Fb *fb, int x, int y, int w, int h, uint32_t argb) {
    if (!fb || !fb->p) return;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > fb->w ? fb->w : x + w, y1 = y + h > fb->h ? fb->h : y + h;
    if (x0 >= x1 || y0 >= y1) return;
    unsigned a = (argb >> 24) & 0xFFu;
    if (a == 255u) {
        uint8_t r = (uint8_t)((argb >> 16) & 0xFFu), g = (uint8_t)((argb >> 8) & 0xFFu),
                b = (uint8_t)(argb & 0xFFu);
        for (int yy = y0; yy < y1; ++yy) {
            uint8_t *p = fb->p + ((size_t)yy * (size_t)fb->w + (size_t)x0) * 4u;
            for (int xx = x0; xx < x1; ++xx) {
                p[0] = r;
                p[1] = g;
                p[2] = b;
                p[3] = 255;
                p += 4;
            }
        }
        return;
    }
    if (a == 0) return;
    for (int yy = y0; yy < y1; ++yy)
        for (int xx = x0; xx < x1; ++xx) px_blend(fb->p + ((size_t)yy * (size_t)fb->w + (size_t)xx) * 4u, argb);
}

void fb_clear(Xc2Fb *fb, uint32_t argb) {
    if (fb) fb_fill(fb, 0, 0, fb->w, fb->h, argb);
}

void fb_round_rect(Xc2Fb *fb, int x, int y, int w, int h, int r, uint32_t fill, uint32_t border,
                   int bw) {
    if (w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r < 0) r = 0;
    /* body */
    fb_fill(fb, x + r, y, w - 2 * r, h, fill);
    fb_fill(fb, x, y + r, r, h - 2 * r, fill);
    fb_fill(fb, x + w - r, y + r, r, h - 2 * r, fill);
    for (int cy = 0; cy < r; ++cy) {
        for (int cx = 0; cx < r; ++cx) {
            int dx = r - cx, dy = r - cy;
            /* distance test against the rounded corner (with half-pixel anti-alias) */
            int d2 = dx * dx + dy * dy;
            int rr = r * r;
            if (d2 > rr) continue;
            int cov = d2 <= rr - r ? 255 : (rr - d2) * 255 / r;
            if (cov > 255) cov = 255;
            uint32_t c = fill;
            int inside = (d2 <= (r - bw) * (r - bw)) || bw <= 0;
            if (border && (!inside)) c = border;
            if (bw <= 0 && !inside) c = fill;
            if ((c >> 24) == 255 && cov >= 250) {
                fb_blend_px(fb, x + cx, y + cy, c);
                fb_blend_px(fb, x + w - 1 - cx, y + cy, c);
                fb_blend_px(fb, x + cx, y + h - 1 - cy, c);
                fb_blend_px(fb, x + w - 1 - cx, y + h - 1 - cy, c);
            } else {
                unsigned a = ((c >> 24) & 0xFFu) * (unsigned)cov / 255u;
                uint32_t cc = (c & 0x00FFFFFFu) | (a << 24);
                fb_blend_px(fb, x + cx, y + cy, cc);
                fb_blend_px(fb, x + w - 1 - cx, y + cy, cc);
                fb_blend_px(fb, x + cx, y + h - 1 - cy, cc);
                fb_blend_px(fb, x + w - 1 - cx, y + h - 1 - cy, cc);
            }
        }
    }
    if (bw > 0 && border) {
        uint32_t b = border;
        /* top/bottom */
        fb_fill(fb, x + r, y, w - 2 * r, bw, b);
        fb_fill(fb, x + r, y + h - bw, w - 2 * r, bw, b);
        /* left/right */
        fb_fill(fb, x, y + r, bw, h - 2 * r, b);
        fb_fill(fb, x + w - bw, y + r, bw, h - 2 * r, b);
        /* quarter ring strokes */
        for (int cy = 0; cy < r; ++cy) {
            for (int cx = 0; cx < r; ++cx) {
                int dx = r - cx, dy = r - cy;
                int d2 = dx * dx + dy * dy;
                int lo = (r - bw) * (r - bw), hi = r * r;
                if (d2 > hi || d2 < lo) continue;
                fb_blend_px(fb, x + cx, y + cy, b);
                fb_blend_px(fb, x + w - 1 - cx, y + cy, b);
                fb_blend_px(fb, x + cx, y + h - 1 - cy, b);
                fb_blend_px(fb, x + w - 1 - cx, y + h - 1 - cy, b);
            }
        }
    }
}

void fb_circle(Xc2Fb *fb, int cx, int cy, int r, uint32_t argb) {
    if (!fb || r <= 0) return;
    for (int dy = -r; dy <= r; ++dy) {
        int span = (int)(0.5f + 0.0f);
        (void)span;
        for (int dx = -r; dx <= r; ++dx) {
            int d2 = dx * dx + dy * dy;
            if (d2 > r * r) continue;
            int cov = 255;
            /* one-pixel anti-aliased edge */
            if (d2 > (r - 1) * (r - 1)) {
                int outer = (r + 1) * (r + 1) - d2;
                int inner = d2 - (r - 1) * (r - 1);
                cov = outer * 255 / (outer + inner + 1);
                if (cov < 0) cov = 0;
                if (cov > 255) cov = 255;
            }
            unsigned a = ((argb >> 24) & 0xFFu) * (unsigned)cov / 255u;
            fb_blend_px(fb, cx + dx, cy + dy, (argb & 0xFFFFFFu) | (a << 24));
        }
    }
}

void fb_ring(Xc2Fb *fb, int cx, int cy, int r, int thickness, uint32_t argb) {
    if (!fb || r <= 0 || thickness <= 0) return;
    int r0 = r - thickness;
    if (r0 < 0) r0 = 0;
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            int d2 = dx * dx + dy * dy;
            if (d2 > r * r || d2 < r0 * r0) continue;
            fb_blend_px(fb, cx + dx, cy + dy, argb);
        }
    }
}

void fb_line(Xc2Fb *fb, int x0, int y0, int x1, int y1, int thickness, uint32_t argb) {
    int dx = iabs(x1 - x0), dy = iabs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    int t = thickness < 1 ? 1 : thickness;
    for (int guard = 0; guard < 100000; ++guard) {
        if (t == 1)
            fb_blend_px(fb, x0, y0, argb);
        else
            fb_fill(fb, x0 - t / 2, y0 - t / 2, t, t, argb);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void fb_triangle(Xc2Fb *fb, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t argb) {
    int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    int maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    for (int y = miny; y <= maxy; ++y) {
        for (int x = minx; x <= maxx; ++x) {
            int d0 = (x - x1) * (y0 - y1) - (x0 - x1) * (y - y1);
            int d1 = (x - x2) * (y1 - y2) - (x1 - x2) * (y - y2);
            int d2 = (x - x0) * (y2 - y0) - (x2 - x0) * (y - y0);
            int neg = (d0 < 0) || (d1 < 0) || (d2 < 0);
            int pos = (d0 > 0) || (d1 > 0) || (d2 > 0);
            if (!(neg && pos)) fb_blend_px(fb, x, y, argb);
        }
    }
}

void fb_vgradient(Xc2Fb *fb, int x, int y, int w, int h, uint32_t top, uint32_t bottom) {
    if (!fb || h <= 0) return;
    for (int i = 0; i < h; ++i) {
        int t = h > 1 ? i * 255 / (h - 1) : 0;
        unsigned tr = (top >> 16) & 0xFFu, tg = (top >> 8) & 0xFFu, tb = top & 0xFFu;
        unsigned br = (bottom >> 16) & 0xFFu, bg = (bottom >> 8) & 0xFFu, bb = bottom & 0xFFu;
        unsigned r = (tr * (255u - (unsigned)t) + br * (unsigned)t) / 255u;
        unsigned g = (tg * (255u - (unsigned)t) + bg * (unsigned)t) / 255u;
        unsigned b = (tb * (255u - (unsigned)t) + bb * (unsigned)t) / 255u;
        fb_fill(fb, x, y + i, w, 1, 0xFF000000u | (r << 16) | (g << 8) | b);
    }
}

void fb_draw_rgba(Xc2Fb *fb, int dx, int dy, int dw, int dh, const uint8_t *src, int sw, int sh) {
    if (!fb || !fb->p || !src || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;
    int x0 = dx < 0 ? 0 : dx, y0 = dy < 0 ? 0 : dy;
    int x1 = dx + dw > fb->w ? fb->w : dx + dw, y1 = dy + dh > fb->h ? fb->h : dy + dh;
    if (x0 >= x1 || y0 >= y1) return;
    for (int y = y0; y < y1; ++y) {
        int sy = (int)((long)(y - dy) * (long)sh / (long)dh);
        const uint8_t *row = src + ((size_t)sy * (size_t)sw) * 4u;
        for (int x = x0; x < x1; ++x) {
            int sx = (int)((long)(x - dx) * (long)sw / (long)dw);
            const uint8_t *s = row + (size_t)sx * 4u;
            unsigned a = s[3];
            if (!a) continue;
            uint8_t *d = fb->p + ((size_t)y * (size_t)fb->w + (size_t)x) * 4u;
            if (a >= 255u) {
                d[0] = s[0];
                d[1] = s[1];
                d[2] = s[2];
                d[3] = 255;
            } else {
                unsigned inv = 255u - a;
                d[0] = (uint8_t)((s[0] * a + (unsigned)d[0] * inv + 127u) / 255u);
                d[1] = (uint8_t)((s[1] * a + (unsigned)d[1] * inv + 127u) / 255u);
                d[2] = (uint8_t)((s[2] * a + (unsigned)d[2] * inv + 127u) / 255u);
                d[3] = 255;
            }
        }
    }
}

/* keep clampi referenced for linters */
static int xc2_gfx_clampi_unused(int v) { return clampi(v, 0, 1); }
void xc2_gfx_keep(void) { (void)xc2_gfx_clampi_unused; }
