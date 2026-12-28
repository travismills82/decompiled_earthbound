#include "player.h"
#include "overlay.h"
#include "smooth_gl.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include "platform/platform.h"
#include <spawn.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    SDL_Texture *scaled;
    unsigned scaleFactor;
    bool graphicsMenu;
    const char *dataDir,*packPath,*lastRenderer;
    SDL_GameController *pad;
    SDL_AudioDeviceID audio;
    bool done,paused,wide,fullscreen,muted,fast,tab,ignorePad,unfocused;
    uint16_t held,pressed,padHeld,padPressed;
    bool padFast,startup,stats,positions;
    int selection;
    const char *status;
    Uint64 expires;
    float scale;
    int mx,my;
} Player;
static Player game;
static void connect_pad(bool pause_on_loss);

static bool own_button(const SDL_ControllerButtonEvent *event) {
    return game.pad && event->which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(game.pad));
}

static void usage(void) {
    puts("EarthBound US · Native Linux player\n"
         "  EarthBound [--rom FILE] [--data-dir DIR] [--import-only]\n"
         "             [--fullscreen] [--wide | --classic] [--mute] [--resume | --title] [--stats]\n"
         "             [--snes-layout] [--import-save FILE] [--export-save NEW_FILE]\n"
         "             [--textures original|4x|PACK.ebhd] [--dump-tiles NEW_FILE.ebtiles]\n"
         "  F2 cycles Original, Smooth 4X and an installed HD pack. F3 reloads the pack.\n"
         "  Drop an .ebhd onto a running game to import it. Captures finish on normal exit.\n"
         "  --import-save replaces all three slots after verification and backs up existing SRAM.\n"
         "  --export-save creates a new .srm without overwriting anything.\n"
         "  Arrows to move, X to confirm, Z to cancel, Enter to start, Esc to pause.\n"
         "  Xbox A confirms, B cancels, Menu starts, View selects, right stick click pauses.\n"
         "  Hold RT for 3x speed. F4 swaps between Xbox labels and SNES button positions.");
}

static char *pick_file(bool textures) {
    /* Pass literal arguments, never a shell command. Read the selected path
     * as a single line, preserving spaces and non-ASCII characters. */
    char *zenity[]={"zenity","--file-selection","--title=Choose your US EarthBound cartridge",
        "--file-filter=SNES cartridges | *.smc *.sfc *.SMC *.SFC","--file-filter=All files | *",NULL};
    char *kdialog[]={"kdialog","--getopenfilename",".","*.smc *.sfc *.SMC *.SFC|SNES cartridges",
        "--title","Choose your US EarthBound cartridge",NULL};
    if (textures) {
        zenity[2]="--title=Choose an EarthBound HD texture pack";
        zenity[3]="--file-filter=EarthBound HD | *.ebhd *.EBHD";
        kdialog[3]="*.ebhd *.EBHD|EarthBound HD";
        kdialog[5]="Choose an EarthBound HD texture pack";
    }
    for (int n=0;n<2;n++) {
        char **args=n?kdialog:zenity;
        int output[2];
        if (pipe(output)<0) return NULL;
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_adddup2(&actions,output[1],STDOUT_FILENO);
        posix_spawn_file_actions_addclose(&actions,output[0]);
        posix_spawn_file_actions_addclose(&actions,output[1]);
        pid_t pid;
        int err=posix_spawnp(&pid,args[0],&actions,NULL,args,environ);
        posix_spawn_file_actions_destroy(&actions);
        close(output[1]);
        if (err) { close(output[0]); continue; }
        FILE *stream=fdopen(output[0],"r");
        char path[PATH_MAX+1]={0};
        if (stream) {
            if (!fgets(path,sizeof path,stream)) path[0]=0;
            fclose(stream);
        } else close(output[0]);
        int code=1;
        while (waitpid(pid,&code,0)<0 && errno==EINTR) {}
        path[strcspn(path,"\n")]=0;
        if (code || !path[0]) return strdup("");
        return strdup(path);
    }
    return NULL;
}
static char *browse(void) { return pick_file(false); }

static EbResult local_image(void) {
    EbResult r=eb_cache();
    if (r==EB_OK) return r;
    char *base=SDL_GetBasePath();
    const char *options[]={"EarthBound.smc","EarthBound.sfc","earthbound.smc","earthbound.sfc"};
    for (int b=0;b<=1;b++) for (int i=0;i<4;i++) {
        char path[PATH_MAX];
        if (snprintf(path,sizeof path,"%s%s",b && base ? base:"",options[i])>=(int)sizeof path) continue;
        if (access(path,R_OK)) continue;
        r=eb_import_path(path);
        if (r==EB_OK) goto done;
    }
done:
    SDL_free(base);
    return r;
}

static void notify(const char *s) {
    game.status=s;
    game.expires=SDL_GetTicks64()+2300;
}

static void overlay_begin(void) {
    SDL_Renderer *r=game.renderer;
    int w,h;
    SDL_GetRendererOutputSize(r,&w,&h);
    game.scale=fminf(w/352.f,h/224.f);
    game.mx=(int)((w-352*game.scale)/2);
    game.my=(int)((h-224*game.scale)/2);
    SDL_Rect v={game.mx,game.my,w-game.mx*2,h-game.my*2};
    SDL_RenderSetViewport(r,&v);
    SDL_RenderSetScale(r,game.scale,game.scale);
}

static void overlay_end(void) {
    SDL_RenderSetScale(game.renderer,1,1);
    SDL_RenderSetViewport(game.renderer,NULL);
}

static void coords(int *x,int *y) {
    int w,h,dw,dh;
    SDL_GetWindowSize(game.window,&w,&h);
    SDL_GetRendererOutputSize(game.renderer,&dw,&dh);
    *x=(int)((*x*(float)dw/w-game.mx)/game.scale);
    *y=(int)((*y*(float)dh/h-game.my)/game.scale);
}

static bool setup_video(void) {
    const char *name=SDL_GetHint(SDL_HINT_RENDER_DRIVER);
    bool software=name && !strcmp(name,"software");
    if (software) SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION,"0");
    if (SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER|SDL_INIT_TIMER)<0) return false;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"nearest");
    game.window=SDL_CreateWindow("EarthBound",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
        1056,672,SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI);
    if (!game.window) return false;
    SDL_SetWindowMinimumSize(game.window,352,224);
    window_icon(game.window);
    if (!software) game.renderer=SDL_CreateRenderer(game.window,-1,SDL_RENDERER_ACCELERATED);
    if (!game.renderer) game.renderer=SDL_CreateRenderer(game.window,-1,SDL_RENDERER_SOFTWARE);
    if (!game.renderer) return false;
    if (game.stats) {
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(game.renderer,&info)==0)
            fprintf(stderr,"Renderer: %s (%s)\n",info.name,SDL_GetCurrentVideoDriver());
    }
    SDL_SetRenderDrawBlendMode(game.renderer,SDL_BLENDMODE_BLEND);
    game.texture=SDL_CreateTexture(game.renderer,SDL_PIXELFORMAT_RGB565,
        SDL_TEXTUREACCESS_STREAMING,EB_WIDTH,EB_HEIGHT);
    if (!game.texture) return false;
    SDL_SetTextureScaleMode(game.texture,SDL_ScaleModeNearest);
    return true;
}

static bool import_screen(EbResult reason, char *(*picker)(void)) {
    SDL_Renderer *r=game.renderer;
    connect_pad(false);
    const char *msg=reason==EB_NO_CACHE?"OR DROP YOUR US .SMC OR .SFC HERE":
        reason==EB_BAD_CACHE?"CACHE DAMAGED. PLEASE IMPORT AGAIN":"CHOOSE AN UNMODIFIED US IMAGE";
    for (;;) {
        ink(r,NIGHT,255); SDL_RenderClear(r);
        overlay_begin();
        intro(r,msg);
        overlay_end();
        SDL_RenderPresent(r);
        SDL_Event ev;
        if (!SDL_WaitEventTimeout(&ev,90)) continue;
        if (ev.type==SDL_QUIT) return false;
        bool pick=false;
        if (ev.type==SDL_CONTROLLERDEVICEADDED || ev.type==SDL_CONTROLLERDEVICEREMOVED)
            connect_pad(false);
        if (ev.type==SDL_CONTROLLERBUTTONDOWN && own_button(&ev.cbutton)) {
            if (ev.cbutton.button==SDL_CONTROLLER_BUTTON_B) return false;
            pick=ev.cbutton.button==SDL_CONTROLLER_BUTTON_A ||
                 ev.cbutton.button==SDL_CONTROLLER_BUTTON_START;
        }
        if (ev.type==SDL_KEYDOWN && !ev.key.repeat) {
            if (ev.key.keysym.sym==SDLK_ESCAPE) return false;
            pick=ev.key.keysym.sym==SDLK_RETURN || ev.key.keysym.sym==SDLK_SPACE;
        }
        if (ev.type==SDL_MOUSEBUTTONUP && ev.button.button==SDL_BUTTON_LEFT) {
            int x=ev.button.x, y=ev.button.y;
            coords(&x,&y);
            pick=(x>=100 && x<=252 && y>=144 && y<=170);
        }
        if (!pick && ev.type!=SDL_DROPFILE) continue;
        char *file=pick?picker():ev.drop.file;
        if (!file) { msg="DROP YOUR FILE HERE OR USE --ROM";continue; }
        bool selected=file[0]!=0;
        if (selected) reason=eb_import_path(file);
        if (pick) free(file);else SDL_free(file);
        if (selected && reason==EB_OK) return true;
        if (selected) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING,"Cannot import",eb_message(reason),game.window);
            msg="TRY A DIFFERENT US CARTRIDGE IMAGE";
        }
    }
}

static void setup_sound(void) {
    SDL_AudioSpec spec={0};
    spec.freq=EB_RATE;
    spec.format=AUDIO_S16SYS;
    spec.channels=2;
    spec.samples=512;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)==0)
        game.audio=SDL_OpenAudioDevice(NULL,0,&spec,NULL,0);
    if (!game.audio) {
        fprintf(stderr,"Audio unavailable: %s\n",SDL_GetError());
        notify("NO AUDIO OUTPUT");
    } else SDL_PauseAudioDevice(game.audio,0);
}

static void silence(void) {
    if (game.audio) SDL_ClearQueuedAudio(game.audio);
}

static void pause_play(bool paused) {
    if (game.startup && !paused) { game.done=true;return; }
    game.selection=0;
    game.graphicsMenu=false;
    game.paused=paused;
    game.held=game.pressed=game.padHeld=game.padPressed=0;
    game.ignorePad=true;
    game.fast=game.tab=game.padFast=false;
    SDL_ShowCursor(paused?SDL_ENABLE:SDL_DISABLE);
    silence();
}

static void toggle_pause(void) {
    if (!game.startup) pause_play(!game.paused);
}

static void fullscreen(bool enabled) {
    if (SDL_SetWindowFullscreen(game.window,enabled?SDL_WINDOW_FULLSCREEN_DESKTOP:0)==0)
        game.fullscreen=enabled;
    else notify("CANNOT CHANGE DISPLAY MODE");
}

static void snapshot(bool load) {
    silence();
    if (eb_snapshot(load,false)) {
        if (game.paused) pause_play(false);
        notify(load?"QUICK SAVE LOADED":"QUICK SAVE CREATED");
    } else notify(load?"NO VALID QUICK SAVE":"QUICK SAVE FAILED");
}

static void toggle_mute(void) {
    game.muted=!game.muted;
    silence();
    notify(game.muted?"SOUND OFF":"SOUND ON");
}

static void layout(void) {
    game.positions=!game.positions;
    game.padHeld=game.padPressed=0;
    game.ignorePad=true;
    notify(game.positions?"SNES POSITIONS":"XBOX LABELS");
}

enum { RESUME,SAVE,LOAD,DISPLAY,GRAPHICS,SCREEN,MUTE,PAD_LAYOUT,EXIT_GAME,MENU_COUNT };
enum { ART_ORIGINAL,ART_SMOOTH,ART_PACK,ART_IMPORT,ART_RELOAD,ART_BACK,ART_COUNT };
enum { MENU_TOP=35,MENU_GAP=17,MENU_HEIGHT=15,ART_TOP=58,ART_GAP=21,ART_HEIGHT=18 };

static const char *art_name(void) {
    if (eb_graphics==EB_SMOOTH) return "SMOOTH 4X";
    if (eb_graphics==EB_CUSTOM)
        return eb_hd_scale==8 ? "PACK 8X":eb_hd_scale==4 ? "PACK 4X":"PACK 2X";
    return "ORIGINAL";
}

static const char *pack_error(HdResult status) {
    switch (status) {
        case HD_MISSING: return "NO TEXTURE PACK FOUND";
        case HD_NO_MEMORY: return "NOT ENOUGH MEMORY FOR PACK";
        case HD_IO: return "CANNOT OPEN OR INSTALL PACK";
        default: return "INVALID EARTHBOUND TEXTURE PACK";
    }
}

static HdResult load_pack(void) {
    if (game.packPath) return eb_hd_load(game.packPath,false);
    if (!game.dataDir) return HD_MISSING;
    char path[PATH_MAX];
    if (snprintf(path,sizeof path,"%s/" EB_PACK,game.dataDir)>=(int)sizeof path) return HD_IO;
    HdResult r=eb_hd_load(path,false);
    if (r==HD_MISSING) {
        char *base=SDL_GetBasePath();
        if (base && snprintf(path,sizeof path,"%s" EB_PACK,base)<(int)sizeof path)
            r=eb_hd_load(path,false);
        SDL_free(base);
    }
    return r;
}

static void choose_art(EbGraphics mode) {
    if (!eb_hd_select(mode)) { notify("IMPORT A PACK FIRST");return; }
    if (!game.startup && eb_frames) platform_render_frame(NULL);
    notify(art_name());
    if (game.dataDir && !game.packPath && !eb_store_graphics(mode))
        notify("CANNOT SAVE GRAPHICS SETTING");
}

static void apply_pack(const char *path) {
    HdResult result=path ? eb_hd_load(path,true):load_pack();
    if (result!=HD_OK) {
        fprintf(stderr,"%s\n",pack_error(result));
        notify(pack_error(result));
        return;
    }
    if (path) game.packPath=NULL;
    choose_art(EB_CUSTOM);
    fprintf(stderr,"Texture pack loaded: %uX, %u tiles\n",eb_hd_scale,eb_hd_count);
    if (game.graphicsMenu) game.selection=ART_PACK;
}

static void cycle_art(void) {
    if (eb_graphics==EB_ORIGINAL) choose_art(EB_SMOOTH);
    else if (eb_graphics==EB_SMOOTH && eb_hd_count) choose_art(EB_CUSTOM);
    else choose_art(EB_ORIGINAL);
}

static void leave_art(void) {
    game.graphicsMenu=false;
    game.selection=GRAPHICS;
}

static void go_back(void) {
    if (game.graphicsMenu) leave_art();
    else pause_play(!game.paused);
}

static void select_art(void) {
    switch (game.selection) {
        case ART_ORIGINAL: choose_art(EB_ORIGINAL);break;
        case ART_SMOOTH: choose_art(EB_SMOOTH);break;
        case ART_PACK: choose_art(EB_CUSTOM);break;
        case ART_IMPORT: {
            char *path=pick_file(true);
            if (!path) notify("DROP AN .EBHD ONTO THE GAME");
            else if (*path) apply_pack(path);
            free(path);
            break;
        }
        case ART_RELOAD: apply_pack(NULL);break;
        case ART_BACK: leave_art();break;
    }
}

static void select_item(void) {
    if (game.graphicsMenu) { select_art();return; }
    if (game.startup) {
        if (game.selection==2) { game.done=true; return; }
        if (game.selection==0 && !eb_snapshot(true,true)) {
            notify("SUSPEND SAVE UNAVAILABLE");
            game.selection=1;
            return;
        }
        game.startup=false;
        pause_play(false);
        return;
    }
    switch (game.selection) {
        case RESUME: pause_play(false);break;
        case SAVE: snapshot(false);break;
        case LOAD: snapshot(true);break;
        case DISPLAY: game.wide=!game.wide;break;
        case GRAPHICS: game.graphicsMenu=true;game.selection=(int)eb_graphics;break;
        case SCREEN: fullscreen(!game.fullscreen);break;
        case MUTE: toggle_mute();break;
        case PAD_LAYOUT: layout();break;
        case EXIT_GAME: game.done=true;break;
    }
}

static void draw_menu(void) {
    SDL_Renderer *r=game.renderer;
    box(r,77,11,198,202,0x030617);
    box(r,77,9,198,202,0x394362);
    box(r,78,10,196,200,NIGHT);
    centered(r,176,16,"PAUSED",2,GOLD);
    const char *titles[MENU_COUNT]={
        "RESUME","QUICK SAVE","QUICK LOAD","VIEW","GRAPHICS","FULLSCREEN","SOUND","GAMEPAD","QUIT"
    };
    const char *notes[MENU_COUNT]={
        "ESC","F5","F8",game.wide?"16:9":"4:3",art_name(),game.fullscreen?"ON":"OFF",game.muted?"OFF":"ON",game.positions?"SNES":"XBOX",""
    };
    for (int i=0;i<MENU_COUNT;i++) {
        int y=MENU_TOP+i*MENU_GAP;
        bool current=i==game.selection;
        box(r,89,y,174,MENU_HEIGHT,current?MINT:PLUM);
        label(r,104,y+5,titles[i],1,current?NIGHT:WHITE);
        if (current) label(r,94,y+5,">",1,NIGHT);
        label(r,255-(int)strlen(notes[i])*6,y+5,notes[i],1,current?NIGHT:LILAC);
    }
    centered(r,176,191,game.pad?"A CONFIRM    B BACK":"X CONFIRM    Z BACK",1,LILAC);
}

static void draw_startup(void) {
    SDL_Renderer *r=game.renderer;
    starfield(r,352,224);
    emblem(r,176,44,2);
    centered(r,176,88,"EARTHBOUND",3,GOLD);
    const char *names[]={"CONTINUE","START FROM TITLE","QUIT"};
    for (int i=0;i<3;++i) {
        int y=124+26*i;
        bool selected=i==game.selection;
        box(r,89,y,174,21,selected?MINT:PLUM);
        centered(r,176,y+7,names[i],1,selected?NIGHT:WHITE);
        if (selected) label(r,99,y+7,">",1,NIGHT);
    }
}

static void draw_art(void) {
    SDL_Renderer *r=game.renderer;
    box(r,65,12,222,197,0x394362);
    box(r,66,13,220,195,NIGHT);
    centered(r,176,23,"GRAPHICS",2,GOLD);
    char summary[48]="IMPORT AN .EBHD TO USE A PACK";
    if (eb_hd_count) snprintf(summary,sizeof summary,"%uX HD PACK   %u TILES",eb_hd_scale,eb_hd_count);
    centered(r,176,43,summary,1,LILAC);
    const char *names[]={"ORIGINAL","SMOOTH 4X","CUSTOM PACK","IMPORT PACK","RELOAD PACK","BACK"};
    for (int i=0;i<ART_COUNT;i++) {
        int y=ART_TOP+i*ART_GAP;
        bool current=i==game.selection;
        box(r,82,y,188,ART_HEIGHT,current?MINT:PLUM);
        label(r,98,y+6,names[i],1,current?NIGHT:i==ART_PACK && !eb_hd_count ? LILAC:WHITE);
        if (current) label(r,87,y+6,">",1,NIGHT);
        if (i==(int)eb_graphics) label(r,224,y+6,"ACTIVE",1,current?NIGHT:GOLD);
        if (i==ART_RELOAD) label(r,248,y+6,"F3",1,current?NIGHT:LILAC);
    }
    centered(r,176,190,"F2 SWITCHES GRAPHICS",1,LILAC);
}

static bool scaled_copy(unsigned s, const uint16_t *pixels,SDL_Rect src,SDL_Rect dst) {
    if (!game.scaled || game.scaleFactor!=s) {
        SDL_DestroyTexture(game.scaled);
        game.scaled=SDL_CreateTexture(game.renderer,SDL_PIXELFORMAT_RGB565,
            SDL_TEXTUREACCESS_STREAMING,EB_WIDTH*s,EB_HEIGHT*s);
        if (!game.scaled) return false;
        game.scaleFactor=s;
        SDL_SetTextureScaleMode(game.scaled,SDL_ScaleModeNearest);
    }
    src.x*=s;src.w*=s;src.h*=s;
    return SDL_UpdateTexture(game.scaled,NULL,pixels,EB_WIDTH*s*sizeof(uint16_t))==0 &&
           SDL_RenderCopy(game.renderer,game.scaled,&src,&dst)==0;
}

static void draw_game(SDL_Rect src,SDL_Rect dst,int height) {
    const char *path="Original";
    bool ok=false;
    if (eb_graphics==EB_CUSTOM) {
        ok=scaled_copy(eb_hd_scale,eb_hd_pixels,src,dst);
        path=art_name();
    } else {
        SDL_UpdateTexture(game.texture,NULL,eb_pixels,sizeof eb_pixels[0]);
        if (eb_graphics==EB_SMOOTH) {
            ok=draw_filter(game.renderer,game.texture,src,dst,height);
            path="Smooth 4X (OpenGL shader)";
            if (!ok) {
                path="Smooth 4X (software)";
                ok=scaled_copy(4,eb_smooth4x(&eb_pixels[0][0]),src,dst);
            }
        } else ok=SDL_RenderCopy(game.renderer,game.texture,&src,&dst)==0;
    }
    if (!ok && eb_graphics!=EB_ORIGINAL) {
        fprintf(stderr,"HD display failed: %s\n",SDL_GetError());
        eb_hd_select(EB_ORIGINAL);
        platform_render_frame(NULL);
        SDL_UpdateTexture(game.texture,NULL,eb_pixels,sizeof eb_pixels[0]);
        SDL_RenderCopy(game.renderer,game.texture,&src,&dst);
        notify("HD UNAVAILABLE. USING ORIGINAL");
        path="Original fallback";
    }
    if (game.stats && path!=game.lastRenderer) {
        fprintf(stderr,"Graphics: %s\n",path);
        game.lastRenderer=path;
    }
}

static void draw(void) {
    SDL_Renderer *r=game.renderer;
    int w,h;
    SDL_GetRendererOutputSize(r,&w,&h);
    if (!w || !h) return;
    int xpad=game.wide ? 0 : (EB_WIDTH-256)/2;
    SDL_Rect src={xpad,0,EB_WIDTH-2*xpad,EB_HEIGHT};
    int a=game.wide?16:4, b=game.wide?9:3;
    int rw=w, rh=w*b/a;
    if (rh>h) { rh=h; rw=h*a/b; }
    SDL_Rect dst={(w-rw)/2,(h-rh)/2,rw,rh};
    ink(r,0x050713,255); SDL_RenderClear(r);
    if (!game.startup) draw_game(src,dst,h);
    if (game.paused) {
        ink(r,NIGHT,145); SDL_RenderFillRect(r,NULL);
    }
    overlay_begin();
    if (game.startup) draw_startup();
    else if (game.graphicsMenu) draw_art();
    else if (game.paused) draw_menu();
    if (game.status && SDL_GetTicks64()<game.expires) {
        int width=(int)strlen(game.status)*6+16;
        box(r,176-width/2,201,width,18,NIGHT);
        centered(r,176,207,game.status,1,MINT);
    }
    if (game.fast) {
        box(r,317,6,27,16,NIGHT);
        label(r,325,11,"3X",1,GOLD);
    }
    overlay_end();
    SDL_RenderPresent(r);
}

static unsigned key_bit(SDL_Keycode key) {
    switch (key) {
        case SDLK_UP: return PAD_UP;
        case SDLK_DOWN: return PAD_DOWN;
        case SDLK_LEFT: return PAD_LEFT;
        case SDLK_RIGHT: return PAD_RIGHT;
        case SDLK_x: case SDLK_SPACE:return PAD_A;
        case SDLK_z:return PAD_B;
        case SDLK_s:return PAD_X;
        case SDLK_a:return PAD_Y;
        case SDLK_q:return PAD_L;
        case SDLK_w:return PAD_R;
        case SDLK_RETURN: case SDLK_KP_ENTER:return PAD_START;
        case SDLK_RSHIFT: case SDLK_LSHIFT:return PAD_SELECT;
    }
    return 0;
}

static void change_selection(int delta) {
    int count=game.startup?3:game.graphicsMenu?ART_COUNT:MENU_COUNT;
    game.selection=(game.selection+count+delta)%count;
}

static void keyboard(SDL_KeyboardEvent ev) {
    SDL_Keycode k=ev.keysym.sym;
    unsigned bit=key_bit(k);
    if (ev.type==SDL_KEYUP) {
        game.held&=~bit;
        if (k==SDLK_TAB) game.tab=false;
        return;
    }
    if (ev.repeat) return;
    if (k==SDLK_ESCAPE) go_back();
    else if (!game.startup && k==SDLK_F2) cycle_art();
    else if (!game.startup && k==SDLK_F3) apply_pack(NULL);
    else if (k==SDLK_p) toggle_pause();
    else if (k==SDLK_F11 || (k==SDLK_RETURN && (ev.keysym.mod&KMOD_ALT))) fullscreen(!game.fullscreen);
    else if (!game.startup && (k==SDLK_F5 || k==SDLK_F6)) snapshot(false);
    else if (!game.startup && (k==SDLK_F7 || k==SDLK_F8)) snapshot(true);
    else if (k==SDLK_m) toggle_mute();
    else if (k==SDLK_F4) layout();
    else if (k==SDLK_F9) {game.wide=!game.wide;notify(game.wide?"WIDE 16:9":"CLASSIC 4:3");}
    else if (game.paused) {
        if (bit==PAD_B) go_back();
        else if (bit==PAD_UP || bit==PAD_DOWN) change_selection(bit==PAD_UP?-1:1);
        else if (bit==PAD_A || bit==PAD_START || ((bit==PAD_LEFT || bit==PAD_RIGHT) &&
            !game.graphicsMenu && game.selection>=DISPLAY && game.selection<=PAD_LAYOUT)) select_item();
    } else if (k==SDLK_TAB) { game.tab=true;silence(); }
    else { game.held|=bit; game.pressed|=bit; }
}

static void connect_pad(bool pause_on_loss) {
    if (game.pad && SDL_GameControllerGetAttached(game.pad)) return;
    if (game.pad) {
        SDL_GameControllerClose(game.pad);
        if (pause_on_loss && !game.paused) pause_play(true);
        notify("CONTROLLER DISCONNECTED");
    }
    game.pad=NULL;
    game.padHeld=game.padPressed=0;
    game.padFast=false;
    for (int i=0;i<SDL_NumJoysticks();i++) {
        if (SDL_IsGameController(i) && (game.pad=SDL_GameControllerOpen(i))) {
            fprintf(stderr,"Controller: %s\n",SDL_GameControllerName(game.pad));
            notify(SDL_GameControllerGetVendor(game.pad)==0x045e?
                "XBOX CONTROLLER CONNECTED":"CONTROLLER CONNECTED");
            break;
        }
    }
}

static uint16_t controller_bit(int button) {
    static const uint16_t bits[SDL_CONTROLLER_BUTTON_MAX]={
        [SDL_CONTROLLER_BUTTON_A]=PAD_A, [SDL_CONTROLLER_BUTTON_B]=PAD_B,
        [SDL_CONTROLLER_BUTTON_X]=PAD_X, [SDL_CONTROLLER_BUTTON_Y]=PAD_Y,
        [SDL_CONTROLLER_BUTTON_START]=PAD_START, [SDL_CONTROLLER_BUTTON_BACK]=PAD_SELECT,
        [SDL_CONTROLLER_BUTTON_LEFTSHOULDER]=PAD_L, [SDL_CONTROLLER_BUTTON_RIGHTSHOULDER]=PAD_R,
        [SDL_CONTROLLER_BUTTON_DPAD_UP]=PAD_UP, [SDL_CONTROLLER_BUTTON_DPAD_DOWN]=PAD_DOWN,
        [SDL_CONTROLLER_BUTTON_DPAD_LEFT]=PAD_LEFT, [SDL_CONTROLLER_BUTTON_DPAD_RIGHT]=PAD_RIGHT
    };
    if ((unsigned)button>=SDL_CONTROLLER_BUTTON_MAX) return 0;
    unsigned bit=bits[button];
    if (game.positions && !game.paused) {
        if (bit==PAD_B) return PAD_A;
        if (bit==PAD_A) return PAD_B;
        if (bit==PAD_X) return PAD_Y;
        if (bit==PAD_Y) return PAD_X;
    }
    return bit;
}

static uint16_t direction(int value,int negative,int positive) {
    if (value< -((game.padHeld&negative)?9800:15700)) return negative;
    if (value> ((game.padHeld&positive)?9800:15700)) return positive;
    return 0;
}

static void controller(void) {
    SDL_GameController *pad=game.pad;
    if (!pad || game.unfocused) return;
    uint16_t current=game.padPressed;
    game.padPressed=0;
    for (int i=0;i<SDL_CONTROLLER_BUTTON_MAX;i++)
        if (SDL_GameControllerGetButton(pad,i)) current|=controller_bit(i);
    if (!(current&PAD_DPAD)) {
        current|=direction(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX),PAD_LEFT,PAD_RIGHT);
        current|=direction(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY),PAD_UP,PAD_DOWN);
    }
    if (SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>
        ((game.padHeld&PAD_L)?10480:18000)) current|=PAD_L;
    bool turbo=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>(game.padFast?10480:18000);
    if (game.ignorePad) {
        game.padHeld=0;
        game.ignorePad=current!=0 || turbo;
        game.padFast=false;
        return;
    }
    uint16_t edge=current & ~game.padHeld;
    game.padHeld=current;
    game.padFast=turbo && !game.paused;
    if (game.paused) {
        if (edge&PAD_B) go_back();
        else if (edge&PAD_UP) change_selection(-1);
        else if (edge&PAD_DOWN) change_selection(1);
        else if ((edge&(PAD_A|PAD_START)) || ((edge&(PAD_LEFT|PAD_RIGHT)) &&
                 !game.graphicsMenu && game.selection>=DISPLAY && game.selection<=PAD_LAYOUT)) select_item();
    }
}

static void dispatch(SDL_Event ev) {
    switch (ev.type) {
        case SDL_QUIT: game.done=true; break;
        case SDL_CONTROLLERDEVICEADDED: case SDL_CONTROLLERDEVICEREMOVED: connect_pad(true);break;
        case SDL_CONTROLLERBUTTONDOWN:
            if (!game.unfocused && own_button(&ev.cbutton)) {
                if (ev.cbutton.button==SDL_CONTROLLER_BUTTON_RIGHTSTICK ||
                    ev.cbutton.button==SDL_CONTROLLER_BUTTON_GUIDE) toggle_pause();
                else if (!game.ignorePad) game.padPressed|=controller_bit(ev.cbutton.button);
            }
            break;
        case SDL_KEYDOWN: case SDL_KEYUP:
            if (!game.unfocused) keyboard(ev.key);
            break;
        case SDL_WINDOWEVENT:
            if (ev.window.event==SDL_WINDOWEVENT_FOCUS_LOST) {
                game.unfocused=true;
                if (!game.paused) pause_play(true);
            } else if (ev.window.event==SDL_WINDOWEVENT_FOCUS_GAINED) {
                game.unfocused=false;
            }
            break;
        case SDL_MOUSEMOTION: case SDL_MOUSEBUTTONUP: {
            bool click=ev.type==SDL_MOUSEBUTTONUP;
            if (click && ev.button.button==SDL_BUTTON_RIGHT) { toggle_pause();break; }
            if (!game.paused || !game.scale || (click && ev.button.button!=SDL_BUTTON_LEFT)) break;
            int x=click?ev.button.x:ev.motion.x, y=click?ev.button.y:ev.motion.y;
            coords(&x,&y);
            int top=game.startup?124:MENU_TOP, spacing=game.startup?26:MENU_GAP;
            int count=game.startup?3:MENU_COUNT, height=game.startup?21:MENU_HEIGHT;
            int left=89;
            if (game.graphicsMenu) {
                top=ART_TOP;spacing=ART_GAP;count=ART_COUNT;height=ART_HEIGHT;left=82;
            }
            if (x>=left && x<352-left && y>=top && y<top+spacing*count && (y-top)%spacing<height) {
                game.selection=(y-top)/spacing;
                if (click) select_item();
            }
            break;
        }
        case SDL_DROPFILE: {
            const char *extension=strrchr(ev.drop.file,'.');
            if (extension && !SDL_strcasecmp(extension,".ebhd")) apply_pack(ev.drop.file);
            else notify("DROP AN .EBHD TEXTURE PACK");
            SDL_free(ev.drop.file);
            break;
        }
        case SDL_DROPTEXT: SDL_free(ev.drop.file);break;
    }
}

static void play(void) {
    connect_pad(true);
    if (game.startup) pause_play(true);
    else SDL_ShowCursor(SDL_DISABLE);
    const Uint64 freq=SDL_GetPerformanceFrequency();
    Uint64 next=SDL_GetPerformanceCounter(),mark=next;
    unsigned ticks=0,displayed=0,submitted=0,skips=0;
    while (!game.done && !platform_input_quit_requested()) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) dispatch(ev);
        controller();
        if (game.done) break;
        if (game.paused) {
            draw();
            if (SDL_WaitEventTimeout(&ev,35)) dispatch(ev);
            mark=next=SDL_GetPerformanceCounter();
            ticks=displayed=submitted=skips=0;
            continue;
        }
        if (!game.fast && (game.tab||game.padFast)) silence();
        game.fast=game.tab||game.padFast;
        for (int i=0; i<(game.fast?3:1); i++) {
            eb_tick(game.held|game.pressed|game.padHeld);
            game.pressed=0;
        }
        if (eb_save_failed()) {
            pause_play(true);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Could not save",
                "Check free space and write permissions. Retry the save before quitting.",game.window);
        }
        if (game.audio && !game.muted && !game.fast && !game.paused) {
            if (SDL_GetQueuedAudioSize(game.audio)>sizeof eb_pcm*6) silence();
            if (SDL_QueueAudio(game.audio,eb_pcm,sizeof eb_pcm)<0) {
                game.muted=true;
                notify("AUDIO OUTPUT STOPPED");
            } else submitted+=EB_SAMPLES;
        }
        /* Never discard controller or audio ticks to catch a late display.
         * If one picture is already overdue, show the next one instead. */
        next+=freq/EB_FPS;
        Uint64 now=SDL_GetPerformanceCounter();
        if (now<next || skips>=2 || game.paused) {
            draw();
            now=SDL_GetPerformanceCounter();
            ++displayed;
            skips=0;
        } else ++skips;
        if (game.stats && ++ticks==600) {
            fprintf(stderr,"%.2f ticks/s, %u of 600 frames drawn, %u stereo samples submitted\n",
                ticks*(double)freq/(now-mark),displayed,submitted);
            mark=now;
            ticks=displayed=submitted=0;
        }
        if (next>now) {
            Uint64 delay=(next-now)*1000/freq;
            if (delay) SDL_Delay((Uint32)delay);
        } else if (now-next>freq/12) next=now;
    }
}

static bool import_save(const char *path) {
    uint8_t bytes[EB_SRAM_SIZE+1];
    FILE *fp=fopen(path,"rb");
    if (!fp) return false;
    size_t len=fread(bytes,1,sizeof bytes,fp);
    bool valid=feof(fp) && !ferror(fp);
    fclose(fp);
    return valid && eb_install_sram(bytes,len);
}

static bool export_save(const char *path) {
    uint8_t bytes[EB_SRAM_SIZE];
    if (!eb_copy_sram(bytes)) return false;
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
    if (fd<0) return false;
    size_t off=0;
    while (off<sizeof bytes) {
        ssize_t n=write(fd,bytes+off,sizeof bytes-off);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) break;
        off+=n;
    }
    bool ok=off==sizeof bytes && fsync(fd)==0;
    if (close(fd)<0) ok=false;
    if (!ok) unlink(path);
    return ok;
}

static int failure(const char *reason) {
    fprintf(stderr,"EarthBound: %s\n",reason);
    if (game.window) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"EarthBound",reason,game.window);
    return 1;
}

int main(int argc,char **argv) {
    const char *rom=NULL,*dir=NULL,*save_in=NULL,*save_out=NULL;
    const char *textures=NULL,*capture=NULL;
    bool only=false,resume=false,full=false,title=false;
    for (int i=1;i<argc;i++) {
        const char *arg=argv[i];
        if (!strcmp(arg,"-h") || !strcmp(arg,"--help")) {usage();return 0;}
        else if (!strcmp(arg,"--data-dir") && i+1<argc) dir=argv[++i];
        else if (!strcmp(arg,"--textures") && i+1<argc) textures=argv[++i];
        else if (!strcmp(arg,"--dump-tiles") && i+1<argc) capture=argv[++i];
        else if (!strcmp(arg,"--rom") && i+1<argc) rom=argv[++i];
        else if (!strcmp(arg,"--import-save") && i+1<argc) save_in=argv[++i];
        else if (!strcmp(arg,"--export-save") && i+1<argc) save_out=argv[++i];
        else if (!strcmp(arg,"--import-only")) only=true;
        else if (!strcmp(arg,"--resume")) resume=true;
        else if (!strcmp(arg,"--title")) title=true;
        else if (!strcmp(arg,"--stats")) game.stats=true;
        else if (!strcmp(arg,"--snes-layout")) game.positions=true;
        else if (!strcmp(arg,"--fullscreen")) full=true;
        else if (!strcmp(arg,"--wide")) game.wide=true;
        else if (!strcmp(arg,"--classic")) game.wide=false;
        else if (!strcmp(arg,"--mute")) game.muted=true;
        else if (arg[0]!='-' && !rom) rom=arg;
        else { usage();return 2; }
    }
    if (title && resume) return failure("Choose either --title or --resume.");
    if (save_in && resume) return failure("Choose --import-save or --resume, one at a time.");
    char buf[PATH_MAX];
    if (!dir) {
        const char *xdg=getenv("XDG_DATA_HOME"), *home=getenv("HOME");
        int len;
        if (xdg && *xdg=='/') len=snprintf(buf,sizeof buf,"%s/earthbound-us",xdg);
        else if (home && *home=='/') len=snprintf(buf,sizeof buf,"%s/.local/share/earthbound-us",home);
        else return failure("Set HOME or use --data-dir DIR.");
        if (len<0 || len>=(int)sizeof buf) return failure("Data path too long.");
        dir=buf;
    }
    if (!eb_set_folder(dir)) return failure("Data folder is inaccessible or in use.");
    fprintf(stderr,"Data folder: %s\n",dir);
    if (capture && only) return failure("Use --dump-tiles during play.");
    game.dataDir=dir;
    EbGraphics initial=EB_ORIGINAL;
    if (textures) {
        if (!strcmp(textures,"4x")) initial=EB_SMOOTH;
        else if (strcmp(textures,"original")) { game.packPath=textures;initial=EB_CUSTOM; }
    } else initial=(EbGraphics)eb_graphics_preference();
    if (!only || game.packPath) {
        HdResult art=load_pack();
        if (art!=HD_OK && game.packPath) return failure(pack_error(art));
        if (art!=HD_OK && (initial==EB_CUSTOM || art!=HD_MISSING)) {
            fprintf(stderr,"%s\n",pack_error(art));
            notify(pack_error(art));
        }
        if (!eb_hd_select(initial)) eb_hd_select(EB_ORIGINAL);
    }
    EbResult result=rom ? eb_import_path(rom):local_image();
    if (result!=EB_OK && (rom || only)) return failure(eb_message(result));
    if (!only && !setup_video()) return failure(SDL_GetError());
    if (result!=EB_OK && !import_screen(result,browse)) {
        if (game.pad) SDL_GameControllerClose(game.pad);
        SDL_Quit();
        return 0;
    }
    if (save_in && !import_save(save_in)) return failure("Could not import. Use a valid 8192-byte US .srm file.");
    if (only && !save_out) { puts("Import verified.");return 0; }
    if (!eb_boot()) return failure("Cannot start. Check the data folder, free space and EarthBound.srm.");
    if (save_out && !export_save(save_out)) return failure("Could not export SRAM. Choose a writable new file.");
    bool ok=true;
    if (!only) {
        if (capture && !eb_hd_capture(capture)) return failure("Cannot create tile capture. Choose a new writable file.");
        if (full) fullscreen(true);
        setup_sound();
        if (resume) notify(eb_snapshot(true,true)?"RESUMED":"NO SUSPEND SAVE");
        else if (!title && !save_in && eb_has_snapshot(true)) game.startup=true;
        play();
        if (!game.startup && !eb_snapshot(false,true)) {
            failure("Could not suspend. Check available space.");
            ok=false;
        }
        if (game.pad) SDL_GameControllerClose(game.pad);
        if (game.audio) SDL_CloseAudioDevice(game.audio);
        if (capture) {
            unsigned count=0;
            bool full=false;
            if (!eb_hd_finish(&count,&full)) { failure("Could not write tile capture.");ok=false; }
            else fprintf(stderr,"Captured %u tiles%s\n",count,full?" (limit reached)":"");
        }
        close_filter();
        SDL_DestroyTexture(game.scaled);
        SDL_DestroyTexture(game.texture);
        SDL_DestroyRenderer(game.renderer);
        SDL_DestroyWindow(game.window);
        SDL_Quit();
    }
    eb_hd_close();
    eb_sound_stop();
    return ok?0:1;
}
