#include "pk_lookdata.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_file.h"
#include "pk_oodle.h"
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#else
#define pk_logf(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define TEXDIR "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Art/PostProcess/LevelLook/Textures/T_LevelLook_"

uint8_t *pk_texture_read_raw(PkIoStore *ios, const char *path, int *w, int *h, char *fmt, size_t fmt_len)
{
    int idx = pk_ios_find(ios, path);
    uint8_t *pkg = NULL, *raw = NULL;
    size_t size = 0;
    PkZenPackage z;
    PkTexInfo t;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &pkg, &size) != 0) { pk_logf("[TEX] nao li %s", path); return NULL; }
    if (pk_zen_parse(&z, pkg, size) != 0) { free(pkg); return NULL; }
    if (pk_zen_texture_info(&z, 0, &t) == 0 && (raw = malloc((size_t)t.mips[0].size + PK_OODLE_SAFE_SPACE)) != NULL) {
        const PkTexMip *m = &t.mips[0];
        int ok = 1;
        if (m->inline_offset >= 0) memcpy(raw, pkg + m->inline_offset, (size_t)m->size);
        else {
            char ub[512];
            snprintf(ub, sizeof(ub), "%.*s.ubulk", (int)(strlen(path) - 7), path);
            int bi = pk_ios_find(ios, ub);
            ok = bi >= 0 && pk_ios_read(ios, (uint32_t)bi, (uint64_t)m->bulk_offset, raw, (size_t)m->size) == 0;
        }
        if (ok) {
            *w = m->w;
            *h = m->h;
            snprintf(fmt, fmt_len, "%s", t.pixel_format);
        } else { free(raw); raw = NULL; }
    }
    if (!raw) pk_logf("[TEX] %s: nivel 0 ilegivel", path);
    pk_zen_free(&z);
    free(pkg);
    return raw;
}

/* leitura trilinear do cubo 64^3 (fatias de 64x64 em 8x8, 512x512 BGRA); v em 0..1 */
static void cube_read(const uint8_t *d, const float v[3], float o[3])
{
    int i[3];
    float f[3];
    for (int c = 0; c < 3; c++) {
        float x = fminf(fmaxf(v[c], 0.0f), 1.0f) * 63.0f;
        i[c] = x >= 62.0f ? 62 : (int)x;
        f[c] = x - (float)i[c];
    }
    o[0] = o[1] = o[2] = 0.0f;
    for (int k = 0; k < 8; k++) {
        float w = (k & 1 ? f[0] : 1.0f - f[0]) * (k & 2 ? f[1] : 1.0f - f[1]) * (k & 4 ? f[2] : 1.0f - f[2]);
        if (w <= 0.0f) continue;
        int r = i[0] + (k & 1), g = i[1] + (k >> 1 & 1), b = i[2] + (k >> 2);
        const uint8_t *s = d + (((b >> 3) * 64 + g) * 512 + (b & 7) * 64 + r) * 4;
        o[0] += (float)s[2] * w;
        o[1] += (float)s[1] * w;
        o[2] += (float)s[0] * w;
    }
}

/* curva em 14 niveis do material L4 (entrada ja com o ganho 1,1) */
static float curve14(float x)
{
#define ST(a, b) fminf(fmaxf((h - (a)) * (b), 0.0f), 1.0f)
    float h = fminf(x, 1.0f) * 255.0f;
    h = floorf(63.0f * ST(33.0f, 0.055556f) - 5.0f * ST(51.0f, 0.022222f) + 70.0f * ST(96.0f, 0.032258f) + 70.0f * ST(127.0f, 0.015873f) +
               57.0f * fmaxf((h - 190.0f) * 0.015385f, 0.0f));
#undef ST
    return fminf(floorf(fminf(h * 0.003922f, 1.0f) * 14.0f), 13.0f) / 13.0f;
}

/* cor de saida do nivel para a entrada x (formulas no comentario do passe final) */
static void grade(const uint8_t *d, int level, int mode, int fam, const float x[3], float o[3])
{
    float v[3] = { x[0], x[1], x[2] };
    if (level == 4 && fam) {   /* FamOriginalGrade: x (1,12, 0,96, 1,12), saturacao 0,9 */
        for (int c = 0; c < 3; c++) v[c] = fminf(v[c] * (c == 1 ? 0.96f : 1.12f), 1.0f);
        float l = v[0] * 0.2126f + v[1] * 0.7152f + v[2] * 0.0722f;
        for (int c = 0; c < 3; c++) o[c] = (l + (v[c] - l) * 0.9f) * 255.0f;
        return;
    }
    if (level == 2 && mode == 1) {
        float l = v[0] * 0.3f + v[1] * 0.59f + v[2] * 0.11f;
        for (int c = 0; c < 3; c++) v[c] += (l - v[c]) * 0.14902f;
    }
    if (level == 3 && fam) for (int c = 0; c < 3; c++) v[c] *= 1.05f;
    if (level == 4) for (int c = 0; c < 3; c++) v[c] = curve14(v[c] * 1.1f);
    cube_read(d, v, o);
    if (level != 4 && mode != 1 && !fam)   /* LutMix 0,6 na busca */
        for (int c = 0; c < 3; c++) o[c] = x[c] * 255.0f + (o[c] - x[c] * 255.0f) * 0.6f;
}

/* As fatias pares caem quase nos pontos do cubo; as 128 saem de 64 calculadas (media linear), menos no L4 (curva em degraus) */
static uint8_t *make_lut(PkIoStore *ios, int level, int mode)
{
    uint8_t *strip = malloc(4096 * 256 * 4);
    float *cube = malloc(64 * 64 * 64 * 3 * sizeof(float));
    int ok = strip && cube;
    for (int k = 0; k < 2 && ok; k++) {
        char p[200], fmt[32];
        int w = 0, h = 0;
        snprintf(p, sizeof(p), TEXDIR "LUT_L%d_%s.uasset", level, k ? "Fam" : "BG");
        uint8_t *d = pk_texture_read_raw(ios, p, &w, &h, fmt, sizeof(fmt));
        ok = d && w == 512 && h == 512 && !strcmp(fmt, "PF_B8G8R8A8");
        for (int b = 0; b < 64 && ok && level != 4; b++)
            for (int g = 0; g < 64; g++)
                for (int r = 0; r < 64; r++)
                    grade(d, level, mode, k, (float[3]){ (float)r / 63.0f, (float)g / 63.0f, (float)b / 63.0f }, cube + ((b * 64 + g) * 64 + r) * 3);
        for (int b = 0; b < 128 && ok; b++) {
            float z = (float)b * (63.0f / 127.0f);
            int z0 = z >= 62.0f ? 62 : (int)z;
            z -= (float)z0;
            for (int g = 0; g < 64; g++) {
                uint8_t *o = strip + ((k * 128 + (b >> 6) * 64 + g) * 4096 + (b & 63) * 64) * 4;
                const float *c0 = cube + (z0 * 64 + g) * 64 * 3, *c1 = c0 + 64 * 64 * 3;
                for (int r = 0; r < 64; r++, o += 4) {
                    float v[3];
                    if (level == 4) grade(d, level, mode, k, (float[3]){ (float)r / 63.0f, (float)g / 63.0f, (float)b / 127.0f }, v);
                    else for (int c = 0; c < 3; c++) v[c] = c0[r * 3 + c] + (c1[r * 3 + c] - c0[r * 3 + c]) * z;
                    for (int c = 0; c < 3; c++) o[c] = (uint8_t)(v[c] + 0.5f);
                    o[3] = 255;
                }
            }
        }
        free(d);
    }
    free(cube);
    if (!ok) { free(strip); strip = NULL; }
    return strip;
}

/* grao: g0 + (g(uv + desl) - g0) x 0,55 por canal, com os 3 deslocamentos do material; media 2x2 (1920 -> 960) */
static uint8_t *load_grain(PkIoStore *ios, int *pw, int *ph)
{
    char fmt[32];
    int w = 0, h = 0;
    uint8_t *g = pk_texture_read_raw(ios, TEXDIR "Grain.uasset", &w, &h, fmt, sizeof(fmt));
    uint8_t *o = malloc(512 * 512 * 4);
    int ok = g && o && w == 1024 && h == 1024 && !strcmp(fmt, "PF_G8");
    static const int off[3][2] = { { 173, 307 }, { 419, 71 }, { 61, 503 } };
    for (int y = 0; y < 512 && ok; y++)
        for (int x = 0; x < 512; x++) {
            uint8_t *d = o + (y * 512 + x) * 4;
            for (int c = 0; c < 3; c++) {
                float s = 0.0f;
                for (int j = 0; j < 4; j++) {
                    int px = x * 2 + (j & 1), py = y * 2 + (j >> 1);
                    float a = g[py * 1024 + px], b = g[((py + off[c][1]) & 1023) * 1024 + ((px + off[c][0]) & 1023)];
                    s += a + (b - a) * 0.55f;
                }
                d[c] = (uint8_t)(s * 0.25f + 0.5f);
            }
            d[3] = 255;
        }
    free(g);
    if (!ok) { free(o); o = NULL; }
    *pw = *ph = 512;
    return o;
}

static uint8_t *load_screen(PkIoStore *ios, int *pw, int *ph)   /* Screen_L3 (G8) na unidade do grao */
{
    char fmt[32];
    int w = 0, h = 0;
    uint8_t *d = pk_texture_read_raw(ios, TEXDIR "Screen_L3.uasset", &w, &h, fmt, sizeof(fmt));
    uint8_t *o = d && !strcmp(fmt, "PF_G8") ? malloc((size_t)w * (size_t)h * 4) : NULL;
    for (int i = 0; o && i < w * h; i++) memset(o + i * 4, d[i], 4);
    free(d);
    *pw = w;
    *ph = h;
    return o;
}

static uint8_t *load_blobs(PkIoStore *ios, int *pw, int *ph)   /* L4: Overlay ja multiplicado pelo alfa, (2 b - 1) a, x 0,5 + 0,5; linhas invertidas (v do GL) */
{
    char fmt[32];
    int w = 0, h = 0;
    uint8_t *d = pk_texture_read_raw(ios, TEXDIR "Blobs_L4.uasset", &w, &h, fmt, sizeof(fmt));
    uint8_t *o = d && !strcmp(fmt, "PF_B8G8R8A8") ? malloc((size_t)w * (size_t)h * 4) : NULL;
    for (int y = 0; o && y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint8_t *s = d + ((h - 1 - y) * w + x) * 4;
            uint8_t *q = o + (y * w + x) * 4;
            for (int c = 0; c < 3; c++) q[c] = (uint8_t)(((float)s[2 - c] / 127.5f - 1.0f) * (float)s[3] * 0.5f + 128.0f);
            q[3] = 255;
        }
    free(d);
    *pw = w;
    *ph = h;
    return o;
}

uint8_t *pk_lookdata_make(PkIoStore *ios, int id, int *w, int *h)
{
    static const uint8_t lv[PK_LD_LUTS] = { 2, 2, 3, 3, 4 };
    if (id < PK_LD_LUTS) { *w = 4096; *h = 256; return make_lut(ios, lv[id], id & 1 ? 2 : 1); }
    return id == PK_LD_GRAIN ? load_grain(ios, w, h) : id == PK_LD_SCREEN ? load_screen(ios, w, h) : load_blobs(ios, w, h);
}

typedef struct { uint32_t offset; uint16_t w, h; } Entry;
#define MAGIC 0x4B4C4B50u   /* "PKLK" */
#define HEAD  (12 + PK_LD_COUNT * sizeof(Entry))

int pk_lookdata_save(const char *file, uint8_t *const px[PK_LD_COUNT], const int size[PK_LD_COUNT][2])
{
    uint32_t hd[3] = { MAGIC, PK_LOOKDATA_VERSION, PK_LD_COUNT }, at = (uint32_t)HEAD;
    FILE *f = fopen(file, "wb");
    if (!f) return -1;
    int ok = fwrite(hd, sizeof(hd), 1, f) == 1;
    for (int i = 0; i < PK_LD_COUNT; i++) {
        Entry e = { at, (uint16_t)size[i][0], (uint16_t)size[i][1] };
        at += (uint32_t)(size[i][0] * size[i][1] * (i == PK_LD_SCREEN ? 1 : 3));
        ok &= fwrite(&e, sizeof(e), 1, f) == 1;
    }
    for (int i = 0; i < PK_LD_COUNT; i++)
        for (int k = 0; k < size[i][0] * size[i][1]; k++) ok &= fwrite(px[i] + k * 4, i == PK_LD_SCREEN ? 1 : 3, 1, f) == 1;
    return fclose(f) == 0 && ok ? 0 : -1;
}

uint8_t *pk_lookdata_load(const char *file, int id, int *w, int *h)
{
    uint8_t hd[HEAD], *px = NULL;
    uint32_t v[3];
    Entry e;
    PkFile *f = pk_file_open(file);
    if (!f) return NULL;
    int ok = pk_file_read_at(f, 0, hd, sizeof(hd)) == 0;
    if (ok) {
        memcpy(v, hd, sizeof(v));
        memcpy(&e, hd + 12 + (size_t)id * sizeof(e), sizeof(e));
        ok = v[0] == MAGIC && v[1] == PK_LOOKDATA_VERSION && v[2] == PK_LD_COUNT && e.w && e.h && e.w <= 4096 && e.h <= 4096;
    }
    if (ok) {
        size_t n = (size_t)e.w * e.h, ch = id == PK_LD_SCREEN ? 1 : 3;
        px = malloc(n * 4);
        const uint8_t *s = px + n * (4 - ch);   /* le no fim do buffer e abre para RGBA de frente para tras */
        ok = px && pk_file_read_at(f, e.offset, px + n * (4 - ch), n * ch) == 0;
        for (size_t i = 0; ok && i < n; i++, s += ch) {
            uint32_t c = ch == 1 ? s[0] * 0x01010101u : 0xFF000000u | (uint32_t)s[2] << 16 | (uint32_t)s[1] << 8 | s[0];
            memcpy(px + i * 4, &c, 4);
        }
        *w = e.w;
        *h = e.h;
    }
    pk_file_close(f);
    if (!ok) { free(px); return NULL; }
    return px;
}
