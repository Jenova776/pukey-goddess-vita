#include "pk_uimask.h"

#include <stdlib.h>
#include <string.h>

#include "pk_file.h"

static PkUiMask *g_m;
static PkUiRect *g_r;
static uint32_t  g_nm, g_nr;
static int       g_on = 1;

void pk_uimask_close(void)
{
    free(g_m);
    free(g_r);
    g_m = NULL;
    g_r = NULL;
    g_nm = g_nr = 0;
}

int pk_uimask_open(const char *path)
{
    uint32_t h[4];
    pk_uimask_close();
    PkFile *f = pk_file_open(path);
    if (!f) return -1;
    int rc = -2;
    if (pk_file_read_at(f, 0, h, sizeof(h)) == 0 && h[0] == PK_UIMASK_MAGIC && h[1] == PK_UIMASK_VERSION && h[2] && h[2] < 16384 && h[3] < 65536) {
        size_t a = h[2] * sizeof(*g_m), b = h[3] * sizeof(*g_r);
        g_m = (PkUiMask *)malloc(a);
        g_r = (PkUiRect *)malloc(b + 1);
        rc = g_m && g_r && pk_file_read_at(f, sizeof(h), g_m, a) == 0 && (!b || pk_file_read_at(f, (int64_t)(sizeof(h) + a), g_r, b) == 0) ? 0 : -3;
        for (uint32_t i = 0; !rc && i < h[2]; i++)
            if (g_m[i].n > PK_UIMASK_MAX || (uint32_t)g_m[i].first + g_m[i].n > h[3] || (i && g_m[i].hash <= g_m[i - 1].hash)) rc = -4;
    }
    pk_file_close(f);
    if (rc) { pk_uimask_close(); return rc; }
    g_nm = h[2];
    g_nr = h[3];
    return (int)g_nm;
}

void pk_uimask_enable(int on) { g_on = on; }
int  pk_uimask_on(void) { return g_on && g_nm; }

const PkUiMask *pk_uimask_find(const char *res)
{
    uint32_t h = 2166136261u;   /* = pk_light_hash */
    for (const char *s = res; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    uint32_t a = 0, b = g_nm;
    while (a < b) {
        uint32_t c = (a + b) / 2;
        if (g_m[c].hash < h) a = c + 1; else b = c;
    }
    return a < g_nm && g_m[a].hash == h ? &g_m[a] : NULL;
}

const PkUiRect *pk_uimask_rects(const PkUiMask *m) { return &g_r[m->first]; }
