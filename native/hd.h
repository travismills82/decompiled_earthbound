#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Renderer-only state. Never serialized with the emulated machine. All changes
 * happen between frames, on the same thread as the PPU. */
typedef enum { EB_ORIGINAL, EB_SMOOTH, EB_CUSTOM } EbGraphics;
typedef enum { HD_OK, HD_MISSING, HD_INVALID, HD_NO_MEMORY, HD_IO } HdResult;
#define EB_PACK "textures.ebhd"
#define EB_PACK_LIMIT (32u*1024u*1024u)
extern EbGraphics eb_graphics;
extern unsigned eb_hd_count, eb_hd_scale;
extern uint16_t *eb_hd_pixels;
extern bool eb_hd_collect;
extern unsigned eb_hd_hits;

HdResult eb_hd_load(const char *path, bool install);
bool eb_hd_select(EbGraphics mode);
void eb_hd_close(void);
bool eb_hd_capture(const char *path);
bool eb_hd_finish(unsigned *count, bool *full);
void eb_hd_begin(void);
const uint8_t *eb_hd_tile(unsigned set, unsigned bpp, unsigned slot,
                         const uint8_t *planes, const uint16_t *palette);
const uint16_t *eb_smooth4x(const uint16_t *src);
extern const char eb_smooth_shader[];
