/* Conversor de texturas (caminho A), roda no PC sobre a copia do usuario.
 * Para cada UTexture2D em formato que o Vita nao le (BC7, BC5, BC6H, FloatRGBA, R16F), escolhe o maior mip
 * <= max_dim, decodifica (bcdec) e recomprime em DXT1 (opaca) / DXT5 (com alfa), ou G8 (R16F).
 * Saida: data_out/Tex/<caminho do .uasset sem Content/>.pktx, com os niveis fundos juntados por '+' (pk_convpath.h).
 * Lado > MAX_SIDE (textura sem mip menor) e reduzido por media: a GPU do Vita vai ate 4096.
 *
 * Formato .pktx (little-endian):
 *   char magic[4] = "PKTX"; u32 version = 1; u32 format (1 = DXT1, 5 = DXT5, 8 = G8);
 *   u32 width; u32 height; u32 data_size; u8 data[data_size]
 *
 * uso: tex_convert <utoc> <dir_saida> [max_dim=1024] [substring]
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "pk_convpath.h"
#include "pk_iostore.h"
#include "pk_oodle.h"
#include "pk_zen.h"

#define BCDEC_IMPLEMENTATION
#include "../../third_party/bcdec/bcdec.h"

#define PKTX_DXT1 1
#define PKTX_DXT5 5
#define PKTX_G8   8
#define MAX_SIDE  2048

/* reduz pela metade (media 2x2 com a cor ponderada pelo alfa), no lugar; lados arredondados para baixo em multiplo de 4 */
static void half_rgba(uint8_t *p, int *w, int *h)
{
    int nw = (*w / 2) & ~3, nh = (*h / 2) & ~3, sw = *w;
    for (int y = 0; y < nh; y++)
        for (int x = 0; x < nw; x++) {
            unsigned c[3] = { 0, 0, 0 }, u[3] = { 0, 0, 0 }, a = 0;
            for (int k = 0; k < 4; k++) {
                const uint8_t *q = p + ((size_t)(2 * y + (k >> 1)) * sw + 2 * x + (k & 1)) * 4;
                for (int i = 0; i < 3; i++) { c[i] += (unsigned)q[i] * q[3]; u[i] += q[i]; }
                a += q[3];
            }
            uint8_t *o = p + ((size_t)y * nw + x) * 4;
            for (int i = 0; i < 3; i++) o[i] = (uint8_t)(a ? (c[i] + a / 2) / a : (u[i] + 2) / 4);
            o[3] = (uint8_t)((a + 2) / 4);
        }
    *w = nw;
    *h = nh;
}

/* ---------- encoder DXT simples (caixa delimitadora com inset, indices pelo mais proximo) ---------- */
static uint16_t to565(int r, int g, int b) { return (uint16_t)(((r * 31 + 127) / 255) << 11 | ((g * 63 + 127) / 255) << 5 | ((b * 31 + 127) / 255)); }
static void from565(uint16_t c, int *r, int *g, int *b) {
    *r = ((c >> 11) & 31) * 255 / 31; *g = ((c >> 5) & 63) * 255 / 63; *b = (c & 31) * 255 / 31;
}

static void enc_color(const uint8_t px[16][4], uint8_t out[8]) {
    int mn[3] = {255, 255, 255}, mx[3] = {0, 0, 0};
    for (int i = 0; i < 16; i++)
        for (int c = 0; c < 3; c++) { if (px[i][c] < mn[c]) mn[c] = px[i][c]; if (px[i][c] > mx[c]) mx[c] = px[i][c]; }
    for (int c = 0; c < 3; c++) {
        int inset = (mx[c] - mn[c]) / 16;
        mn[c] += inset; mx[c] -= inset;
        if (mn[c] > mx[c]) mn[c] = mx[c];
    }
    uint16_t c0 = to565(mx[0], mx[1], mx[2]), c1 = to565(mn[0], mn[1], mn[2]);
    if (c0 < c1) { uint16_t t = c0; c0 = c1; c1 = t; }
    int pal[4][3];
    from565(c0, &pal[0][0], &pal[0][1], &pal[0][2]);
    from565(c1, &pal[1][0], &pal[1][1], &pal[1][2]);
    for (int c = 0; c < 3; c++) {
        pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3;
        pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3;
    }
    uint32_t idx = 0;
    if (c0 != c1) {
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
    out[4] = (uint8_t)idx; out[5] = (uint8_t)(idx >> 8); out[6] = (uint8_t)(idx >> 16); out[7] = (uint8_t)(idx >> 24);
}

static void enc_alpha(const uint8_t px[16][4], uint8_t out[8]) {
    int mn = 255, mx = 0;
    for (int i = 0; i < 16; i++) { if (px[i][3] < mn) mn = px[i][3]; if (px[i][3] > mx) mx = px[i][3]; }
    out[0] = (uint8_t)mx; out[1] = (uint8_t)mn;
    int pal[8] = { mx, mn };
    for (int k = 1; k < 7; k++) pal[k + 1] = ((7 - k) * mx + k * mn) / 7;
    uint64_t bits = 0;
    if (mx != mn) {
        for (int i = 0; i < 16; i++) {
            int best = 0, bd = 1 << 30;
            for (int k = 0; k < 8; k++) { int d = abs(px[i][3] - pal[k]); if (d < bd) { bd = d; best = k; } }
            bits |= (uint64_t)best << (3 * i);
        }
    }
    for (int i = 0; i < 6; i++) out[2 + i] = (uint8_t)(bits >> (8 * i));
}

/* rgba (w*h*4) -> DXT1/DXT5 */
static uint8_t *encode_dxt(const uint8_t *rgba, int w, int h, int with_alpha, size_t *out_size) {
    int bw = (w + 3) / 4, bh = (h + 3) / 4, bs = with_alpha ? 16 : 8;
    uint8_t *out = (uint8_t *)malloc((size_t)bw * bh * bs);
    uint8_t px[16][4];
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 4; x++) {
                    int sx = bx * 4 + x < w ? bx * 4 + x : w - 1, sy = by * 4 + y < h ? by * 4 + y : h - 1;
                    memcpy(px[y * 4 + x], rgba + ((size_t)sy * w + sx) * 4, 4);
                }
            uint8_t *o = out + ((size_t)by * bw + bx) * bs;
            if (with_alpha) { enc_alpha(px, o); enc_color(px, o + 8); }
            else enc_color(px, o);
        }
    *out_size = (size_t)bw * bh * bs;
    return out;
}

static float half2f(uint16_t h) {
    int e = (h >> 10) & 31, m = h & 1023;
    float v = e == 0 ? m / 16777216.0f : e == 31 ? 65504.0f : ldexpf(1.0f + m / 1024.0f, e - 15);
    return (h & 0x8000) ? -v : v;
}
static uint8_t f2u8(float f) { f = f < 0 ? 0 : f > 1 ? 1 : f; return (uint8_t)(powf(f, 1.0f / 2.2f) * 255.0f + 0.5f); }
static uint8_t lin2u8(float f) { f = f < 0 ? 0 : f > 1 ? 1 : f; return (uint8_t)(f * 255.0f + 0.5f); }

/* decodifica o mip para RGBA8. Retorna NULL se formato nao suportado. */
static uint8_t *decode_rgba(const char *fmt, const uint8_t *src, int w, int h) {
    uint8_t *rgba = (uint8_t *)calloc((size_t)w * h, 4);
    int bw = (w + 3) / 4, bh = (h + 3) / 4;
    uint8_t blk[4 * 4 * 4];
    float fblk[4 * 4 * 3];
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            const uint8_t *b = src + ((size_t)by * bw + bx) * 16;
            if (!strcmp(fmt, "PF_BC7")) bcdec_bc7(b, blk, 16);
            else if (!strcmp(fmt, "PF_BC5")) {
                uint8_t rg[4 * 4 * 2];
                bcdec_bc5(b, rg, 8);
                for (int i = 0; i < 16; i++) {
                    float nx = rg[2 * i] / 127.5f - 1.0f, ny = rg[2 * i + 1] / 127.5f - 1.0f;
                    float nz = 1.0f - nx * nx - ny * ny;
                    blk[4 * i] = rg[2 * i]; blk[4 * i + 1] = rg[2 * i + 1];
                    blk[4 * i + 2] = (uint8_t)((sqrtf(nz > 0 ? nz : 0) * 0.5f + 0.5f) * 255.0f);
                    blk[4 * i + 3] = 255;
                }
            } else if (!strcmp(fmt, "PF_BC6H")) {
                bcdec_bc6h_float(b, fblk, 12, 0);
                for (int i = 0; i < 16; i++) {
                    for (int c = 0; c < 3; c++) blk[4 * i + c] = f2u8(fblk[3 * i + c]);
                    blk[4 * i + 3] = 255;
                }
            } else { free(rgba); return NULL; }
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 4; x++) {
                    int px = bx * 4 + x, py = by * 4 + y;
                    if (px < w && py < h) memcpy(rgba + ((size_t)py * w + px) * 4, blk + (y * 4 + x) * 4, 4);
                }
        }
    return rgba;
}

static void mkdirs(const char *path) {
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 3; *p; p++)
        if (*p == '/' || *p == '\\') { char c = *p; *p = 0; mkdir(tmp); *p = c; }
}

/* os nomes do jogo sao UTF-8 e um deles tem kana; o fopen do Windows usa a pagina de codigo local e trocaria o nome */
static FILE *open_utf8(const char *path)
{
#ifdef _WIN32
    wchar_t w[1024];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024)) return NULL;
    return _wfopen(w, L"wb");
#else
    return fopen(path, "wb");
#endif
}

static int write_pktx(const char *path, uint32_t fmt, int w, int h, const uint8_t *data, size_t size) {
    mkdirs(path);
    FILE *f = open_utf8(path);
    if (!f) return -1;
    uint32_t hdr[6] = { 0x58544B50u /* "PKTX" */, 1, fmt, (uint32_t)w, (uint32_t)h, (uint32_t)size };
    int ok = fwrite(hdr, 4, 6, f) == 6 && fwrite(data, 1, size, f) == size;
    return fclose(f) == 0 && ok ? 0 : -1;   /* disco cheio conta como falha */
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: tex_convert <utoc> <output folder> [max_dim] [substring]\n"); return 2; }
    int max_dim = argc > 3 ? atoi(argv[3]) : 1024;
    const char *only = argc > 4 ? argv[4] : NULL;
    PkIoStore ios;
    if (pk_ios_open(&ios, argv[1]) != 0) return 1;
    uint32_t conv = 0, skipped_native = 0, fails = 0;
    size_t total = 0;
    for (uint32_t i = 0; i < ios.file_count; i++) {
        const char *p = ios.files[i].path;
        size_t pl = strlen(p);
        if (pl < 7 || strcmp(p + pl - 7, ".uasset") != 0 || (only && !strstr(p, only))) continue;
        uint8_t *buf; size_t n;
        if (pk_ios_read_all(&ios, ios.files[i].toc_index, &buf, &n) != 0) continue;
        PkZenPackage z;
        PkTexInfo t;
        if (pk_zen_parse(&z, buf, n) != 0 || z.export_count < 1 || pk_zen_texture_info(&z, 0, &t) != 0) {
            pk_zen_free(&z); free(buf); continue;
        }
        const char *f = t.pixel_format;
        int is16f = !strcmp(f, "PF_FloatRGBA"), isr16 = !strcmp(f, "PF_R16F");
        if (strcmp(f, "PF_BC7") && strcmp(f, "PF_BC5") && strcmp(f, "PF_BC6H") && !is16f && !isr16) {
            skipped_native++; pk_zen_free(&z); free(buf); continue;
        }
        int m = 0;
        while (m + 1 < t.mip_count && (t.mips[m].w > max_dim || t.mips[m].h > max_dim)) m++;
        const PkTexMip *mp = &t.mips[m];
        uint8_t *src = (uint8_t *)malloc((size_t)mp->size + PK_OODLE_SAFE_SPACE);
        int ok = 0;
        if (mp->inline_offset >= 0) { memcpy(src, buf + mp->inline_offset, (size_t)mp->size); ok = 1; }
        else {
            char ub[600];
            snprintf(ub, sizeof(ub), "%.*s.ubulk", (int)(pl - 7), p);
            int bi = pk_ios_find(&ios, ub);
            ok = bi >= 0 && pk_ios_read(&ios, (uint32_t)bi, (uint64_t)mp->bulk_offset, src, (size_t)mp->size) == 0;
        }
        /* caminho de saida: tira "PUKEY_GODDESS_SHOT_TRICK/Content/" */
        const char *rel = strstr(p, "/Content/");
        rel = rel ? rel + 9 : p;
        char cr[600], out[1024];
        pk_conv_tex_rel(rel, cr, sizeof(cr));
        snprintf(out, sizeof(out), "%s/Tex/%s", argv[2], cr);
        int ow = mp->w, oh = mp->h;
        if (ok) {
            uint8_t *data = NULL; size_t ds = 0; uint32_t fmt = 0;
            if (isr16) {
                data = (uint8_t *)malloc((size_t)mp->w * mp->h); ds = (size_t)mp->w * mp->h; fmt = PKTX_G8;
                for (size_t k = 0; k < ds; k++) data[k] = lin2u8(half2f((uint16_t)(src[2 * k] | src[2 * k + 1] << 8)));
            } else {
                uint8_t *rgba;
                if (is16f) {
                    rgba = (uint8_t *)malloc((size_t)mp->w * mp->h * 4);
                    for (size_t k = 0; k < (size_t)mp->w * mp->h * 4; k++) {
                        float v = half2f((uint16_t)(src[2 * k] | src[2 * k + 1] << 8));
                        rgba[k] = (k & 3) == 3 ? lin2u8(v) : f2u8(v);
                    }
                } else rgba = decode_rgba(f, src, mp->w, mp->h);
                if (rgba) {
                    int alpha = 0;
                    for (size_t k = 3; k < (size_t)mp->w * mp->h * 4; k += 4) if (rgba[k] != 255) { alpha = 1; break; }
                    while (ow > MAX_SIDE || oh > MAX_SIDE) half_rgba(rgba, &ow, &oh);
                    data = encode_dxt(rgba, ow, oh, alpha, &ds);
                    fmt = alpha ? PKTX_DXT5 : PKTX_DXT1;
                    free(rgba);
                }
            }
            if (data && write_pktx(out, fmt, ow, oh, data, ds) == 0) { conv++; total += ds + 24; }
            else { fails++; printf("could not convert or write: %s (%s)\n", p, f); }
            free(data);
        } else { fails++; printf("could not read the mip: %s\n", p); }
        free(src);
        pk_zen_free(&z);
        free(buf);
    }
    printf("converted=%u native(skipped)=%u failed=%u total=%.1f MB (max_dim=%d)\n",
           conv, skipped_native, fails, total / 1048576.0, max_dim);
    pk_ios_close(&ios);
    return fails ? 1 : 0;
}
