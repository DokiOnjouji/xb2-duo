/* XC2-Duo P4 local guide-resource runtime (xc2-local preview data).
 *
 * Reads only package-local files:
 *   file:local-enhancement/catalog.bin
 *   file:local-enhancement/images/<entry_id>.rgba
 *
 * Text and images come from the user-designated xc2-local source.  Missing image or
 * corrupt resource is explicit; callers fall back to the inherited P1 text detail.
 */
#ifndef XC2_P4LOCAL_H
#define XC2_P4LOCAL_H

#include <stdint.h>
#include <stddef.h>

struct EdenDsmodHostApi;

enum {
    P4L_OK = 0,
    P4L_NO_IMAGE = 1,
    P4L_NO_CATALOG = 2,
    P4L_BAD_CATALOG = 3,
    P4L_NO_ENTRY = 4,
    P4L_MISSING_IMAGE = 5,
    P4L_BAD_SIZE = 6,
    P4L_BAD_CRC = 7
};

#define P4L_MAX_CATALOG_BYTES (2u * 1024u * 1024u)
#define P4L_MAX_IMAGE_W 400
#define P4L_MAX_IMAGE_H 225
#define P4L_MAX_IMAGE_BYTES (P4L_MAX_IMAGE_W * P4L_MAX_IMAGE_H * 4u)

typedef struct {
    const uint8_t *rgba; /* owned by the local-resource cache; valid until the next load */
    int w, h;
    int entry_id;
} P4lImageView;

void p4l_begin(const struct EdenDsmodHostApi *host);
int p4l_count(void);
int p4l_image_count(void);
int p4l_catalog_state(void);
int p4l_has_image(int entry_id);
int p4l_gallery_count(int entry_id);
int p4l_entry_state(int entry_id);
const char *p4l_title(int entry_id);
const char *p4l_text(int entry_id);
const char *p4l_state_name(int state);
int p4l_load_image(int entry_id, P4lImageView *out);
int p4l_load_image_n(int entry_id, int index, P4lImageView *out);

#endif
