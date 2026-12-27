#include "import.h"
#include "hallz.h"
#include "core/decomp.h"
#include "sha-256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Alignas(64) uint8_t eb_data[PACK_BYTES];
typedef struct { uint32_t a, b; } Pair;
typedef struct { uint16_t offset, format; } Field;
typedef struct {
    enum { COPY, UNPACK, REPACK, BUNDLE, TEXT, FIELDS, INLINE, EDGES } kind;
    uint32_t src, bytes, dst, size, start, aux;
} Rule;
#include "conversion.inc"
#define COUNT(a) (sizeof(a)/sizeof(*(a)))
_Static_assert(COUNT(rules) == RESOURCE_COUNT, "registry mismatch");

const char *eb_message(EbResult status) {
    switch (status) {
        case EB_OK: return "Cartridge verified";
        case EB_INVALID_SIZE: return "Choose an uncompressed US EarthBound .smc or .sfc file (3 MiB).";
        case EB_WRONG_IMAGE: return "This file doesn't match the unmodified US EarthBound cartridge.";
        case EB_CONVERSION_FAILED: return "The converted data did not pass verification.";
        case EB_CANNOT_OPEN: return "Couldn't read the selected file.";
        case EB_CANNOT_WRITE: return "Couldn't save the game data. Check free space and folder access.";
        case EB_NO_MEMORY: return "Not enough memory to load the game.";
        case EB_NO_CACHE: return "Choose your US cartridge to begin.";
        case EB_BAD_CACHE: return "Game data needs to be imported again. Your saves are separate.";
    }
    return "Unknown import error";
}

void eb_hash(const void *bytes, size_t size, char result[65]) {
    static const char digits[] = "0123456789abcdef";
    uint8_t hash[32];
    calc_sha_256(hash,bytes,size);
    for (int i=0; i<32; i++) {
        result[2*i] = digits[hash[i]>>4];
        result[2*i+1] = digits[hash[i]&15];
    }
    result[64] = 0;
}

static uint32_t read24(const uint8_t *p) {
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16;
}

static void put16(uint8_t *p, unsigned value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value>>8);
}

static uint32_t relocate(uint32_t address) {
    size_t lo=0, hi=COUNT(text_labels);
    while (lo<hi) {
        size_t mid = (lo+hi)/2;
        if (text_labels[mid].a < address) lo = mid+1;
        else hi = mid;
    }
    if (lo == COUNT(text_labels) || text_labels[lo].a != address) return UINT32_MAX;
    return text_labels[lo].b;
}

/* Expand original text fragments in the order required by the native VM.
 * Each field is resolved against the same labels used by gameplay logic. */
static bool dialogue(const uint8_t *rom, uint8_t *out, size_t length) {
    size_t dst = 0;
    for (size_t span=0; span+1<COUNT(text_spans); ++span) {
        size_t src = text_spans[span].a;
        for (size_t i=text_spans[span].b; i<text_spans[span+1].b; ++i) {
            unsigned n = text_ops[i] >> 2;
            if (src+n > ROM_BYTES || dst+n > length) return false;
            memcpy(out+dst, rom+src, n);
            src += n;
            dst += n;
            switch (text_ops[i]&3) {
            case 1: {
                if (src+2>ROM_BYTES || rom[src]<21 || rom[src]>23) return false;
                unsigned idx = (rom[src]-21)*256 + rom[src+1];
                unsigned pos = read24(rom+DICTIONARY_OFFSET+4*idx)-0xc00000;
                if (pos>=ROM_BYTES) return false;
                while (pos<ROM_BYTES && rom[pos]) {
                    if (dst>=length) return false;
                    out[dst++] = rom[pos++];
                }
                src += 2;
                break;
            }
            case 2: {
                if (src+4>ROM_BYTES || dst+4>length) return false;
                unsigned target = relocate(read24(rom+src));
                if (target == UINT32_MAX) return false;
                put16(out+dst,target);
                put16(out+dst+2,target>>16);
                src += 4;
                dst += 4;
                break;
            }
            case 3:
                if (src>=ROM_BYTES || dst>=length) return false;
                out[dst++] = rom[src++] == 141 ? 171 : 173;
                break;
            }
        }
    }
    return dst == length;
}

static bool convert_fields(uint8_t *out, const Rule *r) {
    for (size_t i=r->start; i<r->start+r->aux; ++i) {
        unsigned fmt = fields[i].format;
        if (fields[i].offset + (fmt==2 ? 3u : 4u) > r->size) return false;
        uint8_t *ptr = out + fields[i].offset;
        /* The C3 event VM stores addresses as bank, zero, lo, hi. Timed
         * deliveries use 24-bit pointers. Inline strings use flat offsets. */
        if (fmt==1) {
            unsigned to = relocate(((unsigned)ptr[0]<<16) | (unsigned)ptr[3]<<8 | ptr[2]);
            if (to==UINT32_MAX) return false;
            ptr[0] = (uint8_t)(to>>16);
            put16(ptr+2,to);
        } else {
            unsigned to = fmt>=3 ? fmt-3 : relocate(read24(ptr));
            if (to==UINT32_MAX) return false;
            put16(ptr,to);
            ptr[2] = (uint8_t)(to>>16);
            if (fmt!=2) ptr[3] = 0;
        }
    }
    return true;
}

static bool bundle(uint8_t *out, size_t cap, const uint8_t *raw, size_t len) {
    /* Recompress PSI animation frames in independently decodable groups of eight. */
    size_t groups = (len+8191)/8192;
    size_t head = 4 + (groups+1)*2;
    if (head>cap || len%1024 || len/1024>255) return false;
    out[0]=8;
    out[1]=(uint8_t)(len/1024);
    put16(out+2,(unsigned)groups);
    size_t pos=0;
    for (size_t i=0; i<groups; ++i) {
        put16(out+4+2*i,(unsigned)pos);
        size_t left = len-i*8192;
        size_t n = eb_compress(raw+i*8192, left<8192 ? left : 8192, out+head+pos, cap-head-pos);
        if (!n || pos+n>65535) return false;
        pos += n;
    }
    put16(out+4+groups*2,(unsigned)pos);
    return head+pos==cap;
}

static bool convert_resource(const Rule *r, const uint8_t *rom, uint8_t *base, uint8_t *scratch) {
    if (r->bytes>ROM_BYTES || r->src>ROM_BYTES-r->bytes ||
        r->size>PACK_BYTES || r->dst>PACK_BYTES-r->size) return false;
    uint8_t *out = base+r->dst;
    const uint8_t *src = rom+r->src;
    switch (r->kind) {
    case COPY:
    case FIELDS:
        if (r->size!=r->bytes) return false;
        memcpy(out,src,r->size);
        return r->kind == COPY || convert_fields(out,r);
    case UNPACK:
        return decomp(src,r->bytes,out,r->size) == r->size;
    case REPACK:
    case BUNDLE:
        if (r->aux>65536 || decomp(src,r->bytes,scratch,r->aux)!=r->aux) return false;
        if (r->kind==REPACK) return eb_compress(scratch,r->aux,out,r->size)==r->size;
        return bundle(out,r->size,scratch,r->aux);
    case TEXT:
        return dialogue(rom,out,r->size);
    case INLINE: {
        size_t used = 0;
        for (size_t i=0; i<COUNT(inline_spans); ++i) {
            Pair s=inline_spans[i];
            if (used+s.b>r->size || TEXT_BASE+s.a+s.b>r->dst) return false;
            memcpy(out+used, base+TEXT_BASE+s.a, s.b);
            used += s.b;
        }
        return used==r->size;
    }
    case EDGES:
        if (r->size!=sizeof wide_edges) return false;
        memcpy(out,wide_edges,sizeof wide_edges);
        return true;
    }
    return false;
}

EbResult eb_convert(const uint8_t *bytes, size_t size, uint8_t *out) {
    if (size!=ROM_BYTES && size!=ROM_BYTES+512) return EB_INVALID_SIZE;
    const uint8_t *rom = bytes + (size-ROM_BYTES);
    char hash[65];
    eb_hash(rom,ROM_BYTES,hash);
    if (strcmp(hash,ROM_SHA)) return EB_WRONG_IMAGE;
    /* No cartridge offset is followed until the complete image is verified. */
    uint8_t *scratch = malloc(65536);
    if (!scratch) return EB_NO_MEMORY;
    memset(out,0,PACK_BYTES);
    for (size_t i=0; i<COUNT(rules); ++i) {
        if (!convert_resource(&rules[i],rom,out,scratch)) {
            fprintf(stderr,"EarthBound import failed at resource %zu\n",i);
            free(scratch);
            return EB_CONVERSION_FAILED;
        }
    }
    free(scratch);
    eb_hash(out,PACK_BYTES,hash);
    return strcmp(hash,PACK_SHA) ? EB_CONVERSION_FAILED : EB_OK;
}
