/* Use the engine's actual priority tables, window masks, palette, brightness
 * LUT and SNES color math. Transparent subpixels expose the next layer. */
typedef struct {
    const uint32_t *bg;
    const uint16_t *sub;
    const uint8_t *sub_gp;
    const uint16_t *obj;
    const uint8_t *obj_pk,*threshold,*tm,*ts,*prevent,*lut;
    uint16_t backdrop,fixed;
    uint8_t layers;
    bool has_obj,math,need_sub,subtract,half,no_windows,fade,vgutter;
    int left,right;
} HdLine;

static inline uint16_t hd_color(const HdLine *l,int x,int u,int v) {
    HdColumn c=hd_columns[x];
    uint32_t main=l->bg[x];
    unsigned sub_gp=l->need_sub?l->sub_gp[x]:0;
    uint16_t sub=sub_gp?l->sub[x]:l->fixed;
    unsigned obj_pk=l->has_obj ? l->obj_pk[x]:0;
    uint16_t obj=obj_pk ? l->obj[x]:0;
    for (unsigned j=c.bg;j;) {
        const HdSample *p=&hd_samples[j];
        j=p->next;
        uint8_t index=p->pixels[v*p->dy+u*p->dx];
        if (!index) continue;
        uint8_t mask=GP_LM_LM(p->priority);
        uint8_t gp=GP_LM_GP(p->priority);
        if ((l->tm[p->edge<0?x:p->edge]&mask) && gp>GP_LM_GP(main))
            main=MAIN_PACK(p->colors[index],p->priority);
        if (l->need_sub && p->edge<0 && (l->ts[x]&mask) && gp>sub_gp) {
            sub_gp=gp;sub=p->colors[index];
        }
    }
    /* A native object in front resets the list when it emits. Among custom
     * objects the most recently drawn nontransparent subpixel wins. */
    for (unsigned j=c.obj;j;) {
        const HdSample *p=&hd_samples[j];
        j=p->next;
        uint8_t index=p->pixels[v*p->dy+u*p->dx];
        if (index) { obj_pk=p->priority;obj=p->colors[index];break; }
    }
    uint16_t color;
    uint8_t layer;
    if (obj_pk && (l->tm[x]&LAYER_OBJ) && GP_LM_GP(main)<l->threshold[obj_pk]) {
        color=obj;layer=(obj_pk&OBJ_PK_NO_MATH)?0:LAYER_OBJ;
    } else if (GP_LM_GP(main)) {
        color=MAIN_COLOR(main);layer=GP_LM_LM(main);
    } else {
        color=l->backdrop;layer=0x20;
    }
    if (l->math && (l->no_windows || !l->prevent[x])) {
        bool gutter=l->need_sub && layer==0x20 && (l->vgutter || x<l->left || x>=l->right);
        if (gutter || (layer & l->layers)) {
            bool half=l->half;
            if (l->need_sub) {
                if (obj_pk && (l->ts[x]&LAYER_OBJ) && sub_gp<l->threshold[obj_pk]) sub=obj;
                else if (!sub_gp) half=false;
            }
            return blend_colors(gutter?0:color,sub,l->subtract,half,l->lut);
        }
    }
    if (!l->fade) return color;
    unsigned g=l->lut[(color>>6)&31];
    return l->lut[color&31] | (g<<6) | (l->lut[color>>11]<<11) | PIXEL_GREEN_LSB(g);
}

/* Most map pixels are a single HD plane with a fixed native color behind it.
 * Resolve priority once per block and look up just the selected palette. */
static bool hd_plain(const HdLine *l,int x,const HdSample *p,uint16_t *out,int s,int stride) {
    unsigned obj=(l->has_obj && (l->tm[x]&LAYER_OBJ)) ? l->obj_pk[x]:0;
    uint32_t bg=l->bg[x];
    unsigned gp=GP_LM_GP(p->priority);
    int mask_x=p->edge<0 ? x:p->edge;
    if (!(l->tm[mask_x]&GP_LM_LM(p->priority)) || gp<=GP_LM_GP(bg) ||
        (obj && gp<l->threshold[obj])) return false;
    uint16_t under=GP_LM_GP(bg) ? MAIN_COLOR(bg):l->backdrop;
    if (obj && GP_LM_GP(bg)<l->threshold[obj]) under=l->obj[x];
    for (int v=0;v<s;v++) {
        const uint8_t *indices=p->pixels+v*p->dy;
        uint16_t *dst=out+v*stride;
        if (v && !(p->rows&(1u<<v))) {
            memcpy(dst,dst-stride,s*sizeof *dst);
            continue;
        }
        for (int u=0;u<s;u++) {
            uint8_t k=indices[u*p->dx];
            dst[u]=k ? p->colors[k]:under;
        }
    }
    return true;
}

/* A pair of 8-bit and 4-bit backgrounds has at most 4096 color pairs.
 * Cache the engine's result for each pair, including the mode 3 intro.
 * Keys describe non-index inputs and are discarded on each new frame. */
typedef struct {
    uint32_t bg,sub,priority,palette,masks;
} HdKey;
typedef struct {
    HdKey key;
    uint64_t seen[64];
    uint16_t colors[4096];
} HdPalette;
static HdPalette hd_tables[64];

static void hd_indexed(const HdLine *l,int x,const HdSample *a,const HdSample *b,
                       uint16_t *out,int s,int stride) {
    unsigned sub_gp=l->need_sub?l->sub_gp[x]:0;
    unsigned prevent=l->math && !l->no_windows && l->prevent[x];
    unsigned gutter=l->vgutter || x<l->left || x>=l->right;
    unsigned shift=a->bpp==8 ? 8:4;
    unsigned rows=a->rows | (b ? b->rows:0);
    HdKey key={
        l->bg[x],sub_gp ? (sub_gp<<16)|l->sub[x]:0,
        a->priority | (b ? (uint32_t)b->priority<<16:0),
        (unsigned)(a->colors-cgram_render) | (b ? (unsigned)(b->colors-cgram_render)<<8:0),
        l->tm[x] | ((unsigned)l->ts[x]<<8) | (prevent<<16) | (gutter<<17) | (shift<<18)
    };
    uint32_t h=(key.bg^key.sub)*2654435761u + (key.priority+key.palette)*2246822519u+key.masks;
    HdPalette *table=&hd_tables[(h^(h>>16))&63];
    if (memcmp(&table->key,&key,sizeof key)) {
        table->key=key;
        memset(table->seen,0,sizeof table->seen);
    }
    for (int v=0;v<s;v++) {
        const uint8_t *ai=a->pixels+v*a->dy,*bi=b ? b->pixels+v*b->dy:NULL;
        uint16_t *dst=out+v*stride;
        if (v && !(rows&(1u<<v))) {
            memcpy(dst,dst-stride,s*sizeof *dst);
            continue;
        }
        for (int u=0;u<s;u++) {
            unsigned i=ai[u*a->dx];
            if (b) i|=(unsigned)bi[u*b->dx]<<shift;
            uint64_t mask=(uint64_t)1<<(i&63);
            if (!(table->seen[i>>6]&mask)) {
                table->colors[i]=hd_color(l,x,u,v);
                table->seen[i>>6]|=mask;
            }
            dst[u]=table->colors[i];
        }
    }
}

static void hd_composite(const HdLine *l,int y,int lo,int hi,int offset) {
    int s=(int)eb_hd_scale,stride=EB_VIEWPORT_WIDTH*s;
    uint16_t *row=eb_hd_pixels+y*s*stride;
    for (int x=lo;x<hi;x++) {
        if (!hd_columns[x].bg && !hd_columns[x].obj) continue;
        int out=x+offset;
        unsigned rows=0;
        for (unsigned j=hd_columns[x].bg;j;j=hd_samples[j].next) rows|=hd_samples[j].rows;
        for (unsigned j=hd_columns[x].obj;j;j=hd_samples[j].next) rows|=hd_samples[j].rows;
        if (!rows) {
            hd_flat[out]=hd_color(l,x,0,0);
            hd_resolved[out]=2;
            continue;
        }
        if (!hd_columns[x].obj) {
            const HdSample *a=&hd_samples[hd_columns[x].bg];
            const HdSample *b=a->next ? &hd_samples[a->next]:NULL;
            if (!b && !l->math && !l->fade) {
                hd_resolved[out]=hd_plain(l,x,a,row+out*s,s,stride);
                continue;
            }
            if ((!l->has_obj || !l->obj_pk[x]) && a->edge<0 &&
                (!b || (!b->next && b->edge<0 && a->bpp+b->bpp<=12))) {
                hd_indexed(l,x,a,b,row+out*s,s,stride);
                hd_resolved[out]=1;
                continue;
            }
        }
        hd_resolved[out]=1;
        for (int v=0;v<s;v++) {
            uint16_t *dst=row+v*stride+out*s;
            if (v && !(rows&(1u<<v))) {
                memcpy(dst,dst-stride,s*sizeof *dst);
                continue;
            }
            for (int u=0;u<s;u++) dst[u]=hd_color(l,x,u,v);
        }
    }
}

static void hd_black_row(int y) {
    size_t pixels=EB_VIEWPORT_WIDTH*eb_hd_scale*eb_hd_scale;
    memset(eb_hd_pixels+y*pixels,0,pixels*sizeof(uint16_t));
}
static void hd_expand_row(int y,const pixel_t *line) {
    int s=(int)eb_hd_scale,stride=EB_VIEWPORT_WIDTH*s;
    uint16_t *row=eb_hd_pixels+y*s*stride;
    int x=0;
    while (x<EB_VIEWPORT_WIDTH) {
        if (hd_resolved[x]==1) { x++;continue; }
        int start=x*s;
        for (;x<EB_VIEWPORT_WIDTH && hd_resolved[x]!=1;x++) {
            uint16_t *out=row+x*s;
            uint16_t c=hd_resolved[x]==2 ? hd_flat[x]:line[x];
            for (int u=0;u<s;u++) out[u]=c;
        }
        for (int v=1;v<s;v++) memcpy(row+v*stride+start,row+start,(x*s-start)*sizeof *row);
    }
}
