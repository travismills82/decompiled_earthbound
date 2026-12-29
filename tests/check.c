#include "player.h"
#include "hd.h"
#include "platform/platform.h"
#include "sha-256.h"
#include "core/log.h"
#include "core/memory.h"
#include "core/mode_stack.h"
#include "core/state_dump.h"
#include "game/audio.h"
#include "game/game_state.h"
#include "game/map_loader.h"
#include "game/overworld.h"
#include "data/assets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>

static uint64_t audible;
static uint8_t stereo[SIZE_OF_SHA_256_HASH];
static struct Sha_256 samples;
static unsigned peak;
static unsigned hd_checks,hd_matches;

/* An identity pack replaces every captured tile with its exact nearest
 * enlargement. Compare the two render paths on the same live PPU state
 * without advancing the engine or altering the replay's recorded frame. */
static bool check_identity(void) {
    static uint16_t saved[EB_HEIGHT][EB_WIDTH];
    memcpy(saved,eb_pixels,sizeof saved);
    platform_render_frame(NULL);
    static uint16_t native[EB_HEIGHT][EB_WIDTH];
    memcpy(native,eb_pixels,sizeof native);
    if (!eb_hd_select(EB_CUSTOM)) return false;
    platform_render_frame(NULL);
    unsigned s=eb_hd_scale;
    hd_checks++;
    hd_matches+=eb_hd_hits;
    eb_hd_select(EB_ORIGINAL);
    memcpy(eb_pixels,saved,sizeof saved);
    for (unsigned y=0;y<EB_HEIGHT*s;y++) for (unsigned x=0;x<EB_WIDTH*s;x++) {
        uint16_t expected=native[y/s][x/s], actual=eb_hd_pixels[y*EB_WIDTH*s+x];
        if (actual!=expected) {
            fprintf(stderr,"Identity pack mismatch at frame %" PRIu64 " (%u,%u) got %04x expected %04x\n",
                eb_frames,x,y,actual,expected);
            return false;
        }
    }
    return true;
}

/* The extra scene probes link into eb-check only. Starting from a fresh game
 * snapshot lets us test later assets without modifying a player's save file. */
static bool overworld(void) {
    return g_mode_stack.depth==1 && g_mode_stack.mode[0]==GAME_MODE_OVERWORLD &&
           !ow.battle_mode && !ow.battle_swirl_countdown && !ow.pending_interactions;
}

static bool visit(unsigned index) {
    enum { stride=31, table=ASSET_DATA_PSI_TELEPORT_DEST_TABLE_BIN };
    if (!overworld() || !index || index>=ASSET_SIZE(table)/stride) return false;
    const uint8_t *destination=ASSET_DATA(table)+stride*index;
    if (!destination[0]) return false;
    uint16_t x=8*(destination[27]+256*destination[28]);
    uint16_t y=8*(destination[29]+256*destination[30]);
    ml.current_map_music_track=UINT16_MAX;
    ow.loaded_map_palette=ow.loaded_map_tile_combo=-1;
    initialize_map(x,y,4);
    ow.player_has_moved_since_map_load=0;
    flush_entity_creation_queue();
    enable_all_entities();
    ow.stairs_direction=UINT16_MAX;
    spawn_buzz_buzz();
    return true;
}

static void tick(uint16_t mask) {
    eb_tick(mask);
    bool active=false;
    for (int s=0;s<EB_SAMPLES*2;s++) {
        unsigned v=(unsigned)abs(eb_pcm[s]);
        if (v>peak) peak=v;
        active|=v>0;
    }
    sha_256_write(&samples,eb_pcm,sizeof eb_pcm);
    audible+=active;
}

static void status(void) {
    char hash[65];
    eb_hash(eb_pixels,sizeof eb_pixels,hash);
    printf("frame=%"PRIu64" timer=%u track=%u audible=%"PRIu64" peak=%u modes=",
        eb_frames,core.play_timer,(unsigned)get_current_music(),audible,peak);
    for (int i=0;i<g_mode_stack.depth;i++) printf("%s%d",i?".":"",g_mode_stack.mode[i]);
    printf(" pixels=%s\n",hash);
    sha_256_close(&samples);
    printf("pcm=");
    for (size_t i=0;i<sizeof stereo;i++) printf("%02x",stereo[i]);
    putchar('\n');
    sha_256_init(&samples,stereo);
    fflush(stdout);
}

static bool shot(const char *path,bool hd) {
    FILE *out=fopen(path,"wb");
    if (!out) return false;
    int s=hd?(int)eb_hd_scale:1;
    fprintf(out,"P6\n%d %d\n255\n",EB_WIDTH*s,EB_HEIGHT*s);
    for (int y=0;y<EB_HEIGHT*s;y++) for (int x=0;x<EB_WIDTH*s;x++) {
        int p=hd?eb_hd_pixels[y*EB_WIDTH*s+x]:eb_pixels[y][x];
        fputc((p>>11)*255/31,out);
        fputc(((p>>5)&63)*255/63,out);
        fputc((p&31)*255/31,out);
    }
    return fclose(out)==0;
}

int main(int argc,char **argv) {
    bool capture=argc==5 && !strcmp(argv[3],"--dump-tiles");
    bool identity=argc==5 && !strcmp(argv[3],"--verify-identity");
    bool preview=argc==5 && !strcmp(argv[3],"--preview");
    if ((argc!=3 && !capture && !identity && !preview) || !eb_set_folder(argv[1])) {
        fprintf(stderr,"Usage: eb-check DATA_DIR CARTRIDGE_OR_DASH [--dump-tiles NEW_FILE | --verify-identity PACK | --preview PACK] < script\n");
        return 2;
    }
    EbResult result=strcmp(argv[2],"-") ? eb_import_path(argv[2]) : eb_cache();
    if (result!=EB_OK) { fprintf(stderr,"%s\n",eb_message(result)); return 3; }
    if (!eb_boot()) return 4;
    if (capture && !eb_hd_capture(argv[4])) return 14;
    if ((identity || preview) && eb_hd_load(argv[4],false)!=HD_OK) return 15;
    sha_256_init(&samples,stereo);
    char line[4096];
    while (fgets(line,sizeof line,stdin)) {
        line[strcspn(line,"\r\n")]=0;
        if (!line[0] || line[0]=='#') continue;
        unsigned frames, mask;
        if (sscanf(line,"%u %x",&frames,&mask)==2) {
            for (unsigned i=0;i<frames;i++) tick((uint16_t)mask);
        } else if (sscanf(line,"town %u",&mask)==1) {
            if (!visit(mask)) return 12;
        } else if (!strcmp(line,"cast") || !strcmp(line,"credits")) {
            if (!overworld()) return 13;
            memset(&g_mode_push_init,0,sizeof g_mode_push_init);
            g_mode_push_init.ending.phase=!strcmp(line,"cast")?EN_CAST_SETUP:EN_CR_SETUP;
            mode_push(GAME_MODE_ENDING,&g_mode_push_init);
        } else if (!strcmp(line,"finish-scene")) {
            if (g_mode_stack.depth<2 || g_mode_stack.mode[1]!=GAME_MODE_ENDING) return 14;
            for (unsigned i=0;i<40000 && g_mode_stack.depth>1;i++) tick(0);
            if (g_mode_stack.depth!=1) return 15;
        } else if (!strcmp(line,"where")) {
            printf("location=(%u,%u) direction=%u\n",game_state.leader_x_coord,
                   game_state.leader_y_coord,game_state.leader_direction);
        } else if (!strcmp(line,"status")) {
            if (identity && !check_identity()) return 16;
            status();
        } else if (!strncmp(line,"shot ",5)) {
            if (preview) {
                if (!eb_hd_select(EB_CUSTOM)) return 16;
                platform_render_frame(NULL);
                printf("HD %s scale=%u matches=%u\n",line+5,eb_hd_scale,eb_hd_hits);
            }
            if (!shot(line+5,preview)) return 5;
            if (preview) {
                eb_hd_select(EB_ORIGINAL);
                platform_render_frame(NULL);
            }
        } else if (!strcmp(line,"quick") || !strcmp(line,"load") ||
                   !strcmp(line,"suspend") || !strcmp(line,"resume")) {
            if (!eb_snapshot(line[0]=='l'||line[0]=='r',line[0]=='s'||line[0]=='r')) return 6;
        } else if (!strcmp(line,"reset")) {
            if (!eb_restart()) return 11;
        } else if (!strcmp(line,"selftest")) {
            if (!state_dump_roundtrip_test() || !state_dump_perturb_test() ||
                !state_dump_crashsafe_test() || !state_dump_asset_pointer_test() ||
                !state_dump_reject_test()) return 7;
            puts("Snapshot round trip, perturbation, power loss, pointers and rejection PASS");
        } else if (!strcmp(line,"battery")) {
            uint8_t test[EB_SRAM_SIZE];
            if (!eb_copy_sram(test)) return 8;
            puts("All six SRAM copies have valid signatures and checksums");
        } else if (!strcmp(line,"end")) break;
        else { fprintf(stderr,"Unknown test command %s\n",line); return 9; }
        if (eb_save_failed()) return 10;
    }
    status();
    if (capture) {
        unsigned count;
        bool full;
        if (!eb_hd_finish(&count,&full)) return 17;
        printf("Captured %u tiles%s\n",count,full?" (limit reached)":"");
    }
    if (identity) {
        if (!hd_matches) return 18;
        printf("PASS %uX identity at %u checkpoints, %u matched tile runs\n",eb_hd_scale,hd_checks,hd_matches);
    }
    eb_hd_close();
    eb_sound_stop();
    return 0;
}
