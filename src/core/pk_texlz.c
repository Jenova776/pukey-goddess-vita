/* Texturas comprimidas sem perda: ver pk_texlz.h */
#include "pk_texlz.h"

#include <stdlib.h>
#include <string.h>

#include "pk_file.h"
#include "pk_lookdata.h"
#include "pk_lz4.h"
#include "pk_prefetch.h"

static PkFile       *g_f;
static PkTexLzEntry *g_e;
static uint32_t      g_n;

void pk_texlz_close(void)
{
    if (g_f) pk_file_close(g_f);
    free(g_e);
    g_f = NULL;
    g_e = NULL;
    g_n = 0;
}

int pk_texlz_open(const char *path)
{
    uint32_t h[4];
    pk_texlz_close();
    PkFile *f = pk_file_open(path);
    if (!f) return -1;
    if (pk_file_read_at(f, 0, h, sizeof(h)) != 0 || h[0] != PK_TEXLZ_MAGIC || h[1] != PK_TEXLZ_VERSION || !h[2] || h[2] > 8192 ||
        !(g_e = malloc(h[2] * sizeof(*g_e))) || pk_file_read_at(f, sizeof(h), g_e, h[2] * sizeof(*g_e)) != 0) {
        pk_file_close(f);
        free(g_e);
        g_e = NULL;
        return -2;
    }
    g_n = h[2];
    g_f = f;
    return 0;
}

const PkTexLzEntry *pk_texlz_find(int kind, uint32_t hash)
{
    for (uint32_t i = 0; i < g_n; i++) if (g_e[i].hash == hash && g_e[i].kind == (uint32_t)kind) return &g_e[i];
    return NULL;
}

uint8_t *pk_texlz_read(const PkTexLzEntry *e, int sliced)
{
    if (!g_f || !e || !e->size || e->csize > e->size) return NULL;
    uint8_t *c = malloc(e->csize);
    if (!c) return NULL;
    if ((sliced ? pk_pf_read_file(g_f, e->offset, c, e->csize) : pk_file_read_at(g_f, e->offset, c, e->csize)) != 0) { free(c); return NULL; }
    if (e->csize == e->size) return c;
    uint8_t *d = malloc(e->size);
    if (d && pk_lz4_decode(c, e->csize, d, e->size) != 0) { free(d); d = NULL; }
    free(c);
    return d;
}

uint8_t *pk_texlz_look(int id, int *w, int *h, uint8_t *dst, size_t cap)
{
    const PkTexLzEntry *e = pk_texlz_find(PK_LZ_LOOK, PK_LOOKDATA_VERSION << 8 | (uint32_t)id);
    const size_t n = e ? (size_t)e->w * e->h : 0;
    if (!e || (e->levels != 1 && e->levels != 3) || e->size != n * e->levels) return NULL;
    uint8_t *s = pk_texlz_read(e, 0);
    uint32_t *px = !s ? NULL : dst && cap >= n * 4 ? (uint32_t *)(void *)dst : malloc(n * 4);
    if (px && e->levels == 1) {
        uint8_t a = 0;
        for (size_t i = 0; i < n; i++) { a = (uint8_t)(a + s[i]); px[i] = a * 0x01010101u; }
    } else if (px) {
        const uint8_t *r = s, *g = s + n, *b = s + 2 * n;
        uint32_t cr = 0, cg = 0, cb = 0;
        for (size_t i = 0; i < n; i++) {
            cr += r[i];
            cg += g[i];
            cb += b[i];
            px[i] = 0xFF000000u | (cb & 255) << 16 | (cg & 255) << 8 | (cr & 255);
        }
    }
    free(s);
    *w = e->w;
    *h = e->h;
    return (uint8_t *)px;
}
