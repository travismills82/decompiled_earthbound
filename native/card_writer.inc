/* Local, deterministic EBHD2 authoring. The file uses the same keys as
 * user packs. No cartridge-derived patterns are embedded in the player. */
typedef struct {
    uint8_t key[KEY];
    bool used;
} Seen;
typedef struct {
    FILE *file;
    Seen *keys;
    uint32_t crc,bytes,count;
} Builder;

static unsigned pack_rows(const uint8_t *tile,uint8_t *out) {
    memset(out,0,8);
    unsigned pos=8;
    for (unsigned y=0;y<64;y++,tile+=64) {
        if (y && !memcmp(tile,tile-64,64)) continue;
        out[y/8]|=1u<<(y%8);
        for (unsigned x=0;x<64;) {
            unsigned n=1;
            while (x+n<64 && n<16 && tile[x+n]==tile[x]) n++;
            if (pos==CARD_PIXELS) return CARD_PIXELS;
            out[pos++]=(uint8_t)(((n-1)<<4)|tile[x]);
            x+=n;
        }
    }
    return pos;
}
static bool emit_tile(unsigned layer,unsigned family,unsigned bank,unsigned slot,
                      const uint8_t *planes,void *arg) {
    Builder *b=arg;
    uint8_t key[KEY]={layer,4,255,255};
    if (!decode_tile(key+4,planes,4)) return true;
    unsigned i=hash_key(key)&(BUCKETS-1);
    while (b->keys[i].used) {
        if (!memcmp(b->keys[i].key,key,KEY)) return true;
        i=(i+1)&(BUCKETS-1);
    }
    if (b->count>=BUCKETS/2) return false;
    memcpy(b->keys[i].key,key,KEY);b->keys[i].used=true;
    uint8_t tile[CARD_PIXELS],buf[KEY+2+CARD_PIXELS];
    postcard_draw(key+4,layer,4,tile);
    postcard_detail(family,bank,slot,key+4,tile);
    memcpy(buf,key,KEY);
    unsigned size=pack_rows(tile,buf+KEY+2);
    if (size==CARD_PIXELS) memcpy(buf+KEY+2,tile,size);
    buf[KEY]=(uint8_t)size;buf[KEY+1]=(uint8_t)(size>>8);
    unsigned n=KEY+2+size;
    if (fwrite(buf,1,n,b->file)!=n) return false;
    b->crc=crc_next(b->crc,buf,n);b->bytes+=n;b->count++;
    return true;
}
static HdResult prepare_card(void) {
    if (card.file) return HD_OK;
    if (eb_cache()!=EB_OK) return HD_MISSING;
    Builder b={.file=scratch(),.crc=~0u};
    if (!b.file) return HD_IO;
    b.keys=calloc(BUCKETS,sizeof *b.keys);
    if (!b.keys) { fclose(b.file);return HD_NO_MEMORY; }
    uint8_t header[HEADER]={0};
    bool ok=fwrite(header,1,HEADER,b.file)==HEADER && postcard_tiles(emit_tile,&b);
    free(b.keys);
    memcpy(header,compact_id,8);
    header[8]=8;header[9]=1;header[10]=HEADER;
    put32(header+12,b.count);put32(header+16,b.bytes);put32(header+20,~b.crc);
    if (!ok || fseek(b.file,0,SEEK_SET) || fwrite(header,1,HEADER,b.file)!=HEADER ||
        fflush(b.file)) { fclose(b.file);return HD_IO; }
    Pack p={.file=b.file};
    HdResult result=parse(&p,b.bytes+HEADER);
    if (result!=HD_OK) { release(&p);return result; }
    card=p;eb_postcard_count=p.count;
    return HD_OK;
}

HdResult eb_postcard_export(const char *path) {
    HdResult result=prepare_card();
    if (result!=HD_OK) return result;
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return HD_IO;
    uint8_t buf[32768];
    FILE *src=card.file;
    bool ok=fseek(src,0,SEEK_SET)==0;
    while (ok) {
        size_t n=fread(buf,1,sizeof buf,src);
        if (!n) break;
        for (size_t pos=0;pos<n;) {
            ssize_t wrote=write(fd,buf+pos,n-pos);
            if (wrote<0 && errno==EINTR) continue;
            if (wrote<=0) { ok=false;break; }
            pos+=(size_t)wrote;
        }
    }
    ok=ok && feof(src) && !ferror(src) && fsync(fd)==0;
    if (close(fd)) ok=false;
    if (!ok) unlink(path);
    return ok?HD_OK:HD_IO;
}
