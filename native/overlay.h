#pragma once
#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

enum {
    NIGHT=0x0b1026, PLUM=0x191d40, LILAC=0xb9bcdf,
    WHITE=0xfff6dc, GOLD=0xffce65, ROSE=0xff796c, MINT=0x78ead1
};

static void ink(SDL_Renderer *r, unsigned rgb, Uint8 alpha) {
    SDL_SetRenderDrawColor(r,rgb>>16,(rgb>>8)&255,rgb&255,alpha);
}
static void box(SDL_Renderer *r,int x,int y,int w,int h,unsigned color) {
    SDL_Rect rect={x,y,w,h};
    ink(r,color,255);
    SDL_RenderFillRect(r,&rect);
}

/* A small original 5x7 alphabet for the player menus. */
static void label(SDL_Renderer *r,int x,int y,const char *s,int scale,unsigned color) {
    static const uint8_t alphabet[][7] = {
        {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{15,16,16,16,16,16,15},
        {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
        {15,16,16,23,17,17,14},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
        {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17},{17,25,21,21,19,17,17},{14,17,17,17,17,17,14},
        {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
        {17,17,17,17,17,10,4},{17,17,17,21,21,27,17},{17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
        {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
        {14,17,17,15,1,1,14},{0,4,4,0,4,4,0},{0,0,0,0,0,0,4},
        {0,0,0,14,0,0,0},{8,4,2,1,2,4,8},{1,2,2,4,8,8,16},{0,4,4,31,4,4,0}
    };
    const char *letters="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:.->/+";
    ink(r,color,255);
    for (;*s; ++s,x+=6*scale) {
        const char *glyph=strchr(letters,*s);
        if (!glyph) continue;
        for (int row=0;row<7;row++) for (int col=0; col<5;col++) {
            if (alphabet[glyph-letters][row] & (16>>col)) {
                SDL_Rect q={x+col*scale,y+row*scale,scale,scale};
                SDL_RenderFillRect(r,&q);
            }
        }
    }
}

static void centered(SDL_Renderer *r,int x,int y,const char *s,int scale,unsigned color) {
    label(r,x-((int)strlen(s)*6-1)*scale/2,y,s,scale,color);
}

/* The same original orbit emblem is used for the window and import screen. */
static void emblem(SDL_Renderer *r,int x,int y,int s) {
    for (int j=-20;j<=20;j++) for (int i=-20;i<=20;i++) {
        int radius=i*i+j*j;
        int u=i*3-j, v=j*3+i;
        int orbit=u*u+v*v*7;
        unsigned color=0;
        if (orbit>3030 && orbit<3550) color=GOLD;
        if (radius<=170) {
            color=(i+2*j<12 ? 0x5572f3 : 0x4443b2);
            if ((i+9)*(i+9)+(j+4)*(j+4)<18 || (i+4)*(i+4)+(j+9)*(j+9)<22 ||
                (i+6)*(i+6)+j*j<10 || (i-8)*(i-8)+(j+4)*(j+4)<19 ||
                (i-3)*(i-3)+(j-4)*(j-4)<27 || i*i+(j-9)*(j-9)<10)
                color=i+2*j<12 ? MINT : 0x42aaa7;
            if (radius>=144) color=0xa8f7f5;
        }
        if (v>0 && orbit>2960 && orbit<3720) color=WHITE;
        if (abs(i-11)+abs(j+14)<3 || (i==11 && abs(j+14)<5) || (j==-14 && abs(i-11)<4))
            color=GOLD;
        if (color) box(r,x+i*s,y+j*s,s,s,color);
    }
}

static void window_icon(SDL_Window *window) {
    SDL_Surface *icon=SDL_CreateRGBSurfaceWithFormat(0,84,84,32,SDL_PIXELFORMAT_ARGB8888);
    if (!icon) return;
    SDL_Renderer *r=SDL_CreateSoftwareRenderer(icon);
    if (r) {
        box(r,0,0,84,84,NIGHT);
        emblem(r,41,41,2);
        SDL_RenderPresent(r);
        SDL_SetWindowIcon(window,icon);
        SDL_DestroyRenderer(r);
    }
    SDL_FreeSurface(icon);
}

static void starfield(SDL_Renderer *r,int w,int h) {
    box(r,0,0,w,h,NIGHT);
    unsigned rng=304091;
    for (int i=0;i<96;i++) {
        rng=1664525*rng+1013904223;
        int x=(int)((rng>>8)%w);
        rng=1664525*rng+1013904223;
        int y=(int)((rng>>8)%h);
        box(r,x,y,1,1,i%5 ? 0x3e487e : 0x818fbc);
        if (i%17==1) {
            box(r,x-1,y,3,1,0x635e9e);
            box(r,x,y-1,1,3,0x9c9ec8);
        }
    }
}

static void intro(SDL_Renderer *r, const char *prompt) {
    starfield(r,352,224);
    emblem(r,176,44,2);
    centered(r,176,88,"EARTHBOUND",3,GOLD);
    centered(r,176,121,"US EDITION    /    NATIVE PLAYER",1,LILAC);
    box(r,100,146,152,26,0x248688);
    box(r,100,144,152,25,MINT);
    centered(r,176,153,"CHOOSE CARTRIDGE",1,NIGHT);
    centered(r,176,185,prompt,1,WHITE);
    centered(r,176,201,"ENTER TO BROWSE    /    ESC TO EXIT",1,LILAC);
}
