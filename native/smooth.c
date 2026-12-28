#include "hd.h"
#include "player.h"

/* The software path supplies the same two Scale2x passes on older phones
 * and SDL drivers without programmable shaders. Never mix palette colors. */
static void enlarge(const uint16_t *src,int w,int h,uint16_t *out) {
    for (int y=0;y<h;y++,src+=w,out+=4*w) {
        const uint16_t *up=y ? src-w:src, *down=y+1<h ? src+w:src;
        for (int x=0;x<w;x++) {
            uint16_t e=src[x],a=up[x],b=down[x];
            uint16_t l=x ? src[x-1]:e,r=x+1<w ? src[x+1]:e;
            bool corner=l!=r && a!=b;
            uint16_t *dst=out+2*x;
            dst[0]=corner && l==a ? l:e;
            dst[1]=corner && r==a ? r:e;
            dst[2*w]=corner && l==b ? l:e;
            dst[2*w+1]=corner && r==b ? r:e;
        }
    }
}

const uint16_t *eb_smooth4x(const uint16_t *src) {
    static uint16_t middle[EB_WIDTH*EB_HEIGHT*4],result[EB_WIDTH*EB_HEIGHT*16];
    enlarge(src,EB_WIDTH,EB_HEIGHT,middle);
    enlarge(middle,EB_WIDTH*2,EB_HEIGHT*2,result);
    return result;
}

/* One shader shared by the SDL OpenGL and Android RuntimeShader backends.
 * 'readPixel' samples the native frame at texel centers with clamped edges.
 * Compute only the five first-pass texels needed for this output subpixel.
 * The two outer neighbors cross a source cell, the two inner ones do not. */
#define SHADER(...) #__VA_ARGS__
const char eb_smooth_shader[]=SHADER(
    bool sameColor(vec4 a, vec4 b) {
        return dot(abs(a-b),vec4(1.0))==0.0;
    }
    vec4 chooseCorner(vec4 c, vec4 x, vec4 ox, vec4 y, vec4 oy) {
        return sameColor(x,y) && !sameColor(x,ox) && !sameColor(y,oy) ? x : c;
    }
    vec4 scale4x(vec2 p) {
        vec2 uv=floor(p)+vec2(0.5);
        vec2 dir=step(vec2(0.5),fract(p))*2.0-1.0;
        vec2 h=vec2(dir.x,0.0),v=vec2(0.0,dir.y);
        vec4 c=readPixel(uv);
        vec4 a=readPixel(uv+h),b=readPixel(uv-h);
        vec4 u=readPixel(uv+v),d=readPixel(uv-v);
        vec4 e=chooseCorner(c,a,b,u,d);
        vec4 ix=chooseCorner(c,b,a,u,d),iy=chooseCorner(c,a,b,d,u);
        vec4 diag=readPixel(uv+h+v);
        vec4 ox=chooseCorner(a,c,readPixel(uv+2.0*h),diag,readPixel(uv+h-v));
        vec4 oy=chooseCorner(u,diag,readPixel(uv+v-h),c,readPixel(uv+2.0*v));
        vec2 second=step(vec2(0.5),fract(2.0*p))*2.0-1.0;
        bool x=second.x==dir.x, y=second.y==dir.y;
        return chooseCorner(e,x?ox:ix,x?ix:ox,y?oy:iy,y?iy:oy);
    }
);
