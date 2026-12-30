/* XC2-Duo P1 text layer over the data/font worker's p1font.h (32px Noto Sans SC bitmap glyphs).
 * Provides the wrapping/pagination the UI needs on top of p1font_advance/measure/draw. The font
 * instance is selected per thread by the model adapter (tick thread vs asset worker). */
#include "xc2_text.h"
#include "xc2_model.h"
#include "p1font.h"

static P1Font *font(void) { return (P1Font *)xm_font(); }

static const unsigned char *u8_next(const unsigned char *p, uint32_t *out) {
    unsigned char c = p[0];
    if (c < 0x80) {
        *out = c;
        return p + 1;
    }
    int n;
    uint32_t cp;
    if ((c & 0xE0) == 0xC0) {
        n = 2;
        cp = c & 0x1Fu;
    } else if ((c & 0xF0) == 0xE0) {
        n = 3;
        cp = c & 0x0Fu;
    } else if ((c & 0xF8) == 0xF0) {
        n = 4;
        cp = c & 0x07u;
    } else {
        *out = 0xFFFDu;
        return p + 1;
    }
    for (int i = 1; i < n; ++i) {
        if ((p[i] & 0xC0) != 0x80) {
            *out = 0xFFFDu;
            return p + 1;
        }
        cp = (cp << 6) | (uint32_t)(p[i] & 0x3Fu);
    }
    if (n == 2 && cp < 0x80) cp = 0xFFFDu;
    if (n == 3 && cp < 0x800) cp = 0xFFFDu;
    if (n == 4 && (cp < 0x10000 || cp > 0x10FFFF)) cp = 0xFFFDu;
    *out = cp;
    return p + n;
}

static int cp_advance(uint32_t cp) {
    P1Font *f = font();
    if (!f) return cp == ' ' ? 10 : 24;
    int a = p1font_advance(f, cp);
    if (a < 0) return cp == ' ' ? 10 : 24;
    if (a == 0 && cp != ' ') return 24;
    return a;
}

static int draw_run(Xc2Fb *fb, int x, int y, const char *s, int len, uint32_t argb, int scale) {
    if (!fb || !fb->p || !s || len <= 0) return 0;
    P1Font *f = font();
    if (!f) return 0;
    int r = (int)((argb >> 16) & 0xFFu), g = (int)((argb >> 8) & 0xFFu), b = (int)(argb & 0xFFu);
    return p1font_draw(f, fb->p, fb->w, fb->h, x, y, s, len, scale < 1 ? 1 : scale, r, g, b);
}

int tx_draw(Xc2Fb *fb, int x, int y, const char *utf8, uint32_t argb) {
    if (!utf8) return 0;
    const char *p = utf8;
    while (*p && *p != '\n' && *p != '\r') ++p;
    int len = (int)(p - utf8);
    if (len <= 0) return 0;
    if (fb) draw_run(fb, x, y, utf8, len, argb, 1);
    P1Font *f = font();
    if (f) {
        int w = p1font_measure(f, utf8, len, 1);
        if (w >= 0) return w;
    }
    /* Fallback measurement via codepoints */
    int pen = 0;
    const unsigned char *q = (const unsigned char *)utf8;
    while ((const char *)q < p) {
        uint32_t cp;
        q = u8_next(q, &cp);
        if (cp == '\t') {
            pen += 16;
            continue;
        }
        if (cp >= 0x20) pen += cp_advance(cp);
    }
    return pen;
}

int tx_width(const char *utf8) {
    if (!utf8) return 0;
    const char *start = utf8;
    while (*utf8 && *utf8 != '\n' && *utf8 != '\r') ++utf8;
    int len = (int)(utf8 - start);
    if (len <= 0) return 0;
    P1Font *f = font();
    if (f) {
        int w = p1font_measure(f, start, len, 1);
        if (w >= 0) return w;
    }
    int pen = 0;
    const unsigned char *q = (const unsigned char *)start;
    while ((const char *)q < utf8) {
        uint32_t cp;
        q = u8_next(q, &cp);
        if (cp == '\t') {
            pen += 16;
            continue;
        }
        if (cp >= 0x20) pen += cp_advance(cp);
    }
    return pen;
}

int tx_width_s(const char *utf8, int scale) {
    if (scale < 1) scale = 1;
    if (!utf8) return 0;
    P1Font *f = font();
    if (f) {
        const char *e = utf8;
        while (*e && *e != '\n' && *e != '\r') ++e;
        int w = p1font_measure(f, utf8, (int)(e - utf8), scale);
        if (w >= 0) return w;
    }
    return tx_width(utf8) * scale;
}

int tx_draw_s(Xc2Fb *fb, int x, int y, const char *utf8, uint32_t argb, int scale) {
    if (!utf8) return 0;
    if (scale <= 1) return tx_draw(fb, x, y, utf8, argb);
    const char *p = utf8;
    while (*p && *p != '\n' && *p != '\r') ++p;
    int len = (int)(p - utf8);
    if (len <= 0) return 0;
    if (fb) draw_run(fb, x, y, utf8, len, argb, scale);
    return tx_width_s(utf8, scale);
}

/* ---- P4.7 compact UI typography --------------------------------------------------------- */
static int px_metric(int v, int px) {
    if (v >= 0) return (v * px + 16) / 32;
    return -(((-v) * px + 16) / 32);
}

static int glyph_adv_px(P1Font *f, uint32_t cp, int px) {
    const unsigned char *rec = p1font__find(f, cp);
    int adv = rec ? (int)rec[12] : P1FONT_FALLBACK_ADV;
    return (adv * px + 16) / 32;
}

int tx_width_px(const char *utf8, int px) {
    if (!utf8 || px <= 0) return 0;
    P1Font *f = font();
    if (!f) return 0;
    int pen = 0;
    const unsigned char *p = (const unsigned char *)utf8;
    while (*p) {
        uint32_t cp;
        p = u8_next(p, &cp);
        if (cp == '\n' || cp == '\r') break;
        if (cp == '\t') { pen += (16 * px + 16) / 32; continue; }
        if (cp < 0x20) continue;
        pen += glyph_adv_px(f, cp, px);
    }
    return pen;
}

static int scaled_cov(const P1Glyph *gl, int dx, int dy, int dw, int dh) {
    if (!gl || !gl->bits || gl->w <= 0 || gl->h <= 0 || dw <= 0 || dh <= 0) return 0;
    int sx0 = (dx * gl->w) / dw;
    int sx1 = ((dx + 1) * gl->w + dw - 1) / dw;
    int sy0 = (dy * gl->h) / dh;
    int sy1 = ((dy + 1) * gl->h + dh - 1) / dh;
    if (sx1 <= sx0) sx1 = sx0 + 1;
    if (sy1 <= sy0) sy1 = sy0 + 1;
    if (sx1 > gl->w) sx1 = gl->w;
    if (sy1 > gl->h) sy1 = gl->h;
    int sum = 0, n = 0;
    for (int sy = sy0; sy < sy1; ++sy)
        for (int sx = sx0; sx < sx1; ++sx) {
            sum += gl->bits[(size_t)sy * (size_t)gl->w + (size_t)sx];
            ++n;
        }
    return n ? (sum + n / 2) / n : 0;
}

static int draw_run_px(Xc2Fb *fb, int x, int y, const char *s, int len, uint32_t argb, int px) {
    if (!fb || !fb->p || !s || len <= 0 || px <= 0) return 0;
    P1Font *f = font();
    if (!f) return 0;
    int r = (int)((argb >> 16) & 0xFFu), g = (int)((argb >> 8) & 0xFFu), b = (int)(argb & 0xFFu);
    int pen = x;
    const unsigned char *p = (const unsigned char *)s;
    const unsigned char *end = p + len;
    while (p < end) {
        uint32_t cp;
        const unsigned char *next = u8_next(p, &cp);
        if (cp == '\n' || cp == '\r') break;
        if (cp == '\t') { pen += (16 * px + 16) / 32; p = next; continue; }
        if (cp < 0x20) { p = next; continue; }
        P1Glyph gl;
        int rc = p1font_glyph(f, cp, &gl);
        if (rc < 0) break;
        if (rc == 0) {
            int w = (20 * px + 16) / 32, h = (26 * px + 16) / 32;
            int t = px >= 24 ? 2 : 1;
            if (w > 2 * t && h > 2 * t) {
                p1font__fill(fb->p, fb->w, fb->h, pen + t, y + t, w - 2 * t, t, r, g, b);
                p1font__fill(fb->p, fb->w, fb->h, pen + t, y + h - 2 * t, w - 2 * t, t, r, g, b);
                p1font__fill(fb->p, fb->w, fb->h, pen + t, y + t, t, h - 2 * t, r, g, b);
                p1font__fill(fb->p, fb->w, fb->h, pen + w - 2 * t, y + t, t, h - 2 * t, r, g, b);
            }
            pen += (P1FONT_FALLBACK_ADV * px + 16) / 32;
            p = next;
            continue;
        }
        int dw = (gl.w * px + 16) / 32, dh = (gl.h * px + 16) / 32;
        if (gl.w > 0 && dw < 1) dw = 1;
        if (gl.h > 0 && dh < 1) dh = 1;
        int gx = pen + px_metric(gl.bx, px);
        int gy = y + px_metric(gl.by, px);
        for (int dy = 0; dy < dh; ++dy)
            for (int dx = 0; dx < dw; ++dx) {
                int cov = scaled_cov(&gl, dx, dy, dw, dh);
                if (cov > 0)
                    p1font__blend(fb->p, fb->w, fb->h, gx + dx, gy + dy, r, g, b, cov);
            }
        pen += (gl.adv * px + 16) / 32;
        p = next;
    }
    return pen - x;
}

int tx_draw_px(Xc2Fb *fb, int x, int y, const char *utf8, uint32_t argb, int px) {
    if (!utf8 || px <= 0) return 0;
    const char *p = utf8;
    while (*p && *p != '\n' && *p != '\r') ++p;
    int len = (int)(p - utf8);
    if (len <= 0) return 0;
    if (fb) draw_run_px(fb, x, y, utf8, len, argb, px);
    return tx_width_px(utf8, px);
}

int tx_draw_clip_px(Xc2Fb *fb, int x, int y, int maxw, const char *utf8, uint32_t argb, int px) {
    if (!utf8 || maxw <= 0 || px <= 0) return 0;
    int full = tx_width_px(utf8, px);
    if (full <= maxw) return tx_draw_px(fb, x, y, utf8, argb, px);
    P1Font *f = font();
    if (!f) return 0;
    int ellw = glyph_adv_px(f, 0x2026, px);
    if (ellw <= 0) ellw = (20 * px + 16) / 32;
    int limit = maxw - ellw;
    if (limit < 0) limit = 0;
    int pen = 0;
    const unsigned char *start = (const unsigned char *)utf8;
    const unsigned char *p = start;
    const unsigned char *cut = p;
    while (*p) {
        uint32_t cp;
        const unsigned char *next = u8_next(p, &cp);
        if (cp == '\n' || cp == '\r') break;
        int adv = (cp == '\t') ? (16 * px + 16) / 32 : glyph_adv_px(f, cp, px);
        if (pen + adv > limit) break;
        pen += adv;
        p = next;
        cut = next;
    }
    if (fb) {
        int len = (int)(cut - start);
        if (len > 0) draw_run_px(fb, x, y, (const char *)start, len, argb, px);
        draw_run_px(fb, x + pen, y, "\xE2\x80\xA6", 3, argb, px);
    }
    return pen + ellw;
}

int tx_draw_center_px(Xc2Fb *fb, int cx, int y, int maxw, const char *utf8, uint32_t argb, int px) {
    int w = tx_width_px(utf8, px);
    if (w > maxw) return tx_draw_clip_px(fb, cx - maxw / 2, y, maxw, utf8, argb, px);
    return tx_draw_px(fb, cx - w / 2, y, utf8, argb, px);
}

int tx_draw_clip(Xc2Fb *fb, int x, int y, int maxw, const char *utf8, uint32_t argb) {
    if (!utf8 || maxw <= 0) return 0;
    int full = tx_width(utf8);
    if (full <= maxw) return tx_draw(fb, x, y, utf8, argb);
    P1Font *f = font();
    int ellw = cp_advance(0x2026);
    if (ellw <= 0) ellw = 24;
    int limit = maxw - ellw;
    if (limit < 0) limit = 0;
    int pen = 0;
    const unsigned char *p = (const unsigned char *)utf8;
    const unsigned char *cut = p;
    while (*p) {
        if (*p == '\n' || *p == '\r') break;
        uint32_t cp;
        const unsigned char *q = u8_next(p, &cp);
        int adv = cp == '\t' ? 16 : cp_advance(cp);
        if (pen + adv > limit) break;
        pen += adv;
        p = q;
        cut = q;
    }
    if (fb) {
        int len = (int)(cut - (const unsigned char *)utf8);
        if (len > 0) draw_run(fb, x, y, utf8, len, argb, 1);
        P1Font *ff = font();
        if (ff) {
            int r = (int)((argb >> 16) & 0xFFu), g = (int)((argb >> 8) & 0xFFu),
                b = (int)(argb & 0xFFu);
            p1font_draw(ff, fb->p, fb->w, fb->h, x + pen, y, "\xE2\x80\xA6", 3, 1, r, g, b);
        }
    }
    pen += ellw;
    (void)f;
    return pen;
}

int tx_draw_center(Xc2Fb *fb, int cx, int y, int maxw, const char *utf8, uint32_t argb) {
    int w = tx_width(utf8);
    if (w > maxw) return tx_draw_clip(fb, cx - maxw / 2, y, maxw, utf8, argb);
    return tx_draw(fb, cx - w / 2, y, utf8, argb);
}

/* Characters that must not start a line (simple CJK kinsoku). */
static int no_line_start(uint32_t cp) {
    switch (cp) {
        case 0x3001: case 0x3002: case 0xFF0C: case 0xFF0E: case 0xFF1B: case 0xFF1A:
        case 0xFF01: case 0xFF1F: case 0xFF09: case 0x300B: case 0x300D: case 0x300F:
        case 0x3011: case 0x3015: case 0x2026: case 0x00B7: case 0xFF05: case 0x201D:
        case 0x2019: case 0x002C: case 0x002E: case 0x003B: case 0x003A: case 0x0021:
        case 0x003F: case 0x0029: case 0x005D: case 0x007D:
            return 1;
        default:
            return 0;
    }
}

static int is_wordchar(uint32_t cp) {
    return (cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
           cp == '_' || cp == '-';
}

static int has_visible_rest(const char *p) {
    if (!p) return 0;
    while (*p) {
        if (*p != '\n' && *p != '\r' && *p != ' ' && *p != '\t') return 1;
        ++p;
    }
    return 0;
}

int tx_page(Xc2Fb *fb, int x, int y, int maxw, int max_lines, int line_h, const char *text,
            uint32_t argb, const char **next) {
    const unsigned char *p = (const unsigned char *)(text ? text : "");
    int line = 0;
    int ly = y;
    if (line_h <= 0) line_h = XC2_LINE_H;
    while (line < max_lines && *p) {
        if (*p == '\r') {
            ++p;
            continue;
        }
        if (*p == '\n') {
            ++p;
            ++line;
            ly += line_h;
            continue;
        }
        while (*p == ' ') ++p;
        if (*p == '\n' || *p == '\r') continue;
        if (!*p) break;
        const unsigned char *line_start = p;
        const unsigned char *q = p;
        const unsigned char *last_space = 0;
        int pen = 0;
        while (*q && *q != '\n' && *q != '\r') {
            uint32_t cp;
            const unsigned char *r = u8_next(q, &cp);
            int adv = cp == '\t' ? 16 : cp_advance(cp);
            if (pen > 0 && pen + adv > maxw) {
                if (no_line_start(cp)) {
                    pen += adv;
                    q = r;
                    break;
                }
                break;
            }
            pen += adv;
            if (cp == ' ' || cp == '\t') last_space = q;
            q = r;
        }
        if (*q && *q != '\n' && *q != '\r' && q > line_start) {
            uint32_t cp;
            u8_next(q, &cp);
            if (is_wordchar(cp) && last_space && last_space > line_start) q = last_space;
        }
        const unsigned char *draw_end = q;
        while (draw_end > line_start && (draw_end[-1] == ' ' || draw_end[-1] == '\t')) --draw_end;
        if (fb) {
            int len = (int)(draw_end - line_start);
            if (len > 0) draw_run(fb, x, ly, (const char *)line_start, len, argb, 1);
        }
        p = q;
        while (*p == ' ' || *p == '\t') ++p;
        /* A hard line break terminates the line just drawn: consume it now,
         * otherwise the next loop iteration would count it a second time and
         * turn every explicit newline into a blank line.  A second newline
         * remains for the normal top-of-loop handling and is an intentional
         * empty paragraph line. */
        if (*p == '\r') {
            ++p;
            if (*p == '\n') ++p;
        } else if (*p == '\n') {
            ++p;
        }
        ++line;
        ly += line_h;
    }
    if (next) *next = has_visible_rest((const char *)p) ? (const char *)p : 0;
    return line;
}

int tx_page_count(const char *text, int maxw, int max_lines, int line_h) {
    int pages = 0;
    const char *p = text ? text : "";
    if (!*p) return 1;
    while (p) {
        const char *next = 0;
        tx_page(0, 0, 0, maxw, max_lines, line_h, p, 0xFFFFFFFFu, &next);
        ++pages;
        if (!next || next == p) break;
        p = next;
        if (pages > 20000) break;
    }
    return pages < 1 ? 1 : pages;
}

int tx_draw_wrap(Xc2Fb *fb, int x, int y, int maxw, int max_lines, int line_h, const char *utf8,
                 uint32_t argb) {
    return tx_page(fb, x, y, maxw, max_lines, line_h, utf8, argb, 0);
}
