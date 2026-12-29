#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Postcard builds 64x64 indexed replacements entirely from the imported game.
 * The same brush is used for dynamic tiles such as variable-width dialogue. */
enum { CARD_SIDE=64, CARD_PIXELS=4096, CARD_KEY=68 };
void postcard_draw(const uint8_t *source,unsigned layer,unsigned bpp,uint8_t *out);
void postcard_detail(unsigned family,unsigned bank,unsigned slot,
                     const uint8_t *source,uint8_t *out);
bool postcard_tiles(bool (*emit)(unsigned layer,unsigned family,unsigned bank,
                                 unsigned slot,const uint8_t *planes,void *arg),void *arg);
