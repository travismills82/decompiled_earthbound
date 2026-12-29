/* Included by the build-time PPU adapter. Unchanged tiles still use the
 * original renderer. A replacement defers its contribution until the masks,
 * underlying colors and object priorities are available for this scanline. */
typedef struct {
    const uint8_t *pixels;
    const uint16_t *colors;
    int16_t dx,dy,edge;
    uint16_t priority,next;
    uint8_t bpp,rows;
} HdSample;
typedef struct { uint16_t bg,obj; } HdColumn;
static HdColumn hd_columns[EB_VIEWPORT_WIDTH];
static uint8_t hd_resolved[EB_VIEWPORT_WIDTH];
/* Up to four background layers, four edge extension passes and 128 sprites. */
static HdSample hd_samples[1+20*EB_VIEWPORT_WIDTH+128*64];
static uint16_t hd_flat[EB_VIEWPORT_WIDTH];
static unsigned hd_used;

static void hd_reset_row(void) {
    hd_used=0;
    memset(hd_columns,0,sizeof hd_columns);
    memset(hd_resolved,0,sizeof hd_resolved);
}

static bool hd_run(const EbHdTile *tile,const uint16_t *colors,uint16_t priority,unsigned bpp,
                   int sx,int start,int count,int py,bool hf,bool vf,bool obj) {
    int s=(int)eb_hd_scale;
    if (!tile || hd_used+count>=sizeof hd_samples/sizeof hd_samples[0]) return false;
    int dx=hf ? -1:1, dy=vf ? -8*s:8*s;
    int ty=py*s+(vf?s-1:0);
    for (int i=0;i<count;i++) {
        int x=sx+i;
        if ((unsigned)x>=EB_VIEWPORT_WIDTH) continue;
        int col=hf ? 7-start-i : start+i;
        int tx=col*s+(hf?s-1:0);
        const uint8_t *pixels=tile->pixels+ty*8*s+tx;
        uint8_t rows=(vf?tile->flipped:tile->rows)[py*8+col];
        if (!rows && !*pixels) continue;
        uint16_t *head=obj ? &hd_columns[x].obj : &hd_columns[x].bg;
        HdSample *p=&hd_samples[++hd_used];
        *p=(HdSample){pixels,colors,dx,dy,-1,priority,*head,bpp,rows};
        *head=(uint16_t)hd_used;
    }
    return true;
}

/* CLAMP extends the merged main screen, with the window mask from the band
 * edge. Preserve the set of layers as it was when the clamp ran. */
static void hd_clamp(int start,int count) {
    for (int side=0;side<=1;side++) {
        int edge=side ? start+count-1:start;
        int step=side ? 1:-1;
        for (unsigned j=hd_columns[edge].bg;j;j=hd_samples[j].next) {
            for (int x=edge+step;(unsigned)x<EB_VIEWPORT_WIDTH;x+=step) {
                if (hd_used+1>=sizeof hd_samples/sizeof hd_samples[0]) return;
                HdSample *p=&hd_samples[++hd_used];
                *p=hd_samples[j];
                p->edge=(int16_t)edge;
                p->next=hd_columns[x].bg;
                hd_columns[x].bg=(uint16_t)hd_used;
            }
        }
    }
}

static bool hd_bg(const BGRenderCtx *ctx,unsigned num,unsigned bpp,
                  const uint8_t *tile,unsigned palette,bool high,
                  int x,int start,int count,int py,bool hf,bool vf) {
    unsigned base=(bpp==8 ? 0:palette<<bpp);
    if (base+(1u<<bpp)>256) return false;
    const uint16_t *pal=cgram_render+base;
    unsigned layer=__builtin_ctz((unsigned)ctx->layer_bit);
    const EbHdTile *pixels=eb_hd_tile(layer,bpp,num,tile,pal);
    /* Keep deliberate SNES mosaic transitions in native blocks. */
    if (!pixels || ((ppu.mosaic>>4) && (ppu.mosaic & ctx->layer_bit))) return false;
    return hd_run(pixels,pal,high ? ctx->gp1_lm:ctx->gp0_lm,bpp,
                  x+ctx->hd_offset,start,count,py,hf,vf,false);
}

static bool hd_object(unsigned num,const uint8_t *tile,unsigned base,uint8_t priority,
                      int x,int py,bool hf,bool vf) {
    const uint16_t *pal=cgram_render+base;
    const EbHdTile *pixels=eb_hd_tile(4,4,num,tile,pal);
    return hd_run(pixels,pal,priority,4,x,0,8,py,hf,vf,true);
}
