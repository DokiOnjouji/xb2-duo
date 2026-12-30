/* XC2-Duo P1 text metrics/drawing over the bitmap font library (fixed 32px UI size). */
#ifndef XC2_TEXT_H
#define XC2_TEXT_H

#include "xc2_gfx.h"

#define XC2_FONT_PX 32
#define XC2_LINE_H 44

/* Display width (single line, no newline handling). */
int tx_width(const char *utf8);
/* Integer-scaled metrics/drawing (scale 1 = normal; used inside the 2x map picture). */
int tx_width_s(const char *utf8, int scale);
int tx_draw_s(Xc2Fb *fb, int x, int y, const char *utf8, uint32_t argb, int scale);
/* Draw a single line at (x, y) top-left; returns advance. Stops at '\n'. */
int tx_draw(Xc2Fb *fb, int x, int y, const char *utf8, uint32_t argb);
/* Draw a single line clipped to maxw; when clipped, appends a '…'. Returns drawn width. */
int tx_draw_clip(Xc2Fb *fb, int x, int y, int maxw, const char *utf8, uint32_t argb);
int tx_draw_center(Xc2Fb *fb, int cx, int y, int maxw, const char *utf8, uint32_t argb);

/* P4.7 compact UI typography: the PFI1 glyphs are still 32px source bitmaps, but these helpers
 * resample their coverage to a smaller target pixel size (22 title / 24 button / 18 auxiliary).
 * They never alter the full-size text APIs used by the docs pages. */
int tx_width_px(const char *utf8, int px);
int tx_draw_px(Xc2Fb *fb, int x, int y, const char *utf8, uint32_t argb, int px);
int tx_draw_clip_px(Xc2Fb *fb, int x, int y, int maxw, const char *utf8, uint32_t argb, int px);
int tx_draw_center_px(Xc2Fb *fb, int cx, int y, int maxw, const char *utf8, uint32_t argb, int px);
/* Word/CJK wrap drawing; returns number of lines drawn (up to max_lines). */
int tx_draw_wrap(Xc2Fb *fb, int x, int y, int maxw, int max_lines, int line_h, const char *utf8,
                 uint32_t argb);
/* One page of wrapped text. fb may be NULL to only measure. *next is set to the first byte of
 * the following page, or NULL when the text is exhausted. Returns lines drawn. */
int tx_page(Xc2Fb *fb, int x, int y, int maxw, int max_lines, int line_h, const char *text,
            uint32_t argb, const char **next);
/* Counts total pages for a text at the given layout. Returns >=1. */
int tx_page_count(const char *text, int maxw, int max_lines, int line_h);

#endif
