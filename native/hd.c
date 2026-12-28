#include "hd.h"
#include "storage.h"
#include "player.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* See docs/TEXTURES.md. Keys include the actual 8x8 indexed pattern. A VRAM
 * address alone goes stale when the game animates or uploads a different map. */
enum { HEADER=32, KEY=68, MAX_TILES=65536, MAX_SLOT=1040, BUCKETS=MAX_TILES*2 };
static const uint8_t pack_id[]="EBHD1\r\n\x1a", dump_id[]="EBTILES1";
EbGraphics eb_graphics;
unsigned eb_hd_count, eb_hd_scale, eb_hd_hits;
uint16_t *eb_hd_pixels;
bool eb_hd_collect;
static uint8_t *pack;
static const uint8_t **sorted;
static struct {
    int fd;
    uint8_t *data;
    uint32_t *index;
    unsigned size, count;
    bool full;
} dump={.fd=-1};
typedef struct {
    const uint8_t *planes, *match;
    unsigned frame, bpp;
} Tile;
static Tile tiles[5][MAX_SLOT+1];
static unsigned frame;

static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static void put32(uint8_t *p, uint32_t n) {
    for (int i=0;i<4;i++,n>>=8) p[i]=(uint8_t)n;
}
static uint32_t crc32_payload(const uint8_t *data, size_t len) {
    uint32_t table[256], c=~0u;
    for (uint32_t i=0;i<256;i++) {
        uint32_t v=i;
        for (int j=0;j<8;j++) v=(v>>1)^((v&1)?0xedb88320u:0);
        table[i]=v;
    }
    for (size_t i=0;i<len;i++) c=table[(uint8_t)(c^data[i])]^(c>>8);
    return ~c;
}

static int compare(const void *a,const void *b) {
    return memcmp(*(const uint8_t *const *)a,*(const uint8_t *const *)b,KEY);
}

static HdResult read_pack(const char *path,uint8_t **out,size_t *length) {
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NONBLOCK);
    if (fd<0) return errno==ENOENT ? HD_MISSING:HD_IO;
    struct stat st;
    HdResult r=HD_INVALID;
    if (fstat(fd,&st)==0 && S_ISREG(st.st_mode) && st.st_size>=HEADER && st.st_size<=EB_PACK_LIMIT) {
        size_t len=(size_t)st.st_size, off=0;
        uint8_t *p=malloc(len);
        if (!p) r=HD_NO_MEMORY;
        else {
            while (off<len) {
                ssize_t n=read(fd,p+off,len-off);
                if (n<0 && errno==EINTR) continue;
                if (n<=0) break;
                off+=(size_t)n;
            }
            uint8_t extra;
            if (off==len && read(fd,&extra,1)==0) {
                *out=p;
                *length=len;
                r=HD_OK;
            } else { free(p);r=HD_IO; }
        }
    }
    close(fd);
    return r;
}

static bool valid_record(const uint8_t *rec, unsigned size) {
    unsigned set=rec[0], bpp=rec[1], slot=rec[2]+256u*rec[3];
    if (set>4 || (set==4 && bpp!=4) || (bpp!=2 && bpp!=4 && bpp!=8) ||
        (slot!=65535 && slot>(set==4 ? 630:MAX_SLOT))) return false;
    uint8_t any=0;
    for (unsigned i=4;i<KEY;i++) any|=rec[i];
    if (!any) return false;
    if (bpp<8) for (unsigned i=4;i<size;i++) if (rec[i]>=(1u<<bpp)) return false;
    return true;
}

/* Parse and allocate a complete candidate before replacing either the active
 * pack or its private on-disk copy. Even a failed live reload keeps playing. */
HdResult eb_hd_load(const char *path, bool install) {
    uint8_t *data=NULL;
    size_t length=0;
    HdResult result=read_pack(path,&data,&length);
    if (result!=HD_OK) return result;
    result=HD_INVALID;
    const uint8_t **records=NULL;
    uint16_t *image=NULL;
    unsigned s=data[8], n=le32(data+12);
    if (memcmp(data,pack_id,8) || (s!=2 && s!=4 && s!=8) || data[9] ||
        data[10]!=HEADER || data[11] || !n || n>MAX_TILES || le32(data+24) || le32(data+28))
        goto fail;
    unsigned step=KEY+64*s*s;
    if (n*step!=length-HEADER || le32(data+16)!=length-HEADER ||
        le32(data+20)!=crc32_payload(data+HEADER,length-HEADER)) goto fail;
    records=malloc(n*sizeof *records);
    if (!records) { result=HD_NO_MEMORY;goto fail; }
    for (unsigned i=0;i<n;i++) {
        records[i]=data+HEADER+i*step;
        if (!valid_record(records[i],step)) goto fail;
    }
    qsort(records,n,sizeof *records,compare);
    for (unsigned i=1;i<n;i++) if (!compare(records+i-1,records+i)) goto fail;
    image=calloc(EB_WIDTH*EB_HEIGHT*s*s,sizeof *image);
    if (!image) { result=HD_NO_MEMORY;goto fail; }
    if (install && !eb_store_pack(data,length)) { result=HD_IO;goto fail; }
    free(pack);free(sorted);free(eb_hd_pixels);
    pack=data;sorted=records;eb_hd_pixels=image;
    eb_hd_count=n;eb_hd_scale=s;
    return HD_OK;
fail:
    free(data);free(records);free(image);
    return result;
}

bool eb_hd_select(EbGraphics mode) {
    if (mode!=EB_ORIGINAL && mode!=EB_SMOOTH && (mode!=EB_CUSTOM || !pack)) return false;
    eb_graphics=mode;
    eb_hd_collect=dump.fd>=0 || mode==EB_CUSTOM;
    return true;
}
void eb_hd_close(void) {
    eb_hd_select(EB_ORIGINAL);
    free(pack);free(sorted);free(eb_hd_pixels);
    pack=NULL;sorted=NULL;eb_hd_pixels=NULL;
    eb_hd_count=eb_hd_scale=0;
}

bool eb_hd_capture(const char *path) {
    if (dump.fd>=0) return false;
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
    if (fd<0) return false;
    dump.data=malloc(EB_PACK_LIMIT);
    dump.index=calloc(BUCKETS,sizeof *dump.index);
    if (!dump.data || !dump.index) {
        free(dump.data);free(dump.index);
        close(fd);unlink(path);
        return false;
    }
    dump.fd=fd;dump.size=HEADER;dump.count=0;dump.full=false;
    eb_hd_collect=true;
    return true;
}

bool eb_hd_finish(unsigned *count, bool *full) {
    if (dump.fd<0) return false;
    uint8_t *p=dump.data;
    memset(p,0,HEADER);
    memcpy(p,dump_id,8);
    p[10]=HEADER;
    put32(p+12,dump.count);
    put32(p+16,dump.size-HEADER);
    put32(p+20,crc32_payload(p+HEADER,dump.size-HEADER));
    size_t off=0;
    while (off<dump.size) {
        ssize_t n=write(dump.fd,p+off,dump.size-off);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) break;
        off+=(size_t)n;
    }
    bool ok=off==dump.size && fsync(dump.fd)==0;
    if (close(dump.fd)) ok=false;
    if (count) *count=dump.count;
    if (full) *full=dump.full;
    free(dump.data);free(dump.index);
    dump.fd=-1;dump.data=NULL;dump.index=NULL;
    eb_hd_collect=eb_graphics==EB_CUSTOM;
    return ok;
}

static void record(const uint8_t key[KEY],const uint16_t *palette) {
    if (dump.full) return;
    uint32_t h=2166136261u;
    for (unsigned i=0;i<KEY;i++) h=(h^key[i])*16777619u;
    h&=BUCKETS-1;
    while (dump.index[h]) {
        if (!memcmp(dump.data+dump.index[h],key,KEY)) return;
        h=(h+1)&(BUCKETS-1);
    }
    unsigned colors=1u<<key[1];
    if (dump.count==MAX_TILES || dump.size+KEY+colors*2>EB_PACK_LIMIT) {
        dump.full=true;
        return;
    }
    dump.index[h]=dump.size;
    uint8_t *dst=dump.data+dump.size;
    memcpy(dst,key,KEY);
    for (unsigned i=0;i<colors;i++) {
        dst[KEY+2*i]=(uint8_t)palette[i];
        dst[KEY+2*i+1]=(uint8_t)(palette[i]>>8);
    }
    dump.size+=KEY+2*colors;dump.count++;
}

void eb_hd_begin(void) {
    eb_hd_hits=0;
    if (!++frame) { memset(tiles,0,sizeof tiles);frame=1; }
}

static const uint8_t *lookup(uint8_t key[KEY]) {
    const uint8_t *k=key;
    for (int attempt=0;attempt<2;attempt++) {
        const uint8_t **r=bsearch(&k,sorted,eb_hd_count,sizeof *sorted,compare);
        if (r) return *r+KEY;
        key[2]=key[3]=255;
    }
    return NULL;
}

const uint8_t *eb_hd_tile(unsigned set, unsigned bpp, unsigned slot,
                         const uint8_t *planes, const uint16_t *palette) {
    if (slot>MAX_SLOT || set>4 || (bpp!=2 && bpp!=4 && bpp!=8)) return NULL;
    Tile *t=&tiles[set][slot];
    if (t->frame!=frame || t->planes!=planes || t->bpp!=bpp) {
        uint8_t key[KEY]={set,bpp,slot,slot>>8};
        uint8_t any=0;
        for (unsigned y=0;y<8;y++) for (unsigned p=0;p<bpp;p++) {
            uint8_t row=planes[y*2+(p/2)*16+(p&1)];
            any|=row;
            for (unsigned x=0;x<8;x++) key[4+y*8+x]|=((row>>(7-x))&1)<<p;
        }
        if (any && dump.fd>=0) record(key,palette);
        t->frame=frame;t->bpp=bpp;t->planes=planes;
        t->match=any && eb_graphics==EB_CUSTOM ? lookup(key):NULL;
    }
    if (t->match) eb_hd_hits++;
    return t->match;
}
