/* Gera conv/uimask.bin (include/pk_uimask.h): abre cada textura da interface com o pk_texture do jogo (sobre o glsoft), marca numa grade
 * 32x32 as celulas com algum pixel visivel e escolhe a melhor divisao em retangulos (cortes guilhotina, programacao dinamica). */
#ifndef UIMASK_GEN_H
#define UIMASK_GEN_H
#include "pk_uimask.h"
#define UG 32
#define UG_LAMBDA 4.0f    /* custo de 1 quad a mais, em celulas (0,4% da textura) */
static int   g_occ[UG + 1][UG + 1], g_opq[UG + 1][UG + 1];   /* somas acumuladas */
static float g_memo[UG][UG + 1][UG][UG + 1];
static int8_t g_cut[UG][UG + 1][UG][UG + 1];   /* 0 folha, >0 corte em x, <0 corte em y (a partir do canto) */
static int ug_sum(int s[UG + 1][UG + 1], int x0, int x1, int y0, int y1) { return s[y1][x1] - s[y0][x1] - s[y1][x0] + s[y0][x0]; }
static float ug_solve(int x0, int x1, int y0, int y1)
{
    float *m = &g_memo[x0][x1][y0][y1];
    if (*m >= 0) return *m;
    int n = ug_sum(g_occ, x0, x1, y0, y1);
    g_cut[x0][x1][y0][y1] = 0;
    if (!n) return *m = 0;
    int a = x0, b = x1, c = y0, d = y1;
    while (!ug_sum(g_occ, a, a + 1, c, d)) a++;
    while (!ug_sum(g_occ, b - 1, b, c, d)) b--;
    while (!ug_sum(g_occ, a, b, c, c + 1)) c++;
    while (!ug_sum(g_occ, a, b, d - 1, d)) d--;
    int ar = (b - a) * (d - c), oq = ug_sum(g_opq, a, b, c, d);
    float best = UG_LAMBDA + (float)ar * (oq == ar ? 0.7f : 1.0f), low = UG_LAMBDA + (float)(n - oq) + (float)oq * 0.7f;
    int cut = 0;
    if (best > low + UG_LAMBDA) {
        for (int k = x0 + 1; k < x1; k++) { float v = ug_solve(x0, k, y0, y1) + ug_solve(k, x1, y0, y1); if (v < best - 1e-3f) { best = v; cut = k - x0; } }
        for (int k = y0 + 1; k < y1; k++) { float v = ug_solve(x0, x1, y0, k) + ug_solve(x0, x1, k, y1); if (v < best - 1e-3f) { best = v; cut = -(k - y0); } }
    }
    g_cut[x0][x1][y0][y1] = (int8_t)cut;
    return *m = best;
}
static uint8_t *g_uv[3];   /* por nivel: 0 invisivel, 1 visivel, 2 opaco */
static int g_lw[3], g_lh[3], g_nl;
/* limites exatos da parte visivel dentro da regiao, em 1/16384 */
static int ug_exact(int x0, int x1, int y0, int y1, PkUiRect *r)
{
    int lim[4] = { x0 * 512, y0 * 512, x1 * 512, y1 * 512 }, o[4] = { 1 << 20, 1 << 20, 0, 0 };
    for (int l = 0; l < g_nl; l++)
        for (int y = 0; y < g_lh[l]; y++)
            for (int x = 0; x < g_lw[l]; x++) {
                if (!g_uv[l][y * g_lw[l] + x]) continue;
                int q[4] = { (int)floor((x - 0.51) * 16384.0 / g_lw[l]), (int)floor((y - 0.51) * 16384.0 / g_lh[l]),
                             (int)ceil((x + 1.51) * 16384.0 / g_lw[l]), (int)ceil((y + 1.51) * 16384.0 / g_lh[l]) };
                for (int k = 0; k < 2; k++) { if (q[k] < lim[k]) q[k] = lim[k]; if (q[k + 2] > lim[k + 2]) q[k + 2] = lim[k + 2]; }
                if (q[0] >= q[2] || q[1] >= q[3]) continue;
                for (int k = 0; k < 2; k++) { if (q[k] < o[k]) o[k] = q[k]; if (q[k + 2] > o[k + 2]) o[k + 2] = q[k + 2]; }
            }
    if (o[0] >= o[2]) return 0;
    int ar = (x1 - x0) * (y1 - y0);
    r->u0 = (uint16_t)o[0]; r->v0 = (uint16_t)o[1]; r->u1 = (uint16_t)o[2]; r->v1 = (uint16_t)o[3];
    r->opaque = ug_sum(g_opq, x0, x1, y0, y1) == ar;
    r->pad = 0;
    return 1;
}
static int ug_emit(int x0, int x1, int y0, int y1, PkUiRect *r, int n)
{
    if (!ug_sum(g_occ, x0, x1, y0, y1)) return n;
    int c = g_cut[x0][x1][y0][y1];
    if (c > 0) { n = ug_emit(x0, x0 + c, y0, y1, r, n); return ug_emit(x0 + c, x1, y0, y1, r, n); }
    if (c < 0) { n = ug_emit(x0, x1, y0, y0 - c, r, n); return ug_emit(x0, x1, y0 - c, y1, r, n); }
    while (!ug_sum(g_occ, x0, x0 + 1, y0, y1)) x0++;
    while (!ug_sum(g_occ, x1 - 1, x1, y0, y1)) x1--;
    while (!ug_sum(g_occ, x0, x1, y0, y0 + 1)) y0++;
    while (!ug_sum(g_occ, x0, x1, y1 - 1, y1)) y1--;
    if (n < 256) n += ug_exact(x0, x1, y0, y1, &r[n]);
    return n;
}
/* textura ja aberta -> retangulos; vis = fracao da textura coberta */
static int uimask_build(unsigned id, int chroma, PkUiRect *r, float *vis)
{
    static uint8_t occ[UG][UG], opq[UG][UG];
    memset(occ, 0, sizeof(occ));
    memset(opq, 1, sizeof(opq));
    for (g_nl = 0; g_nl < 3; g_nl++) {
        const uint8_t *p = glsoft_level(id, g_nl, &g_lw[g_nl], &g_lh[g_nl]);
        if (!p) break;
        int w = g_lw[g_nl], h = g_lh[g_nl];
        uint8_t *o = g_uv[g_nl] = (uint8_t *)malloc((size_t)w * (size_t)h);
        for (int i = 0; i < w * h; i++, p += 4) {
            int m = p[0] > p[2] ? p[0] : p[2];
            /* chroma: k = g - max(r, b) e concava -> 4 texels acima de 0,25 (folga: 0,28) dao sempre > 0,25 na mistura */
            o[i] = chroma ? p[1] - m <= 71 : p[3] == 255 ? 2 : p[3] > 0;
        }
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int v = o[y * w + x];
                if (v == 2) continue;
                int a = (int)floor((x - 0.51) * UG / w), b = (int)floor((x + 1.51) * UG / w), c = (int)floor((y - 0.51) * UG / h), d = (int)floor((y + 1.51) * UG / h);
                for (int j = c < 0 ? 0 : c; j <= d && j < UG; j++)
                    for (int i = a < 0 ? 0 : a; i <= b && i < UG; i++) { opq[j][i] = 0; if (v) occ[j][i] = 1; }
            }
        for (int y = 0; y < h; y++)   /* os opacos por ultimo: marcam so a ocupacao */
            for (int x = 0; x < w; x++) {
                if (o[y * w + x] != 2) continue;
                int a = (int)floor((x - 0.51) * UG / w), b = (int)floor((x + 1.51) * UG / w), c = (int)floor((y - 0.51) * UG / h), d = (int)floor((y + 1.51) * UG / h);
                for (int j = c < 0 ? 0 : c; j <= d && j < UG; j++)
                    for (int i = a < 0 ? 0 : a; i <= b && i < UG; i++) occ[j][i] = 1;
            }
    }
    for (int y = 0; y < UG; y++)
        for (int x = 0; x < UG; x++) {
            g_occ[y + 1][x + 1] = occ[y][x] + g_occ[y][x + 1] + g_occ[y + 1][x] - g_occ[y][x];
            g_opq[y + 1][x + 1] = (occ[y][x] && opq[y][x]) + g_opq[y][x + 1] + g_opq[y + 1][x] - g_opq[y][x];
        }
    static PkUiRect t[256];
    int n = 0;
    for (size_t i = 0; i < sizeof(g_memo) / 4; i++) ((float *)g_memo)[i] = -1.0f;
    ug_solve(0, UG, 0, UG);
    n = ug_emit(0, UG, 0, UG, t, 0);
    if (n > PK_UIMASK_MAX) {   /* recortada demais: caixa unica */
        int a = 0, b = UG, c = 0, d = UG;
        while (!ug_sum(g_occ, a, a + 1, 0, UG)) a++;
        while (!ug_sum(g_occ, b - 1, b, 0, UG)) b--;
        while (!ug_sum(g_occ, 0, UG, c, c + 1)) c++;
        while (!ug_sum(g_occ, 0, UG, d - 1, d)) d--;
        n = ug_exact(a, b, c, d, &t[0]);
    }
    *vis = 0;
    for (int i = 0; i < n; i++) { r[i] = t[i]; *vis += (float)(t[i].u1 - t[i].u0) * (float)(t[i].v1 - t[i].v0) / (16384.0f * 16384.0f); }
    for (int l = 0; l < g_nl; l++) free(g_uv[l]);
    return n;
}
static int um_cmp(const void *a, const void *b) { uint32_t x = ((const PkUiMask *)a)->hash, y = ((const PkUiMask *)b)->hash; return x < y ? -1 : x > y; }
static int uimask_file(PkIoStore *ios, const char *out)
{
    static PkUiMask m[8192];
    static PkUiRect r[65536];
    int nm = 0, nr = 0;
    double full = 0, cov = 0;
    for (uint32_t i = 0; i < ios->file_count; i++) {
        const char *p = ios->files[i].path, *g = strstr(p, "/Content/"), *b = strrchr(p, '/'), *e = strstr(p, ".uasset");
        if (!g || !b || !e || e[7] || strncmp(p, "PUKEY_GODDESS_SHOT_TRICK/Content/", 33)) continue;
        int arr = !strncmp(b + 1, "T2DArray_", 9);
        if (!arr && !strstr(p, "/Art/UI/") && !strstr(p, "/EventScript/")) continue;
        if (!strncmp(b + 1, "WB_", 3) || !strncmp(b + 1, "CS_", 3) || !strncmp(b + 1, "BP_", 3) || !strncmp(b + 1, "DA_", 3)) continue;
        PkTexture t[16];
        int n = arr ? pk_texture_load_array(ios, p, 960, t, 16) : pk_texture_load_ex(ios, p, 1024, 1, t) == 0;
        for (int k = 0; k < n; k++) {
            char res[320];
            if (arr) snprintf(res, sizeof(res), "/Game/%.*s#%d", (int)(e - g - 9), g + 9, k);
            else snprintf(res, sizeof(res), "/Game/%.*s", (int)(e - g - 9), g + 9);
            float vis;
            m[nm].hash = pk_light_hash(res);
            m[nm].first = (uint16_t)nr;
            m[nm].n = (uint16_t)uimask_build(t[k].gl_id, arr, &r[nr], &vis);
            float op = 0;
            for (int q = 0; q < m[nm].n; q++) if (r[nr + q].opaque) op += (float)(r[nr + q].u1 - r[nr + q].u0) * (float)(r[nr + q].v1 - r[nr + q].v0) / (16384.0f * 16384.0f);
            printf("%4dx%-4d %2d ret  cobre %5.1f%%  opaco %5.1f%%  %s\n", (int)t[k].w, (int)t[k].h, m[nm].n, vis * 100.0, op * 100.0, res);
            full += (double)t[k].w * t[k].h;
            cov += (double)t[k].w * t[k].h * vis;
            nr += m[nm++].n;
            pk_texture_free(&t[k]);
        }
    }
    qsort(m, (size_t)nm, sizeof(m[0]), um_cmp);
    for (int i = 1; i < nm; i++) if (m[i].hash == m[i - 1].hash) { fprintf(stderr, "hash repetido\n"); return 1; }
    uint32_t h[4] = { PK_UIMASK_MAGIC, PK_UIMASK_VERSION, (uint32_t)nm, (uint32_t)nr };
    FILE *f = fopen(out, "wb");
    if (!f) return 1;
    fwrite(h, sizeof(h), 1, f);
    fwrite(m, sizeof(m[0]), (size_t)nm, f);
    fwrite(r, sizeof(r[0]), (size_t)nr, f);
    fclose(f);
    fprintf(stderr, "[UIMASK] %d texturas, %d retangulos, %.1f%% da area\n", nm, nr, 100.0 * cov / full);
    return 0;
}
#endif
