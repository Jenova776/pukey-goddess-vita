/* Reducao de DXT1/DXT5 com media de caixa: ver pk_dxt.h. */
#include "pk_dxt.h"

#include <stdlib.h>
#include <string.h>

static void unpack565(unsigned c, int o[3])
{
    int r = (int)(c >> 11) & 31, g = (int)(c >> 5) & 63, b = (int)c & 31;
    o[0] = r << 3 | r >> 2;
    o[1] = g << 2 | g >> 4;
    o[2] = b << 3 | b >> 2;
}

static unsigned pack565(const int c[3])
{
    return (unsigned)((c[0] * 31 + 127) / 255) << 11 | (unsigned)((c[1] * 63 + 127) / 255) << 5 |
           (unsigned)((c[2] * 31 + 127) / 255);
}

static void color_palette(unsigned c0, unsigned c1, int three, int pal[4][3])
{
    unpack565(c0, pal[0]);
    unpack565(c1, pal[1]);
    for (int c = 0; c < 3; c++) {
        if (three) {
            pal[2][c] = (pal[0][c] + pal[1][c]) / 2;
            pal[3][c] = 0;
        } else {
            pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3;
            pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3;
        }
    }
}

static void alpha_palette(int a0, int a1, int pal[8])
{
    pal[0] = a0;
    pal[1] = a1;
    if (a0 > a1) {
        for (int k = 1; k < 7; k++) pal[k + 1] = ((7 - k) * a0 + k * a1) / 7;
    } else {
        for (int k = 1; k < 5; k++) pal[k + 1] = ((5 - k) * a0 + k * a1) / 5;
        pal[6] = 0;
        pal[7] = 255;
    }
}

void pk_dxt_decode_block(const uint8_t *src, int dxt1, uint8_t rgba[16][4])
{
    const uint8_t *c = dxt1 ? src : src + 8;
    unsigned c0 = c[0] | (unsigned)c[1] << 8, c1 = c[2] | (unsigned)c[3] << 8;
    uint32_t idx = c[4] | (uint32_t)c[5] << 8 | (uint32_t)c[6] << 16 | (uint32_t)c[7] << 24;
    int pal[4][3];
    color_palette(c0, c1, dxt1 && c0 <= c1, pal);
    for (int i = 0; i < 16; i++) {
        const int *p = pal[(idx >> (2 * i)) & 3];
        rgba[i][0] = (uint8_t)p[0];
        rgba[i][1] = (uint8_t)p[1];
        rgba[i][2] = (uint8_t)p[2];
        rgba[i][3] = 255;
    }
    if (dxt1) return;
    int ap[8];
    alpha_palette(src[0], src[1], ap);
    uint64_t bits = 0;
    for (int i = 0; i < 6; i++) bits |= (uint64_t)src[2 + i] << (8 * i);
    for (int i = 0; i < 16; i++) rgba[i][3] = (uint8_t)ap[(bits >> (3 * i)) & 7];
}

static void encode_color(const uint8_t px[16][4], int use_alpha, uint8_t *out)
{
    /* caixa delimitadora dos texels visiveis; a diagonal segue o sinal da covariancia com o canal mais extenso */
    int mn[3] = { 255, 255, 255 }, mx[3] = { 0, 0, 0 }, n = 0, sum[3] = { 0, 0, 0 };
    for (int i = 0; i < 16; i++) {
        if (use_alpha && px[i][3] == 0) continue;
        n++;
        for (int c = 0; c < 3; c++) {
            if (px[i][c] < mn[c]) mn[c] = px[i][c];
            if (px[i][c] > mx[c]) mx[c] = px[i][c];
            sum[c] += px[i][c];
        }
    }
    if (n == 0) { memset(out, 0, 8); return; }
    int ref = 0;
    for (int c = 1; c < 3; c++)
        if (mx[c] - mn[c] > mx[ref] - mn[ref]) ref = c;
    int a[3], b[3];
    for (int c = 0; c < 3; c++) {
        int inset = (mx[c] - mn[c]) / 16;
        a[c] = mx[c] - inset;
        b[c] = mn[c] + inset;
        if (c == ref) continue;
        int cov = 0;
        for (int i = 0; i < 16; i++)
            if (!use_alpha || px[i][3]) cov += (px[i][c] - sum[c] / n) * (px[i][ref] - sum[ref] / n);
        if (cov < 0) { int t = a[c]; a[c] = b[c]; b[c] = t; }
    }
    unsigned c0 = pack565(a), c1 = pack565(b);
    if (c0 < c1) { unsigned t = c0; c0 = c1; c1 = t; }
    uint32_t idx = 0;
    if (c0 != c1) {   /* c0 > c1: modo de 4 cores nos dois formatos */
        int pal[4][3];
        color_palette(c0, c1, 0, pal);
        for (int i = 0; i < 16; i++) {
            int best = 0, bd = 1 << 30;
            for (int k = 0; k < 4; k++) {
                int dr = px[i][0] - pal[k][0], dg = px[i][1] - pal[k][1], db = px[i][2] - pal[k][2];
                int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                if (d < bd) { bd = d; best = k; }
            }
            idx |= (uint32_t)best << (2 * i);
        }
    }
    out[0] = (uint8_t)c0; out[1] = (uint8_t)(c0 >> 8); out[2] = (uint8_t)c1; out[3] = (uint8_t)(c1 >> 8);
    for (int i = 0; i < 4; i++) out[4 + i] = (uint8_t)(idx >> (8 * i));
}

void pk_dxt_encode_block(const uint8_t rgba[16][4], int dxt1, uint8_t *dst)
{
    if (dxt1) { encode_color(rgba, 0, dst); return; }
    int mn = 255, mx = 0, pal[8];
    for (int i = 0; i < 16; i++) {
        if (rgba[i][3] < mn) mn = rgba[i][3];
        if (rgba[i][3] > mx) mx = rgba[i][3];
    }
    dst[0] = (uint8_t)mx;
    dst[1] = (uint8_t)mn;
    uint64_t bits = 0;
    if (mx != mn) {
        alpha_palette(mx, mn, pal);
        for (int i = 0; i < 16; i++) {
            int best = 0, bd = 1 << 30;
            for (int k = 0; k < 8; k++) {
                int d = abs(rgba[i][3] - pal[k]);
                if (d < bd) { bd = d; best = k; }
            }
            bits |= (uint64_t)best << (3 * i);
        }
    }
    for (int i = 0; i < 6; i++) dst[2 + i] = (uint8_t)(bits >> (8 * i));
    encode_color(rgba, 1, dst + 8);
}

int pk_dxt_reduce_factor(int w, int h, int max_dim)
{
    int k = 1;
    while (max_dim > 0 && (w / k > max_dim || h / k > max_dim)) k *= 2;
    return k;
}

uint8_t *pk_dxt_reduce(const uint8_t *src, int w, int h, int dxt1, int k, int *nw, int *nh, size_t *size)
{
    int bs = dxt1 ? 8 : 16, bw = (w + 3) / 4, bh = (h + 3) / 4;
    int nbw = bw / k > 0 ? bw / k : 1, nbh = bh / k > 0 ? bh / k : 1, ow = nbw * 4;
    /* uma linha de blocos de saida por vez: acumulador de 4 linhas de texels (sem descomprimir a imagem toda) */
    uint32_t *acc = (uint32_t *)malloc((size_t)ow * 4 * 5 * sizeof(uint32_t));
    uint8_t *out = (uint8_t *)malloc((size_t)nbw * nbh * bs);
    if (!acc || !out) { free(acc); free(out); return NULL; }
    for (int by = 0; by < nbh; by++) {
        memset(acc, 0, (size_t)ow * 4 * 5 * sizeof(uint32_t));
        for (int sy = by * k; sy < (by + 1) * k && sy < bh; sy++)
            for (int sx = 0; sx < nbw * k && sx < bw; sx++) {
                uint8_t px[16][4];
                pk_dxt_decode_block(src + ((size_t)sy * bw + sx) * bs, dxt1, px);
                for (int i = 0; i < 16; i++) {
                    int x = (sx * 4 + (i & 3)) / k, y = (sy * 4 + (i >> 2)) / k - by * 4;
                    uint32_t *a = acc + ((size_t)y * ow + x) * 5, al = px[i][3];
                    a[0] += px[i][0] * al;
                    a[1] += px[i][1] * al;
                    a[2] += px[i][2] * al;
                    a[3] += al;
                    a[4]++;
                }
            }
        for (int bx = 0; bx < nbw; bx++) {
            uint8_t px[16][4];
            for (int i = 0; i < 16; i++) {
                const uint32_t *a = acc + ((size_t)(i >> 2) * ow + bx * 4 + (i & 3)) * 5;
                for (int c = 0; c < 3; c++) px[i][c] = a[3] ? (uint8_t)((a[c] + a[3] / 2) / a[3]) : 0;
                px[i][3] = a[4] ? (uint8_t)((a[3] + a[4] / 2) / a[4]) : 0;
            }
            pk_dxt_encode_block((const uint8_t (*)[4])px, dxt1, out + ((size_t)by * nbw + bx) * bs);
        }
    }
    free(acc);
    *nw = nbw * 4;
    *nh = nbh * 4;
    *size = (size_t)nbw * nbh * bs;
    return out;
}

uint8_t *pk_bgra_reduce(const uint8_t *src, int w, int h, int max_dim, int *nw, int *nh)
{
    int k = 1;
    while (w / k > max_dim || h / k > max_dim) k++;
    *nw = w / k;
    *nh = h / k;
    uint8_t *rgba = (uint8_t *)malloc((size_t)*nw * *nh * 4);
    if (!rgba) return NULL;
    for (int y = 0; y < *nh; y++)
        for (int x = 0; x < *nw; x++) {
            unsigned acc[4] = { 0, 0, 0, 0 };
            for (int yy = 0; yy < k; yy++)
                for (int xx = 0; xx < k; xx++) {
                    const uint8_t *q = src + (((size_t)(y * k + yy) * w) + (size_t)(x * k + xx)) * 4;
                    acc[0] += q[2]; acc[1] += q[1]; acc[2] += q[0]; acc[3] += q[3];
                }
            uint8_t *o = rgba + ((size_t)y * *nw + x) * 4;
            for (int c = 0; c < 4; c++) o[c] = (uint8_t)(acc[c] / (unsigned)(k * k));
        }
    return rgba;
}
