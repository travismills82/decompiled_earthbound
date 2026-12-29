/* No cartridge required. For each HD subpixel rerun the unmodified native
 * compositor with the equivalent indexed pattern written into synthetic VRAM. */
#include "player.h"
#include "hd.h"
#include "snes/ppu.h"
#include "platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(c) do {if (!(c)) {fprintf(stderr,"HD check failed at line %d: %s\n",__LINE__,#c);exit(1);}}while(0)
static unsigned scale,flip;
static unsigned long long compared;

static void tile(unsigned slot,unsigned bpp,unsigned layer,int u,int v) {
    uint8_t *data=ppu.vram+slot*bpp*8;
    memset(data,0,bpp*8);
    for (unsigned y=0;y<8;y++) for (unsigned x=0;x<8;x++) {
        unsigned value;
        if (u<0) value=y ? (x+2*y+layer+1)%4:0;
        else {
            unsigned i=x*scale+((flip&1) ? scale-1-u:(unsigned)u);
            unsigned j=y*scale+((flip&2) ? scale-1-v:(unsigned)v);
            value=(i+3*j+layer)%5 ? 1+(i+2*j+layer)%((1u<<bpp)-1):0;
        }
        for (unsigned bit=0;bit<bpp;bit++)
            data[bit/2*16+y*2+(bit&1)]|=((value>>bit)&1)<<(7-x);
    }
}

static void scene(unsigned kind,int u,int v) {
    ppu_init();
    ppu.inidisp=kind==2 ? 8:15;
    ppu.bgmode=kind==3 ? 0:(kind==4 || kind==8) ? 3:1;
    unsigned bpp=kind==3 ? 2:(kind==4 || kind==8) ? 8:4;
    ppu.bg_sc[0]=0x40;ppu.bg_sc[1]=0x48;
    ppu.bg_hofs[0]=3;ppu.bg_vofs[0]=5;
    ppu.tm=1;
    for (unsigned i=0;i<256;i++) ppu.cgram[i]=BGR555((i*7)&31,(i*3+5)&31,(i*19+7)&31);
    tile(3,bpp,0,u,v);
    for (unsigned y=2;y<7;y++) for (unsigned x=1;x<9;x++) {
        unsigned offset=2*(y*32+x);
        ppu.vram[0x8000+offset]=3;
        ppu.vram[0x8001+offset]=(flip<<6)|((x%5)<<2);
        ppu.vram[0x9000+offset]=5;
        ppu.vram[0x9001+offset]=(flip<<6)|((x%3)<<2);
    }
    if (kind==3 || kind==4) return;
    tile(5,4,1,u,v);
    if (kind==8) {
        ppu.tm=1;ppu.ts=2;ppu.cgwsel=2;ppu.cgadsub=0x71;
        return;
    }
    tile(7,4,4,u,v);
    tile(8,4,3,-1,-1); /* unmatched native sprite above and below HD objects */
    ppu.tm=19;
    for (unsigned i=0;i<4;i++) {
        ppu.oam_full_x[i]=17+3*i;
        ppu.oam_full_y[i]=21+i;
        ppu.oam[i].tile=(i==0 || i==3) ? 8:7;
        ppu.oam[i].attr=(flip<<6)|0x38|(i<<1);
    }
    if (kind==1 || kind==2) {
        ppu.tm=17;ppu.ts=2;ppu.cgwsel=2;
        ppu.cgadsub=kind==1 ? 0x71:0xd1;
        ppu.tmw=1;ppu.w12sel=2;ppu.wh0=27;ppu.wh1=38;
    }
    if (kind==5 || kind==7) {
        ppu.bg_sc[1]|=1;
        ppu.sprite_x_offset=EB_VIEWPORT_PAD_LEFT;
    }
    if (kind==7) {
        ppu.bg_viewport_fill[0]=BG_VIEWPORT_CLAMP;
        ppu.vram[0x8100]=3;
        ppu.vram[0x8101]=flip<<6;
    }
    if (kind==6) {
        ppu.inidisp=12;ppu.cgadsub=0x31;
        ppu.coldata_r=8;ppu.coldata_b=9;
    }
}

static void check(unsigned kind) {
    scene(kind,-1,-1);
    CHECK(eb_hd_select(EB_CUSTOM));
    platform_render_frame(NULL);
    CHECK(eb_hd_hits);
    CHECK(eb_hd_select(EB_ORIGINAL));
    for (unsigned v=0;v<scale;v++) for (unsigned u=0;u<scale;u++) {
        scene(kind,u,v);
        platform_render_frame(NULL);
        for (unsigned y=0;y<EB_HEIGHT;y++) for (unsigned x=0;x<EB_WIDTH;x++) {
            unsigned i=(y*scale+v)*EB_WIDTH*scale+x*scale+u;
            if (eb_hd_pixels[i]!=eb_pixels[y][x]) {
                fprintf(stderr,"At %uX scene=%u flip=%u x=%u y=%u u=%u v=%u got %04x expected %04x\n",
                    scale,kind,flip,x,y,u,v,eb_hd_pixels[i],eb_pixels[y][x]);
                exit(1);
            }
        }
        compared+=EB_WIDTH*EB_HEIGHT;
    }
}

int main(int argc,char **argv) {
    CHECK(argc==2 && chdir(argv[1])==0 && eb_set_folder("profile"));
    CHECK(!eb_hd_select(EB_CUSTOM) && eb_hd_load("missing",false)==HD_MISSING);
    CHECK(eb_hd_capture("capture.ebtiles"));
    for (unsigned k=0;k<7;k++) {scene(k,-1,-1);platform_render_frame(NULL);}
    unsigned count;
    bool full;
    CHECK(eb_hd_finish(&count,&full) && count>=6 && !full);
    CHECK(!eb_hd_capture("capture.ebtiles"));
    CHECK(eb_hd_capture("capture-large.ebtiles"));
    for (unsigned i=1;i<=65540;i++) {
        uint8_t planes[64]={i,i>>8,i>>16};
        uint16_t colors[256]={0};
        eb_hd_begin();
        CHECK(!eb_hd_tile(0,8,1,planes,colors));
        CHECK(!eb_hd_tile(0,8,1,planes,colors));
    }
    CHECK(eb_hd_finish(&count,&full) && count==65540 && !full);
    for (scale=2;scale<=8;scale*=2) {
        char filename[32];
        snprintf(filename,sizeof filename,"fixture%u.ebhd",scale);
        CHECK(eb_hd_load(filename,true)==HD_OK && eb_hd_scale==scale);
        CHECK(eb_hd_select(EB_CUSTOM));
        CHECK(eb_store_graphics(EB_CUSTOM) && eb_graphics_preference()==EB_CUSTOM);
        uint16_t *before=eb_hd_pixels;
        for (int i=0;i<19;i++) {
            snprintf(filename,sizeof filename,"bad%d.ebhd",i);
            CHECK(eb_hd_load(filename,true)==HD_INVALID);
            CHECK(before==eb_hd_pixels && eb_graphics==EB_CUSTOM && eb_hd_scale==scale);
        }
        for (flip=0;flip<4;flip++) for (unsigned k=0;k<9;k++) check(k);
        CHECK(eb_hd_select(EB_CUSTOM));
        ppu.inidisp=0x80;
        platform_render_frame(NULL);
        for (unsigned i=0;i<EB_WIDTH*EB_HEIGHT*scale*scale;i++) CHECK(eb_hd_pixels[i]==0);
        printf("PASS %uX, all flips, depth, sprite order, windows, alpha, fades, color math, invalid reload\n",scale);
    }
    scale=8;
    CHECK(eb_hd_load("compact.ebhd",false)==HD_OK && eb_custom_scale==8);
    for (flip=0;flip<4;flip++) {check(1);check(4);check(8);}
    CHECK(eb_hd_load("large.ebhd",false)==HD_OK && eb_hd_count==8108);
    flip=2;
    check(8);
    eb_hd_close();
    CHECK(!eb_hd_select(EB_CUSTOM));
    printf("PASS %llu subpixels agree with the native renderer\n",compared);
    return 0;
}
