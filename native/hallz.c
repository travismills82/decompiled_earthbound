/* HALLZ2 encoding for the first-run converter. Match policy and tie order
 * follow BrianPugh/earthbound's ebtools. Only the input cartridge supplies
 * the image data. No precomputed bit streams or patches are needed. */
#include "hallz.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    int heads[2][65536];
    int previous[2][65536];
    uint8_t reverse[256];
} Index;

typedef struct {
    int op, count, length, savings, offset;
} Match;

typedef struct {
    uint8_t *data;
    size_t len, cap;
} Writer;

static int smaller(int x, int y) { return x < y ? x : y; }

static void consider(Match *best, int op, int count, int offset) {
    int length = op == 2 ? count * 2 : count;
    int cost = (op == 1 || op == 3 ? 2 : 3) + (count > 32);
    if (length - cost > best->savings)
        *best = (Match){ op, count, length, length - cost, offset };
}

static void search(Index *idx, Match *best, int op, const uint8_t *data, int pos, int n) {
    int rev = op == 5, back = op == 6;
    int key = rev ? (idx->reverse[data[pos]] << 8) | idx->reverse[data[pos+1]]
                  : (data[pos] << 8) | data[pos+1];
    int depth = rev ? 256 : 512;
    int limit = smaller(n - pos, 1024);
    int max = 0, source = 0;
    for (int p = idx->heads[back][key]; p >= 0 && depth-- > 0; p = idx->previous[back][p]) {
        if (rev && p + 1 >= pos) continue;
        int end = rev ? smaller(limit, pos - p) : limit;
        int k = 0;
        for (; k < end; k++) {
            int off = back ? (p < k ? 0 : p-k) : p+k;
            uint8_t b = data[off];
            if ((rev ? idx->reverse[b] : b) != data[pos+k]) break;
        }
        if (k > max) {
            max = k;
            source = p;
            if (k == limit) break;
        }
    }
    if (max >= 4) consider(best, op, max, source);
}

static int emit(Writer *out, int op, int n, const uint8_t *payload, int count) {
    if (out->len + 1 + (n > 32) + count > out->cap) return 0;
    if (n <= 32) {
        out->data[out->len++] = (uint8_t)(op << 5 | (n-1));
    } else {
        out->data[out->len++] = (uint8_t)(0xe0 | op << 2 | ((n-1) >> 8));
        out->data[out->len++] = (uint8_t)(n-1);
    }
    memcpy(out->data+out->len, payload, count);
    out->len += count;
    return 1;
}

size_t eb_compress(const uint8_t *data, size_t len, uint8_t *out, size_t cap) {
    if (len > 65536 || !cap) return 0;
    Index *idx = malloc(sizeof *idx);
    if (!idx) return 0;
    memset(idx->heads, 0xff, sizeof idx->heads);
    for (int v=0; v<256; ++v) {
        unsigned x=0;
        for (int j=0; j<8; ++j) x = (x<<1) | ((v>>j)&1);
        idx->reverse[v] = (uint8_t)x;
    }
    Writer w = {out,0,cap};
    int pos = 0, literal = 0, n = (int)len;
    size_t result = 0;
    while (pos < n) {
        Match best = {0};
        const uint8_t *d = data+pos;
        int avail = n-pos, length = smaller(avail, 1024), k;
        for (k=1; k<length && d[k] == d[0]; k++) {}
        consider(&best,1,k,0);
        for (k=1; k<length && d[k] == (uint8_t)(d[0]+k); k++) {}
        consider(&best,3,k,0);
        for (k=1; k<1024 && k*2+1<avail && d[k*2]==d[0] && d[k*2+1]==d[1]; k++) {}
        consider(&best,2,k,0);
        if (pos && avail >= 2) {
            search(idx,&best,4,data,pos,n);
            if (best.savings < 8) {
                search(idx,&best,5,data,pos,n);
                search(idx,&best,6,data,pos,n);
            }
        }
        if (best.op) {
            if (pos > literal && !emit(&w,0,pos-literal,data+literal,pos-literal)) goto done;
            uint8_t ref[2] = {(uint8_t)(best.offset>>8), (uint8_t)best.offset};
            if (!emit(&w, best.op, best.count, best.op>=4 ? ref : d,
                      best.op==1 || best.op==3 ? 1 : 2)) goto done;
        }
        int end = pos + (best.op ? best.length : 1);
        for (; pos<end; ++pos) {
            for (int back=0; back<2; back++) {
                int other = pos + (back ? -1 : 1);
                if (other < 0 || other >= n) continue;
                int key = data[pos]<<8 | data[other];
                idx->previous[back][pos] = idx->heads[back][key];
                idx->heads[back][key] = pos;
            }
        }
        if (best.op) literal = pos;
        if (pos-literal == 1024) {
            if (!emit(&w,0,1024,data+literal,1024)) goto done;
            literal = pos;
        }
    }
    if (pos > literal && !emit(&w,0,pos-literal,data+literal,pos-literal)) goto done;
    if (w.len == cap) goto done;
    out[w.len++] = 0xff;
    result = w.len;
done:
    free(idx);
    return result;
}
