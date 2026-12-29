#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "include/pad.h"
#include "storage.h"

enum { EB_WIDTH=EB_VIEWPORT_WIDTH, EB_HEIGHT=EB_VIEWPORT_HEIGHT,
       EB_FPS=60, EB_SAMPLES=534, EB_RATE=EB_SAMPLES*EB_FPS };
/* All entry points run serially on the game thread. One boot per process. */
bool eb_boot(void);
bool eb_restart(void);
void eb_tick(uint16_t buttons);
void eb_fast_ticks(uint16_t first,uint16_t held);
bool eb_snapshot(bool restore, bool automatic);
void eb_sound_stop(void);
extern uint16_t eb_pixels[EB_HEIGHT][EB_WIDTH];
extern int16_t eb_pcm[EB_SAMPLES*2];
extern uint64_t eb_frames;
