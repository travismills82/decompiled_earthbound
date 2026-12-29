#include "hd.h"
#include "postcard.h"
#include "storage.h"
#include "player.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Pack payloads and capture palettes stream to disk. Only the lookup
 * index and the currently visible tile cache need to stay in memory. */
enum { HEADER=32, KEY=CARD_KEY, MAX_SLOT=1040, BUCKETS=131072,
       CAPTURE_BUCKETS=EB_PACK_TILES*2, SLOTS=5*(MAX_SLOT+1) };
static const uint8_t pack_id[]="EBHD1\r\n\x1a", compact_id[]="EBHD2\r\n\x1a", dump_id[]="EBTILES1";
EbGraphics eb_graphics;
unsigned eb_hd_count, eb_hd_scale, eb_hd_hits, eb_custom_scale, eb_postcard_count;
uint16_t *eb_hd_pixels;
bool eb_hd_collect;
typedef struct {
    uint8_t key[KEY];
    uint32_t offset;
    uint16_t size;
} Entry;
typedef struct {
    FILE *file;
    Entry *index;
    unsigned scale,count;
    bool compact,brush;
} Pack;
static Pack custom,card;
typedef struct {
    const uint8_t *planes;
    const EbHdTile *match;
    unsigned frame,bpp;
    uint8_t key[KEY];
} Tile;
static Tile tiles[SLOTS];
static unsigned frame;
static EbHdTile *cells;
static struct {
    FILE *file;
    uint8_t (*keys)[KEY];
    uint32_t *index;
    uint32_t size,count,crc;
    bool full,failed;
} dump;

static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static void put32(uint8_t *p, uint32_t n) {
    for (int i=0;i<4;i++,n>>=8) p[i]=(uint8_t)n;
}
static uint32_t crc_next(uint32_t c,const uint8_t *data,size_t len) {
    static uint32_t table[256];
    if (!table[1]) for (uint32_t i=0;i<256;i++) {
        uint32_t v=i;
        for (int j=0;j<8;j++) v=(v>>1)^((v&1)?0xedb88320u:0);
        table[i]=v;
    }
    for (size_t i=0;i<len;i++) c=table[(uint8_t)(c^data[i])]^(c>>8);
    return c;
}
static bool decode_tile(uint8_t *src,const uint8_t *planes,unsigned bpp) {
    uint8_t any=0;
    memset(src,0,64);
    for (unsigned y=0;y<8;y++) for (unsigned p=0;p<bpp;p++) {
        uint8_t row=planes[y*2+(p/2)*16+(p&1)];
        any|=row;
        for (unsigned x=0;x<8;x++) src[8*y+x]|=((row>>(7-x))&1)<<p;
    }
    return any!=0;
}

static unsigned hash_key(const uint8_t *key) {
    uint32_t h=2166136261u;
    for (unsigned i=0;i<KEY;i++) h=(h^key[i])*16777619u;
    return h;
}

/* V2 stores a mask of new scanlines followed by indexed spans. A repeated
 * line costs a single bit. A 4096-byte value always means a raw 8x tile. */
static bool unpack(const uint8_t *data,unsigned size,unsigned bpp,uint8_t *out) {
    if (size<8 || !(data[0]&1)) return false;
    unsigned pos=8;
    for (int y=0;y<64;y++) {
        if (!(data[y/8]&(1u<<(y%8)))) {
            if (out) memcpy(out+64*y,out+64*(y-1),64);
            continue;
        }
        for (unsigned x=0;x<64;) {
            if (pos>=size) return false;
            uint8_t run=data[pos++],index;
            unsigned n;
            if (bpp==8) {
                if (pos>=size) return false;
                n=run+1;index=data[pos++];
            } else { n=(run>>4)+1;index=run&15; }
            if (x+n>64 || index>=(1u<<bpp)) return false;
            if (out) memset(out+y*64+x,index,n);
            x+=n;
        }
    }
    return pos==size;
}
static bool valid_key(const uint8_t *rec) {
    unsigned set=rec[0], bpp=rec[1], slot=rec[2]+256u*rec[3];
    if (set>4 || (set==4 && bpp!=4) || (bpp!=2 && bpp!=4 && bpp!=8) ||
        (slot!=65535 && slot>(set==4 ? 630:MAX_SLOT))) return false;
    uint8_t any=0;
    for (unsigned i=4;i<KEY;i++) {
        if (rec[i]>=(1u<<bpp)) return false;
        any|=rec[i];
    }
    return any!=0;
}
static int compare(const void *a,const void *b) { return memcmp(a,b,KEY); }
static void release(Pack *p) {
    if (p->file) fclose(p->file);
    free(p->index);
    *p=(Pack){0};
}
static bool prepare_buffers(void) {
    if (!cells) cells=calloc(SLOTS,sizeof *cells);
    if (!eb_hd_pixels) eb_hd_pixels=calloc(EB_WIDTH*EB_HEIGHT*64,sizeof *eb_hd_pixels);
    return cells && eb_hd_pixels;
}
static FILE *scratch(void) {
    int fd=eb_pack_scratch();
    if (fd<0) return NULL;
    FILE *f=fdopen(fd,"w+b");
    if (!f) close(fd);
    return f;
}
static HdResult parse(Pack *p,size_t length) {
    FILE *in=p->file;
    uint8_t header[HEADER],bytes[CARD_PIXELS];
    if (fseek(in,0,SEEK_SET)!=0 || fread(header,1,HEADER,in)!=HEADER) return HD_IO;
    unsigned s=header[8], n=le32(header+12);
    bool v2=!memcmp(header,compact_id,8);
    if ((v2 ? (s!=8 || header[9]>1) :
            (memcmp(header,pack_id,8) || (s!=2 && s!=4 && s!=8) || header[9])) ||
        header[10]!=HEADER || header[11] || !n || n>EB_PACK_TILES ||
        le32(header+16)!=length-HEADER || le32(header+24) || le32(header+28)) return HD_INVALID;
    unsigned raw=64*s*s;
    if (v2 ? (length-HEADER<n*(KEY+2+9) || length-HEADER>n*(KEY+2+raw)) :
             length-HEADER!=n*(KEY+raw)) return HD_INVALID;
    p->scale=s;p->count=n;p->compact=v2;p->brush=header[9]!=0;
    p->index=malloc(n*sizeof(Entry));
    if (!p->index) return HD_NO_MEMORY;
    uint32_t crc=~0u,off=HEADER;
    for (unsigned i=0;i<n;i++) {
        Entry *e=p->index+i;
        if (fread(e->key,1,KEY,in)!=KEY || !valid_key(e->key)) return HD_INVALID;
        crc=crc_next(crc,e->key,KEY);
        off+=KEY;
        unsigned size=raw,bpp=e->key[1];
        if (v2) {
            if (fread(bytes,1,2,in)!=2) return HD_INVALID;
            crc=crc_next(crc,bytes,2);
            off+=2;
            size=bytes[0]+256u*bytes[1];
        }
        if (!size || size>raw || off+size>length || fread(bytes,1,size,in)!=size) return HD_INVALID;
        if (size!=raw) {
            if (!unpack(bytes,size,bpp,NULL)) return HD_INVALID;
        } else if (bpp<8) {
            for (unsigned j=0;j<size;j++) if (bytes[j]>=(1u<<bpp)) return HD_INVALID;
        }
        crc=crc_next(crc,bytes,size);
        e->offset=off;e->size=(uint16_t)size;
        off+=size;
    }
    if (off!=length || ~crc!=le32(header+20) || ferror(in)) return HD_INVALID;
    qsort(p->index,n,sizeof(Entry),compare);
    for (unsigned i=1;i<n;i++) if (!compare(p->index+i-1,p->index+i)) return HD_INVALID;
    return prepare_buffers()?HD_OK:HD_NO_MEMORY;
}

HdResult eb_hd_load(const char *path,bool install) {
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NONBLOCK);
    if (fd<0) return errno==ENOENT?HD_MISSING:HD_IO;
    struct stat st;
    if (fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size<HEADER || st.st_size>EB_PACK_LIMIT) {
        close(fd);return HD_INVALID;
    }
    size_t length=(size_t)st.st_size;
    Pack candidate={0};
#ifdef __ANDROID__
    // The system picker has already been streamed to a private temporary
    // file. Installed Android copies are atomically replaced, never edited.
    candidate.file=fdopen(fd,"rb");
    if (!candidate.file) { close(fd);return HD_IO; }
#else
    candidate.file=scratch();
    uint8_t block[65536];
    size_t off=0;
    while (candidate.file && off<length) {
        size_t want=length-off<sizeof block?length-off:sizeof block;
        ssize_t got=read(fd,block,want);
        if (got<0 && errno==EINTR) continue;
        if (got<=0 || fwrite(block,1,(size_t)got,candidate.file)!=(size_t)got) break;
        off+=(size_t)got;
    }
    bool ok=off==length && read(fd,block,1)==0 && fflush(candidate.file)==0;
    close(fd);
    if (!ok) { release(&candidate);return HD_IO; }
#endif
    HdResult result=parse(&candidate,length);
    if (result==HD_OK && install && !eb_store_pack(fileno(candidate.file),length)) result=HD_IO;
    if (result!=HD_OK) { release(&candidate);return result; }
    release(&custom);custom=candidate;
    eb_hd_count=custom.count;eb_custom_scale=custom.scale;
    if (eb_graphics!=EB_POSTCARD) eb_hd_scale=custom.scale;
    memset(tiles,0,sizeof tiles);
    return HD_OK;
}

#include "card_writer.inc"

bool eb_hd_select(EbGraphics mode) {
    if (mode==EB_POSTCARD) {
        if (prepare_card()!=HD_OK) return false;
    } else if (mode!=EB_ORIGINAL && mode!=EB_SMOOTH && (mode!=EB_CUSTOM || !custom.file)) return false;
    if (eb_graphics!=mode) memset(tiles,0,sizeof tiles);
    eb_graphics=mode;
    eb_hd_scale=mode==EB_POSTCARD?8:custom.scale;
    eb_hd_intermediate(false);
    return true;
}
void eb_hd_close(void) {
    eb_hd_select(EB_ORIGINAL);
    release(&custom);release(&card);
    free(cells);free(eb_hd_pixels);
    cells=NULL;eb_hd_pixels=NULL;
    eb_hd_count=eb_hd_scale=eb_custom_scale=eb_postcard_count=0;
    memset(tiles,0,sizeof tiles);
}
bool eb_hd_capture(const char *path) {
    if (dump.file) return false;
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
    if (fd<0) return false;
    uint8_t blank[HEADER]={0};
    dump.file=fdopen(fd,"wb");
    dump.keys=malloc(EB_PACK_TILES*sizeof *dump.keys);
    dump.index=calloc(CAPTURE_BUCKETS,sizeof *dump.index);
    if (!dump.file || !dump.keys || !dump.index || fwrite(blank,1,HEADER,dump.file)!=HEADER) {
        if (dump.file) fclose(dump.file);
        else close(fd);
        free(dump.keys);free(dump.index);
        memset(&dump,0,sizeof dump);
        unlink(path);
        return false;
    }
    dump.crc=~0u;
    eb_hd_collect=true;
    return true;
}

bool eb_hd_finish(unsigned *count, bool *full) {
    if (!dump.file) return false;
    uint8_t header[HEADER]={0};
    memcpy(header,dump_id,8);
    header[10]=HEADER;
    put32(header+12,dump.count);
    put32(header+16,dump.size);
    put32(header+20,~dump.crc);
    bool ok=!dump.failed && !ferror(dump.file) && !fseek(dump.file,0,SEEK_SET) &&
        fwrite(header,1,HEADER,dump.file)==HEADER && !fflush(dump.file) && !fsync(fileno(dump.file));
    if (fclose(dump.file)) ok=false;
    if (count) *count=dump.count;
    if (full) *full=dump.full;
    free(dump.keys);free(dump.index);
    memset(&dump,0,sizeof dump);
    eb_hd_intermediate(false);
    return ok;
}

static void record(const uint8_t key[KEY],const uint16_t *palette) {
    if (dump.full || dump.failed) return;
    uint32_t h=hash_key(key)&(CAPTURE_BUCKETS-1);
    while (dump.index[h]) {
        if (!memcmp(dump.keys[dump.index[h]-1],key,KEY)) return;
        h=(h+1)&(CAPTURE_BUCKETS-1);
    }
    if (dump.count==EB_PACK_TILES) { dump.full=true;return; }
    unsigned colors=1u<<key[1];
    unsigned size=KEY+2*colors;
    uint8_t dst[KEY+2*256];
    memcpy(dst,key,KEY);
    for (unsigned i=0;i<colors;i++) {
        dst[KEY+2*i]=(uint8_t)palette[i];
        dst[KEY+2*i+1]=(uint8_t)(palette[i]>>8);
    }
    if (fwrite(dst,1,size,dump.file)!=size) { dump.failed=true;return; }
    dump.crc=crc_next(dump.crc,dst,size);
    dump.size+=size;
    memcpy(dump.keys[dump.count],key,KEY);
    dump.index[h]=++dump.count;
}

/* In 3x mode only the final picture is presented. The first two ticks
 * still run the native PPU, game and audio, including any tile capture. */
void eb_hd_intermediate(bool skip) {
    eb_hd_collect=dump.file!=NULL || (!skip && (eb_graphics==EB_CUSTOM || eb_graphics==EB_POSTCARD));
}

void eb_hd_begin(void) {
    eb_hd_hits=0;
    if (!++frame) { memset(tiles,0,sizeof tiles);frame=1; }
}

static const uint8_t *resolve(const Pack *pack,uint8_t *out,const uint8_t *key) {
    uint8_t any[KEY];
    const Entry *e=bsearch(key,pack->index,pack->count,sizeof(Entry),compare);
    if (!e) {
        memcpy(any,key,KEY);any[2]=any[3]=255;
        e=bsearch(any,pack->index,pack->count,sizeof(Entry),compare);
    }
    if (!e) {
        if (!pack->brush) return NULL;
        postcard_draw(key+4,key[0],key[1],out);
        return out;
    }
    uint8_t temp[CARD_PIXELS];
    bool compressed=pack->compact && e->size<CARD_PIXELS;
    uint8_t *buf=compressed?temp:out;
    size_t pos=0;
    while (pos<e->size) {
        ssize_t n=pread(fileno(pack->file),buf+pos,e->size-pos,(off_t)(e->offset+pos));
        if (n<0 && errno==EINTR) continue;
        if (n<=0) return NULL;
        pos+=(size_t)n;
    }
    return !compressed || unpack(buf,e->size,key[1],out)?out:NULL;
}

/* Analyze differences once per changed VRAM tile. The composite loop
 * can then skip transparent blocks, repeat scanlines and fill solid
 * blocks exactly, even for imported multicolor 8x textures. */
static const EbHdTile *decode_cell(EbHdTile *cell,const uint8_t *key) {
    const Pack *pack=eb_graphics==EB_POSTCARD?&card:&custom;
    if (!resolve(pack,cell->pixels,key)) return NULL;
    unsigned s=pack->scale,stride=8*s;
    for (unsigned i=0;i<64;i++) {
        const uint8_t *p=cell->pixels+(i/8*stride+i%8)*s;
        unsigned forward=0,reverse=0;
        for (unsigned v=1;v<s;v++,p+=stride) {
            if (memcmp(p,p+stride,s)) {
                forward|=1u<<v;
                reverse|=1u<<(s-v);
            }
        }
        if (!forward && memcmp(p,p+1,s-1)) forward=reverse=1;
        cell->rows[i]=(uint8_t)forward;
        cell->flipped[i]=(uint8_t)reverse;
    }
    return cell;
}

const EbHdTile *eb_hd_tile(unsigned set,unsigned bpp,unsigned slot,
                         const uint8_t *planes,const uint16_t *palette) {
    if (slot>MAX_SLOT || set>4 || (bpp!=2 && bpp!=4 && bpp!=8)) return NULL;
    unsigned cell=set*(MAX_SLOT+1)+slot;
    Tile *t=tiles+cell;
    if (t->frame!=frame || t->planes!=planes || t->bpp!=bpp) {
        uint8_t key[KEY]={set,bpp,slot,slot>>8};
        bool any=decode_tile(key+4,planes,bpp);
        if (any && dump.file!=NULL) record(key,palette);
        t->frame=frame;t->bpp=bpp;t->planes=planes;
        if (memcmp(key,t->key,KEY)) {
            memcpy(t->key,key,KEY);
            t->match=any && eb_hd_active() ? decode_cell(cells+cell,key):NULL;
        }
    }
    if (t->match) eb_hd_hits++;
    return t->match;
}
