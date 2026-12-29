#include "player.h"
#include "hd.h"
#include "game_main.h"
#include "core/state_dump.h"
#include "game/audio.h"
#include "platform/platform.h"
#include <string.h>
#include <time.h>

/* Both hosts own their frame clocks. No second pacing loop in the game. */
bool platform_headless=true;
bool platform_skip_intro;
int platform_max_frames;
uint16_t eb_pixels[EB_HEIGHT][EB_WIDTH];
int16_t eb_pcm[EB_SAMPLES*2];
uint64_t eb_frames;
static uint16_t sampled, down, pressed;
static bool quitting, started;

bool eb_boot(void) {
    if (started || eb_cache()!=EB_OK || !platform_save_init()) return false;
    game_init();
    if (eb_save_failed()) return false;
    audio_init();
    eb_boot_memory(true);
    bool captured=state_dump_save_slots();
    eb_boot_memory(false);
    if (!captured) { audio_shutdown(); return false; }
    started=true;
    return true;
}

bool eb_restart(void) {
    if (!started) return false;
    eb_boot_memory(true);
    bool ok=state_dump_load_slots();
    eb_boot_memory(false);
    if (!ok) return false;
    audio_shutdown();
    audio_init();
    sampled=down=pressed=0;
    memset(eb_pcm,0,sizeof eb_pcm);
    memset(eb_pixels,0,sizeof eb_pixels);
    return true;
}

void eb_tick(uint16_t buttons) {
    sampled=buttons;
    game_logic_entry();
}

void eb_fast_ticks(uint16_t first,uint16_t held) {
    eb_hd_intermediate(true);
    eb_tick(first);
    eb_tick(held);
    eb_hd_intermediate(false);
}

bool eb_snapshot(bool restore, bool automatic) {
    if (!started || (restore && !eb_has_snapshot(automatic))) return false;
    eb_use_snapshot(automatic);
    if (restore) host_request_load();
    else host_request_capture();
    host_root_boundary();
    eb_use_snapshot(false);
    if (host_capture_status()!=HOST_CAPTURE_COMMITTED) return false;
    if (restore) {
        sampled=down=pressed=0;
        memset(eb_pcm,0,sizeof eb_pcm);
    }
    return true;
}

void eb_sound_stop(void) { if (started) audio_shutdown(); }

bool platform_video_init(void) { return true; }
void platform_video_shutdown(void) {}
void platform_video_begin_frame(void) { eb_hd_begin(); }
void platform_video_send_scanline(int y,const pixel_t *src) {
    if ((unsigned)y<EB_HEIGHT) memcpy(eb_pixels[y],src,sizeof eb_pixels[y]);
}
pixel_t *platform_video_get_framebuffer(void) { return &eb_pixels[0][0]; }
void platform_video_end_frame(void) {}
void platform_video_set_vsync(bool on) { (void)on; }

bool platform_input_init(void) { return true; }
void platform_input_shutdown(void) {}
void platform_input_poll(void) {
    pressed=sampled & ~down;
    down=sampled;
}
uint16_t platform_input_get_pad(void) { return down; }
uint16_t platform_input_get_pad_new(void) { return pressed; }
uint16_t platform_input_get_aux(void) { return 0; }
bool platform_input_quit_requested(void) { return quitting; }
void platform_request_quit(void) { quitting=true; }

/* Pump the DSP synchronously every game frame, even if the output is muted.
 * Neither SDL nor Android's mixer ever calls into the engine. */
bool platform_audio_init(void) { return true; }
void platform_audio_shutdown(void) { eb_sound_stop(); }
void platform_audio_lock(void) {}
void platform_audio_unlock(void) {}
void platform_timer_frame_start(void) {
    if (started) {
        audio_generate_samples(eb_pcm,EB_SAMPLES);
        ++eb_frames;
    }
}
bool platform_timer_init(void) { return true; }
void platform_timer_shutdown(void) {}
void platform_timer_frame_end(void) {}
void platform_timer_update_fps(void) {}
void platform_timer_sleep_until(uint64_t time) { (void)time; }
uint64_t platform_timer_ticks(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000000u+t.tv_nsec;
}
uint64_t platform_timer_ticks_per_sec(void) { return 1000000000u; }
uint32_t platform_timer_get_fps_tenths(void) { return 600; }
void platform_debug_dump_ppu(const pixel_t *fb) { (void)fb; }
void platform_debug_dump_vram_image(void) {}
