#include "postcard.h"
#include "data/assets.h"
#include <string.h>

/* Sweep through the four corners of each indexed pixel. Each corner uses
 * a 4x4 stamp. Long diagonal contours and isolated pen marks use different
 * profiles. Keep the center of every source pixel, including cutouts. */
static void stamp(uint8_t *p,int dx,int dy,uint8_t ink,int width,int height) {
    for (int y=0;y<height;y++) {
        int n=(width*(2*height-2*y-1)+height)/(2*height);
        for (int x=0;x<n;x++) p[x*dx]=ink;
        if (y+1<height) p+=dy;
    }
}

void postcard_draw(const uint8_t *source,unsigned layer,unsigned bpp,uint8_t *out) {
    bool sprite=layer==4, print=bpp==2;
    for (int y=0;y<8;y++) for (int x=0;x<8;x++) {
        int n=y*8+x;
        uint8_t c=source[n], *dst=out+8*x+512*y;
        for (int j=0;j<8;j++) memset(dst+j*64,c,8);
        int l=x ? -1:0,r=x==7 ? 0:1,u=y ? -8:0,d=y==7 ? 0:8;
        uint8_t a=source[n+l],b=source[n+r],t=source[n+u],bot=source[n+d];
        if (a==c && b==c && t==c && bot==c) continue;
        for (int i=0;i<4;i++) {
            int ix=(i&1)?r:l,iy=(i&2)?d:u;
            uint8_t side=source[n+ix];
            if (side==c || side!=source[n+iy]) continue;
            uint8_t diag=source[n+ix+iy];
            int ox=(i&1)?l:r,oy=(i&2)?u:d;
            bool xline=source[n+ox]==side, yline=source[n+oy]==side;
            int wx=0,wy=0;
            if (diag==c && (xline || yline)) continue;
            if (xline && yline) {
                // Keep small punctuation and eye highlights round and solid.
                if (diag==side && source[n+ox+iy]==c && source[n+ix+oy]==c) wx=wy=4;
                else if (diag==side && !print && c!=0) wx=wy=sprite?3:2;
            } else if (!xline && !yline) {
                bool alongX=source[n+ox+iy]==c;
                bool alongY=source[n+ix+oy]==c;
                if (diag!=side && diag!=c) {
                    if (!print) wx=wy=2;
                } else if (alongX && alongY) wx=wy=4;
                else if (alongX || alongY) {
                    wx=alongX?4:2;
                    wy=alongY?4:2;
                } else if (!print && diag==side) wx=wy=sprite?3:2;
            } else if (diag==side && !print && c!=0) {
                // A thin serif or the tip of a single-pixel stroke.
                wx=xline?2:3;wy=yline?2:3;
            }
            if (wx) stamp(dst+((i&1)?7:0)+((i&2)?448:0),(i&1)?-1:1,
                          (i&2)?-64:64,side,wx,wy);
        }
    }
}

/* Map and animation tiles can appear on either background. World objects
 * and enemies share the sprite layer. Every palette stays live. */
bool postcard_tiles(bool (*emit)(unsigned,unsigned,unsigned,unsigned,const uint8_t*,void*),void *arg) {
    for (unsigned family=0;family<4;family++) {
        unsigned first=family==2?11:0, end=family<2?20:family==2?16:110;
        for (unsigned i=first;i<end;i++) {
            AssetId id=family==0 ? ASSET_MAPS_GFX(i) : family==1 ? ASSET_MAPS_ANIM_GFX(i)
                       : family==2 ? ASSET_OVERWORLD_SPRITES_BANKS(i):ASSET_BATTLE_SPRITES(i);
            const uint8_t *p=ASSET_DATA(id);
            for (unsigned n=0;n<ASSET_SIZE(id)/32;n++) {
                if (family<2) {
                    if (!emit(0,family,i,n,p+32*n,arg) || !emit(1,family,i,n,p+32*n,arg)) return false;
                } else if (!emit(4,family,i,n,p+32*n,arg)) return false;
            }
        }
    }
    return true;
}

/* Original small-scale illustrations drawn in palette indices. Clip each
 * tapered stroke against its tile so flipping and animation still work. */
static void dot(uint8_t *out,int x,int y,int r,int color) {
    for (int j=-r;j<=r;j++) for (int i=-r;i<=r;i++)
        if ((unsigned)(x+i)<64 && (unsigned)(y+j)<64 && i*i+j*j<=r*r)
            out[(y+j)*64+x+i]=(uint8_t)color;
}
static void stroke(uint8_t *out,int c,int x,int y,int cx,int cy,int ex,int ey,int a,int b) {
    for (int t=0;t<=64;t++) {
        int v=64-t;
        int px=(v*v*x+2*v*t*cx+t*t*ex+2048)/4096;
        int py=(v*v*y+2*v*t*cy+t*t*ey+2048)/4096;
        dot(out,px,py,(v*a+t*b+32)/64,c);
    }
}
static void tuft(uint8_t *out,int base,int shadow,int side) {
    memset(out,base,CARD_PIXELS);
    if (side==0) {
        stroke(out,shadow,61,63,54,27,30,23,3,0);
        stroke(out,shadow,59,62,42,36,25,39,3,0);
        stroke(out,shadow,38,63,29,36,5,38,4,0);
        stroke(out,shadow,35,62,20,49,7,51,2,0);
        stroke(out,shadow,43,63,42,54,51,49,1,0);
    } else {
        stroke(out,shadow,8,63,10,15,44,13,3,0);
        stroke(out,shadow,7,63,21,29,34,31,2,0);
        stroke(out,shadow,19,63,35,34,57,40,4,0);
        stroke(out,shadow,24,63,32,51,49,52,1,0);
        stroke(out,shadow,4,61,0,46,2,41,1,0);
        dot(out,50,22,1,shadow);
    }
}
static void timber(uint8_t *out,unsigned seam) {
    // Narrow bevel, tapering wood grain and a knot on the end board.
    for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
        unsigned k=(x+y)&31;
        uint8_t c=k>=25 && k<=28 ? 14 : k>=21 && k<=24 ? 12:13;
        if (seam && x>=39 && y>=29 && y<=35) c=y<33?12:14;
        out[y*64+x]=c;
    }
    stroke(out,12,7,39,10,33,20,27,0,1);
    stroke(out,12,20,27,28,26,37,11,1,0);
    stroke(out,14,11,37,25,31,26,25,0,1);
    stroke(out,14,32,45,44,38,48,29,0,1);
    if (seam) {
        stroke(out,12,28,49,38,46,43,38,1,0);
        dot(out,34,45,2,12);
    }
}
static void brickwork(uint8_t *out) {
    for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
        int u=(x+(y<32?48:8))&63,v=y&31;
        int c=(u<4 || v<4)?13:(u<7 || v<7)?11:12;
        if (u>59 || v>28 || (u<10 && v<10 && u+v<17)) c=13;
        out[y*64+x]=c;
    }
    stroke(out,11,30,12,36,10,47,11,1,0);
    stroke(out,13,24,23,34,25,38,20,0,1);
    stroke(out,11,4,44,13,42,24,43,1,0);
    dot(out,34,48,1,13);dot(out,43,18,1,11);
}
static void paving(uint8_t *out,unsigned slot) {
    for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
        int edge=(slot==135 || slot==137)?((x+y+9)&63):28;
        out[64*y+x]=y>=59 || edge<=4 ? 5 : y<5 || edge<=7 ? 1:2;
    }
    if (slot==135 || slot==138) {
        stroke(out,5,9,38,18,30,19,21,1,0);
        stroke(out,5,19,21,25,15,31,17,1,0);
        stroke(out,1,10,40,19,34,20,30,0,1);
        dot(out,34,16,1,5);dot(out,40,47,1,5);
    }
    if (slot==135 || slot==137) stroke(out,1,31,52,40,48,55,49,0,1);
}
static void bloom(uint8_t *out,bool rose) {
    // A scalloped flower head on two curved leaves. The two blossoms
    // share a stem but use different highlights from the garden palette.
    int petal=rose?7:1;
    memset(out,8,CARD_PIXELS);
    stroke(out,15,26,60,19,44,22,21,3,2);
    stroke(out,15,22,50,12,34,0,35,4,1);
    stroke(out,15,24,48,37,28,51,40,4,2);
    stroke(out,10,21,47,9,35,4,36,2,0);
    stroke(out,10,28,43,38,34,48,39,2,0);
    stroke(out,9,4,59,26,46,49,59,1,3);
    stroke(out,10,13,62,29,56,44,61,2,1);
    dot(out,12,14,10,petal);dot(out,20,9,9,petal);
    dot(out,34,10,9,petal);dot(out,41,16,9,petal);
    dot(out,34,24,8,petal);dot(out,20,23,8,petal);
    stroke(out,rose?2:7,14,14,22,29,37,15,1,3);
    dot(out,26,15,5,rose?1:7);dot(out,25,13,2,1);
}
static void shingles(uint8_t *out) {
    // Continue the staggered courses into the roof's triangular end
    // pieces. Leave the chimney, fascia, sky and walls untouched.
    for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
        uint8_t *pixel=out+64*y+x;
        if (*pixel!=6 && *pixel!=9 && *pixel!=10) continue;
        int v=y&31;
        int u=(x+(y<32?0:16)+v/4)&31;
        int curve=(u-16)*(u-16)/64;
        int bottom=v+curve;
        if (u<2 || bottom>=30 || y<2) *pixel=9;
        else if (u==2 || bottom==29 || v==0 || y==2) *pixel=10;
        else if ((x<32)!=(y<32) && u>7 && u<18 && v==7+(u-12)*(u-12)/16) *pixel=10;
        else *pixel=6;
    }
}
static void masonry(uint8_t *out,int light,int stone,int seam,unsigned offset) {
    for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
        int v=(y+10)&31,u=(x+(y>=22 && y<54?32:0)+offset)&63;
        int bevel=(v<3 || u<3) ? seam:(v<6 || u<5)?light:stone;
        if ((v>=29 && u>59) || (v==3 && u==3)) bevel=seam;
        if (light!=stone && v==15 && (u==16 || u==22 || u==23)) bevel=light;
        out[64*y+x]=bevel;
    }
}
static void grains(uint8_t *out,int base,int fleck) {
    memset(out,base,CARD_PIXELS);
    dot(out,15,8,2,fleck);dot(out,41,37,2,fleck);
    dot(out,50,19,1,fleck);dot(out,23,29,1,fleck);
    stroke(out,fleck,7,47,12,51,18,45,1,0);
    stroke(out,fleck,39,55,42,53,47,54,0,1);
}
static void grass(uint8_t *out,int base,int tip) {
    memset(out,base,CARD_PIXELS);
    stroke(out,tip,20,27,18,17,8,14,2,0);
    stroke(out,tip,21,27,22,8,32,10,2,0);
    stroke(out,tip,26,25,31,17,36,19,1,0);
    stroke(out,tip,50,57,42,41,33,42,2,0);
    stroke(out,tip,50,56,46,41,51,39,1,0);
    stroke(out,tip,52,55,55,44,61,45,1,0);
    dot(out,10,48,1,tip);dot(out,7,41,1,tip);
}
static void trail(uint8_t *out) {
    memset(out,5,CARD_PIXELS);
    // Wind-swept ridges, small rounded stones and a short track.
    stroke(out,6,1,17,16,5,37,7,2,0);
    stroke(out,6,21,18,31,11,55,15,1,0);
    stroke(out,6,31,50,41,38,61,39,2,0);
    stroke(out,6,4,57,10,53,15,45,0,1);
    dot(out,19,35,2,6);dot(out,24,32,1,6);
    dot(out,52,24,1,6);dot(out,8,26,1,6);
}
static void glints(uint8_t *out,const uint8_t *src) {
    // Pick out single-pixel highlights on enemy sprites without piercing
    // transparency or cutting through the main outline.
    for (int y=1;y<7;y++) for (int x=1;x<7;x++) {
        int i=8*y+x;
        if (src[i]!=1 || src[i-1]==1 || src[i+1]==1 || !src[i-8] || !src[i+8]) continue;
        if (src[i+1]!=src[i-1] || src[i+1]!=src[i+8] || !src[i+1]) continue;
        int px=8*x+3,py=8*y+3;
        dot(out,px,py,5,src[i+1]);
        stroke(out,1,px,py-6,px,py,px,py+6,0,0);
        stroke(out,1,px-5,py,px,py,px+5,py,0,0);
        dot(out,px,py,2,1);
    }
}

void postcard_detail(unsigned family,unsigned bank,unsigned slot,
                     const uint8_t *src,uint8_t *out) {
    if (family==0) {
        if (bank==1 && (slot==420 || slot==421)) tuft(out,8,9,slot==421);
        // A second 512-tile plane carries the transparent trim.
        if (bank==1) switch (slot%512) {
            case 38: case 39: case 43: case 62: case 65: case 82: case 86:
            case 108: case 112: case 113: case 223: case 237: case 238:
                shingles(out);break;
        }
        if (bank==7 && slot==362) masonry(out,7,7,6,12);
        if (bank==8 && slot==111) masonry(out,2,3,9,43);
        if (bank==4 && slot==403) grass(out,8,9);
        if (bank==6 && slot==223) grass(out,8,9);
        if (bank==9 && slot==11) grass(out,13,14);
        if (bank==9 && slot==57) trail(out);
        if (bank==7 && slot==150) grains(out,8,9);
        if (bank==8 && slot==455) grains(out,12,8);
        if (bank==1 && (slot==268 || slot==269)) bloom(out,slot==269);
        if (bank==17 && (slot==483 || slot==484)) tuft(out,8,10,slot==484);
        if (bank==10 && (slot==261 || slot==262)) timber(out,slot==262);
        if (bank==3 && slot==203) brickwork(out);
        if (bank==7 && slot>=135 && slot<=138) paving(out,slot);
        if (bank==1 && slot==473) {
            memset(out,11,CARD_PIXELS);
            stroke(out,12,0,11,12,0,22,9,1,1);
            stroke(out,12,22,9,40,0,42,4,1,0);
            stroke(out,12,25,46,32,28,49,43,1,1);
            stroke(out,12,40,47,49,44,53,48,0,1);
            dot(out,14,32,2,12);dot(out,53,21,1,12);
        }
        if (bank==1 && slot==463)
            for (int y=0;y<64;y++) for (int x=0;x<64;x++)
                out[64*y+x]=(x+y>=61 && x+y<=65)?2:1;
        if (bank==1 && slot==289) {
            for (int y=0;y<64;y++) memset(out+64*y,(y&31)>=26?13:11,64);
            stroke(out,13,9,17,17,15,25,17,0,0);
            stroke(out,13,39,48,48,45,57,46,0,0);
        }
    } else if (family==2 && bank==11) {
        if (slot==1488) {
            stroke(out,8,15,36,26,12,39,14,0,1);
            stroke(out,8,27,35,33,23,46,20,1,0);
        }
        if (slot==1489) stroke(out,8,8,14,23,16,30,26,1,0);
        if (slot==1490 || slot==1491 || slot==1652 || slot==1653) {
            int eye=slot%2?12:44;
            dot(out,eye,2,1,1);
            stroke(out,8,eye-5,12,eye+1,15,eye+5,12,0,0);
        }
        // A slim seam on each curved panel of the baseball cap.
        if (slot>=1620 && slot<1704 && slot%6<2)
            for (int y=0;y<55;y++) {
                int x=slot%6==0 ? 57-(y*y/105):7+(y*y/105);
                if (out[y*64+x]==10 && out[y*64+x+1]==10) out[y*64+x]=7;
            }
    } else if (family==3) {
        glints(out,src);
        if (bank==24 && (slot==13 || slot==14)) {
            int x=12;
            dot(out,x,43,5,15);dot(out,x-2,41,1,1);
        }
        if (bank==24 && slot==17) {
            stroke(out,4,3,13,12,23,21,13,1,0);
            stroke(out,4,28,14,37,24,46,14,1,0);
            stroke(out,4,47,9,54,16,61,9,1,0);
        }
    }
}
