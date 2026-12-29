#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Renderer-only state. Never serialized with the emulated machine. All changes
 * happen between frames, on the same thread as the PPU. */
typedef enum { EB_ORIGINAL, EB_SMOOTH, EB_CUSTOM, EB_POSTCARD } EbGraphics;
typedef enum { HD_OK, HD_MISSING, HD_INVALID, HD_NO_MEMORY, HD_IO } HdResult;
#define EB_PACK "textures.ebhd"
#define EB_PACK_TILES 262144u
#define EB_PACK_LIMIT (32u+EB_PACK_TILES*(68u+2u+4096u))
extern EbGraphics eb_graphics;
extern bool eb_hd_collect;
static inline bool eb_hd_active(void) {
    return eb_hd_collect && (eb_graphics==EB_CUSTOM || eb_graphics==EB_POSTCARD);
}
extern unsigned eb_hd_count, eb_hd_scale;
extern unsigned eb_custom_scale, eb_postcard_count;
extern uint16_t *eb_hd_pixels;
void eb_hd_intermediate(bool skip);
extern unsigned eb_hd_hits;

HdResult eb_hd_load(const char *path, bool install);
HdResult eb_postcard_export(const char *path);
bool eb_hd_select(EbGraphics mode);
void eb_hd_close(void);
bool eb_hd_capture(const char *path);
bool eb_hd_finish(unsigned *count, bool *full);
void eb_hd_begin(void);
typedef struct {
    uint8_t pixels[4096];
    // For each source pixel, bits 1..7 mark rows differing from the
    // row above. Bit 0 distinguishes repeated stripes from solid fills.
    uint8_t rows[64],flipped[64];
} EbHdTile;
const EbHdTile *eb_hd_tile(unsigned set, unsigned bpp, unsigned slot,
                         const uint8_t *planes, const uint16_t *palette);
const uint16_t *eb_smooth4x(const uint16_t *src);
extern const char eb_smooth_shader[];
