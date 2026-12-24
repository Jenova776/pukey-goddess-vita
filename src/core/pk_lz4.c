/* LZ4 em bloco: ver pk_lz4.h */
#include "pk_lz4.h"

#include <stdlib.h>
#include <string.h>

int pk_lz4_decode(const uint8_t *s, size_t sn, uint8_t *dst, size_t dn)
{
    const uint8_t *const se = s + sn;
    uint8_t *d = dst, *const de = dst + dn;
    while (s < se) {
        const unsigned tk = *s++;
        size_t lit = tk >> 4, len = tk & 15;
        if (lit == 15) {
            unsigned b;
            do {
                if (s >= se) return -1;
                lit += b = *s++;
            } while (b == 255);
        }
        if (lit > (size_t)(se - s) || lit > (size_t)(de - d)) return -2;
        memcpy(d, s, lit);
        d += lit;
        s += lit;
        if (s == se) break;   /* a ultima sequencia so tem literais */
        if (se - s < 2) return -3;
        const size_t off = s[0] | (size_t)s[1] << 8;
        s += 2;
        if (len == 15) {
            unsigned b;
            do {
                if (s >= se) return -4;
                len += b = *s++;
            } while (b == 255);
        }
        len += 4;
        if (!off || off > (size_t)(d - dst) || len > (size_t)(de - d)) return -5;
        const uint8_t *m = d - off;
        if (off >= len) { memcpy(d, m, len); d += len; }
        else {   /* repeticao: dobra o pedaco ja pronto a cada copia */
            uint8_t *const base = d;
            size_t have = off, left = len;
            while (left) {
                const size_t n = left < have ? left : have;
                memcpy(d, m, n);
                d += n;
                left -= n;
                have = (size_t)(d - base) + off;
            }
        }
    }
    return d == de ? 0 : -6;
}

#define HB 16
#define TRY 96
static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint32_t hash4(const uint8_t *p) { return (rd32(p) * 2654435761u) >> (32 - HB); }

static uint8_t *put_len(uint8_t *d, size_t v)
{
    for (; v >= 255; v -= 255) *d++ = 255;
    *d++ = (uint8_t)v;
    return d;
}

static size_t find(const uint8_t *src, size_t i, size_t end, const int32_t *head, const int32_t *prev, size_t *at)
{
    size_t best = 0;
    int k = 0;
    for (int32_t c = head[hash4(src + i)]; c >= 0 && i - (size_t)c <= 65535 && k < TRY; c = prev[c], k++) {
        if (i + best < end && src[(size_t)c + best] != src[i + best]) continue;
        size_t l = 0;
        while (i + l < end && src[(size_t)c + l] == src[i + l]) l++;
        if (l > best) { best = l; *at = (size_t)c; if (l > 4096) break; }
    }
    return best;
}

size_t pk_lz4_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap)
{
    int32_t *head = malloc(sizeof(int32_t) << HB), *prev = malloc((n + 1) * sizeof(int32_t));
    size_t i = 0, anchor = 0, out = 0;
    uint8_t *d = dst;
    if (!head || !prev) goto end;
    memset(head, -1, sizeof(int32_t) << HB);
#define ADD(p) do { uint32_t h_ = hash4(src + (p)); prev[p] = head[h_]; head[h_] = (int32_t)(p); } while (0)
    /* regras do formato: os ultimos 5 bytes sao literais e nenhuma copia comeca nos ultimos 12 */
    while (n >= 13 && i + 12 < n) {
        size_t at = 0, l = find(src, i, n - 5, head, prev, &at);
        ADD(i);
        if (l < 4) { i++; continue; }
        while (i + 13 < n) {   /* se a copia que comeca 1 byte depois e maior, vale mais um literal */
            size_t a2 = 0, l2 = find(src, i + 1, n - 5, head, prev, &a2);
            if (l2 <= l) break;
            i++;
            ADD(i);
            l = l2;
            at = a2;
        }
        const size_t lit = i - anchor;
        if ((size_t)(d - dst) + lit + lit / 255 + l / 255 + 16 > cap) goto end;
        *d++ = (uint8_t)((lit < 15 ? lit : 15) << 4 | (l - 4 < 15 ? l - 4 : 15));
        if (lit >= 15) d = put_len(d, lit - 15);
        memcpy(d, src + anchor, lit);
        d += lit;
        *d++ = (uint8_t)(i - at);
        *d++ = (uint8_t)((i - at) >> 8);
        if (l - 4 >= 15) d = put_len(d, l - 4 - 15);
        for (size_t k = 1; k < l; k++) if (i + k + 4 <= n) ADD(i + k);
        i += l;
        anchor = i;
    }
    const size_t lit = n - anchor;
    if ((size_t)(d - dst) + lit + lit / 255 + 16 > cap) goto end;
    *d++ = (uint8_t)((lit < 15 ? lit : 15) << 4);
    if (lit >= 15) d = put_len(d, lit - 15);
    memcpy(d, src + anchor, lit);
    d += lit;
    out = (size_t)(d - dst);
end:
    free(head);
    free(prev);
    return out;
}
