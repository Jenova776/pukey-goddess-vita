/* Prova do texlz.bin: roda o pk_texture.c de verdade (GL trocado por um que so soma os bytes enviados) com e sem o arquivo comprimido e
 * compara textura por textura. uso: texlz_test <utoc> <data_out> <texlz.bin> */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#define GLSOFT_IMPL
#include <vitaGL.h>

#include "pk_convpath.h"
#include "pk_light.h"
#include "pk_log.h"
#include "pk_lookdata.h"
#include "pk_texlz.h"
#include "pk_texpack.h"
#include "pk_texture.h"

static uint64_t g_h;
static size_t   g_bytes;
static uint8_t *g_mem;          /* ultimo bloco do vglMemalign */
static uint32_t g_memn;
static SceGxmTexture g_gxm;
static void eat(const void *d, size_t n) { for (const uint8_t *b = d; n--; b++) g_h = (g_h ^ *b) * 1099511628211ull; }
void pk_logf(const char *f, ...) { (void)f; }
void glGenTextures(GLsizei n, GLuint *t) { while (n--) *t++ = 1; }
void glDeleteTextures(GLsizei n, const GLuint *t) { (void)n; (void)t; }
void glBindTexture(GLenum a, GLuint t) { (void)a; (void)t; }
void glTexParameteri(GLenum a, GLenum p, GLint v) { (void)a; (void)p; (void)v; }
void glFinish(void) {}
void glTexImage2D(GLenum a, GLint lv, GLint i, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void *d)
{
    (void)a; (void)i; (void)b; (void)ty;
    int k[4] = { lv, w, h, (int)f };
    eat(k, sizeof(k)); eat(d, (size_t)w * h * (f == GL_RGBA ? 4 : 1)); g_bytes += (size_t)w * h * (f == GL_RGBA ? 4 : 1);
}
void glCompressedTexImage2D(GLenum a, GLint lv, GLenum f, GLsizei w, GLsizei h, GLint b, GLsizei sz, const void *d)
{
    (void)a; (void)b;
    int k[4] = { lv, w, h, (int)f };
    eat(k, sizeof(k)); eat(d, (size_t)sz); g_bytes += (size_t)sz;
}
SceGxmTexture *vglGetGxmTexture(GLenum t) { (void)t; return &g_gxm; }
void *vglGetTexDataPointer(GLenum t) { (void)t; return NULL; }
void vglOverloadTexDataPointer(GLenum t, void *d) { (void)t; eat(d, g_memn); g_bytes += g_memn; free(d); g_mem = NULL; }
void *vglMemalign(uint32_t a, uint32_t n) { (void)a; g_memn = n; return g_mem = calloc(1, n + 64); }
void vglFree(void *p) { free(p); }
SceGxmTextureFormat sceGxmTextureGetFormat(const SceGxmTexture *t) { (void)t; return 0; }
int sceGxmTextureInitSwizzled(SceGxmTexture *t, const void *d, SceGxmTextureFormat f, unsigned w, unsigned h, unsigned n)
{
    unsigned k[3] = { w, h, n };
    (void)t; (void)d; (void)f;
    eat(k, sizeof(k));
    return 0;
}

typedef struct { uint64_t h; size_t n; int rc, w, hh, lv; } Res;
static Res load(PkIoStore *ios, const char *path, int dim, int mips, int slices)
{
    static PkTexture t[64];
    Res r = { 0 };
    g_h = 14695981039346656037ull;
    g_bytes = 0;
    memset(t, 0, sizeof(t));
    r.rc = slices ? pk_texture_load_array(ios, path, dim, t, 64) : pk_texture_load_ex(ios, path, dim, mips, t);
    r.h = g_h; r.n = g_bytes; r.w = t[0].w; r.hh = t[0].h; r.lv = t[0].levels;
    return r;
}

typedef struct { char path[300]; int dim, mips, arr; Res r; } Item;

int main(int argc, char **argv)
{
    static Item it[12000];
    static PkIoStore ios;
    int n = 0, bad = 0, ok = 0, miss = 0;
    char fn[600];
    if (argc < 4 || pk_ios_open(&ios, argv[1]) != 0) { printf("uso: texlz_test <utoc> <data_out> <texlz.bin>\n"); return 1; }
    snprintf(fn, sizeof(fn), "%s/worldtex.bin", argv[2]);
    pk_texture_pack_open(fn);
    if (pk_texlz_open(argv[3]) != 0) { printf("texlz.bin nao abriu\n"); return 1; }
    int used[4] = { 0 };
    static const int dims[] = { 128, 512, 1024, 1280 };
    for (uint32_t i = 0; i < ios.file_count; i++) {
        const char *p = ios.files[i].path, *rel = strstr(p, "/Content/"), *nm = strrchr(p, '/');
        char key[400], cr[400];
        if (strlen(p) < 8 || strcmp(p + strlen(p) - 7, ".uasset") || strlen(p) > 290) continue;
        pk_conv_tex_rel(rel ? rel + 9 : p, cr, sizeof(cr));
        int pk = pk_texlz_find(PK_LZ_PKTX, pk_light_hash(cr)) != NULL, wd = pk_texlz_find(PK_LZ_WORLD, pk_light_hash(p)) != NULL;
        used[PK_LZ_PKTX] += pk; used[PK_LZ_WORLD] += wd;
        for (int k = 0; k < 4; k++) {
            snprintf(key, sizeof(key), "%s@%d", p, dims[k]);
            int sm = pk_texlz_find(PK_LZ_SMALL, pk_light_hash(key)) != NULL;
            used[PK_LZ_SMALL] += sm;
            if (sm || (wd && k == 1) || (pk && k == 2)) { snprintf(it[n].path, sizeof(it[n].path), "%s", p); it[n].dim = dims[k]; it[n++].mips = k == 1 || k == 2; }
        }
        if (nm && (!strncmp(nm, "/T2DArray_", 10) || !strncmp(nm, "/T2DA_", 6)))
            for (int k = 0; k < 2; k++) {
                int c = 0;
                for (; c < 64; c++) { snprintf(key, sizeof(key), "%s#%d@%d", p, c, k ? 960 : 256); if (!pk_texlz_find(PK_LZ_SMALL, pk_light_hash(key))) break; }
                used[PK_LZ_SMALL] += c;
                if (c) { snprintf(it[n].path, sizeof(it[n].path), "%s", p); it[n].dim = k ? 960 : 256; it[n++].arr = 1; }
            }
    }
    printf("no texlz.bin, achadas pelo caminho: smalltex %d, worldtex %d, Tex %d; %d cargas\n", used[0], used[1], used[2], n);
    pk_texlz_close();
    snprintf(fn, sizeof(fn), "%s/smalltex.bin", argv[2]);
    pk_texture_small_open(fn);
    for (int i = 0; i < n; i++) it[i].r = load(&ios, it[i].path, it[i].dim, it[i].mips, it[i].arr);
    pk_texture_lz_open(argv[3]);
    for (int pass = 0; pass < 2; pass++) {   /* 0 com o smalltex.bin junto; 1 sem ele (so o texlz.bin) */
        size_t by = 0;
        if (pass) pk_texture_small_open("nao existe");
        for (int i = 0; i < n; i++) {
            Res a = it[i].r, b = load(&ios, it[i].path, it[i].dim, it[i].mips, it[i].arr);
            by += b.n;
            if (a.rc < 0) { miss++; if (!pass) printf("referencia falhou (%d): %s@%d\n", a.rc, it[i].path, it[i].dim); }
            else if (a.h != b.h || a.n != b.n || a.rc != b.rc || a.w != b.w || a.hh != b.hh || a.lv != b.lv) { bad++; printf("DIFERENTE: %s@%d %dx%d %dx%d\n", it[i].path, it[i].dim, a.w, a.hh, b.w, b.hh); }
            else ok++;
        }
        printf("%s: %.1f MB enviados\n", pass ? "so com o texlz.bin" : "com o texlz.bin", by / 1e6);
    }
    snprintf(fn, sizeof(fn), "%s/look.bin", argv[2]);
    for (int id = 0; id < PK_LD_COUNT; id++) {
        int w = 0, h = 0, w2 = 0, h2 = 0;
        uint8_t *a = pk_lookdata_load(fn, id, &w, &h), *b = pk_texlz_look(id, &w2, &h2, NULL, 0);
        if (a && b && w == w2 && h == h2 && !memcmp(a, b, (size_t)w * h * 4)) ok++;
        else { bad++; printf("DIFERENTE: look %d\n", id); }
        free(a);
        free(b);
    }
    printf("%d iguais, %d diferentes, %d sem referencia\n", ok, bad, miss);
    return bad != 0;
}
