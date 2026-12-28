/* Read the actual SDL/GL back buffer at 4:1. Each shader subpixel must
 * equal the corresponding texel after two independent CPU Scale2x passes. */
#include "player.h"
#include "smooth_gl.h"
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Shader check failed at %d: %s %s\n",__LINE__,#condition,SDL_GetError());return 1; \
} } while (0)

int main(void) {
    enum { W=4*EB_WIDTH, H=4*EB_HEIGHT };
    static uint16_t output[H][W];
    unsigned rng=20261227;
    uint16_t colors[]={0x0000,0xf800,0x07e0,0x001f,0xffff,0xffe0};
    for (int y=0;y<EB_HEIGHT;y++) for (int x=0;x<EB_WIDTH;x++) {
        rng=1664525u*rng+1013904223u;
        eb_pixels[y][x]=colors[(rng>>20)%SDL_arraysize(colors)];
    }
    const uint16_t *ref=eb_smooth4x(&eb_pixels[0][0]);
    SDL_SetHint(SDL_HINT_RENDER_DRIVER,"opengl");
    CHECK(!SDL_Init(SDL_INIT_VIDEO));
    SDL_Window *w=SDL_CreateWindow("EarthBound shader check",0,0,W,H,SDL_WINDOW_HIDDEN);
    CHECK(w);
    SDL_Renderer *r=SDL_CreateRenderer(w,-1,SDL_RENDERER_ACCELERATED);
    CHECK(r);
    SDL_Texture *tex=SDL_CreateTexture(r,SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,EB_WIDTH,EB_HEIGHT);
    CHECK(tex);
    for (int i=0;i<3;i++) {
        int pad=i%2 ? (EB_WIDTH-256)/2:0;
        SDL_Rect src={pad,0,EB_WIDTH-2*pad,EB_HEIGHT},dst={pad*4,0,src.w*4,H};
        CHECK(!SDL_UpdateTexture(tex,NULL,eb_pixels,sizeof eb_pixels[0]));
        CHECK(!SDL_SetRenderDrawColor(r,0,0,0,255));
        CHECK(!SDL_RenderClear(r));
        CHECK(draw_filter(r,tex,src,dst,H));
        CHECK(!SDL_RenderReadPixels(r,NULL,SDL_PIXELFORMAT_RGB565,output,sizeof output[0]));
        int changed=0,bad=0;
        for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
            uint16_t expected=(x<dst.x || x>=W-dst.x)?0:ref[y*W+x];
            if (x>=dst.x && x<W-dst.x && expected!=eb_pixels[y/4][x/4]) changed++;
            if (output[y][x]!=expected && ++bad<5)
                fprintf(stderr,"Mismatch (%d,%d) got %04x expected %04x\n",x,y,output[y][x],expected);
        }
        printf("%d source columns: %d smoothed subpixels, %d differences\n",src.w,changed,bad);
        CHECK(changed>10000 && bad==0);
        SDL_RenderPresent(r);
    }
    close_filter();
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(w);
    SDL_Quit();
    puts("PASS Smooth 4X shader and CPU reference");
}
