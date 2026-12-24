/* Conversor (caminho A): luz difusa com sombras por vertice de cada instancia -> data_out/light.bin (ver pk_light.h).
 *   light_bake <utoc> <global.utoc> <schema.bin> <saida>
 * Sai da copia do usuario; nunca redistribuir. */
#include <math.h>
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_lookdata.h"
#include "pk_collide.h"
#include "pk_light.h"
#include "pk_material.h"

#define MAIN_MAP "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_MainGame"
#define FAM_MAP "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_SearchMode_Fam"

typedef struct { char path[160]; int ok; uint32_t t0; PkMeshData md; } Mesh;
static uint32_t g_t0, g_t1;   /* triangulos somando as instancias, antes e depois da subdivisao */
static Mesh  *g_mesh;
static int    g_nmesh;
/* side: +1/-1 = um lado so (sinal da matriz), 0 = dois lados; tex: alfa do material masked ou -1 */
typedef struct { float a[3], e1[3], e2[3], uv[3][2]; int sets, inst, side, tex; } Tri;
static Tri   *g_tri;
static int    g_ntri, g_captri;
typedef struct { float lo[3], hi[3]; int first, n; } Node;   /* n = 0: filhos em first, first + 1 */
static Node  *g_node;
static int    g_nnode;

static uint32_t g_v0, g_v1, g_i0, g_i1;
static int load_mesh(PkIoStore *ios, PkSchema *s, const PkScene *sc, const char *path)
{
    for (int i = 0; i < g_nmesh; i++) if (!strcmp(g_mesh[i].path, path)) return i;
    g_mesh = realloc(g_mesh, (size_t)(g_nmesh + 1) * sizeof(Mesh));
    Mesh *m = &g_mesh[g_nmesh];
    memset(m, 0, sizeof(*m));
    snprintf(m->path, sizeof(m->path), "%s", path);
    char p[256];
    pk_game_path_to_ios(path, p, sizeof(p));
    int idx = pk_ios_find(ios, p);
    uint8_t *b = NULL;
    size_t n = 0;
    if (idx >= 0 && pk_ios_read_all(ios, (uint32_t)idx, &b, &n) == 0) {
        PkZenPackage z;
        if (pk_zen_parse(&z, b, n) == 0) {
            m->ok = pk_smesh_parse_pkg(s, &z, &m->md) == 0;
            pk_zen_free(&z);
        }
        free(b);
    }
    if (m->ok) {
        uint32_t v0 = m->md.nverts;
        m->t0 = m->md.nindices / 3;
        g_i0 += m->md.nindices * (m->md.is32 ? 4u : 2u);
        int r = pk_mesh_refine(&m->md, pk_light_mesh_edge(sc, path));
        g_v0 += v0; g_v1 += m->md.nverts; g_i1 += m->md.nindices * (m->md.is32 ? 4u : 2u);
        if (r) { printf("[ERRO] refine %s: %d\n", path, r); exit(1); }
        if (m->md.nverts > v0 * 2 && m->md.nverts > 4000) printf("  %s: %u -> %u vertices\n", path, v0, m->md.nverts);
    } else printf("  sem mesh: %s\n", path);
    return g_nmesh++;
}

static void xform(const float m[16], const float *p, float o[3])
{
    for (int k = 0; k < 3; k++) o[k] = m[k] * p[0] + m[4 + k] * p[1] + m[8 + k] * p[2] + m[12 + k];
}

/* normal pela matriz de cofatores (escala nao uniforme) */
static void xnormal(const float m[16], const int8_t *n, float o[3])
{
    const float *X = m, *Y = m + 4, *Z = m + 8;
    float c[3][3] = { { Y[1] * Z[2] - Y[2] * Z[1], Y[2] * Z[0] - Y[0] * Z[2], Y[0] * Z[1] - Y[1] * Z[0] },
                      { Z[1] * X[2] - Z[2] * X[1], Z[2] * X[0] - Z[0] * X[2], Z[0] * X[1] - Z[1] * X[0] },
                      { X[1] * Y[2] - X[2] * Y[1], X[2] * Y[0] - X[0] * Y[2], X[0] * Y[1] - X[1] * Y[0] } };
    float det = X[0] * c[0][0] + X[1] * c[0][1] + X[2] * c[0][2], l = 0.0f;
    for (int k = 0; k < 3; k++) { o[k] = c[0][k] * n[0] + c[1][k] * n[1] + c[2][k] * n[2]; l += o[k] * o[k]; }
    l = l > 0.0f ? (det < 0.0f ? -1.0f : 1.0f) / sqrtf(l) : 0.0f;
    for (int k = 0; k < 3; k++) o[k] *= l;
}

#include "mesh_simp.h"
static int blocked(const float o[3], const float d[3], float tmax, int set);
#include "pvs.h"
#include "cells.h"
#include "texpack.h"
#include "texlz.h"

/* Quem faz sombra na UE: a sombra e desenhada da luz com o mesmo descarte de faces do material (ShadowDepthRendering), entao
 * um triangulo de um lado so, visto por tras pela luz, nao bloqueia (sem bCastShadowAsTwoSided, que nenhum mapa usa): e o
 * caso do painel 'bottlelight' na frente do holofote da busca. E o masked so bloqueia onde a textura e opaca (grade
 * MI_SRS_Env_ShelfFence). */
typedef struct { char path[160]; int w, h; uint8_t *a; } AlphaTex;
static AlphaTex g_alpha[128];
static int      g_nalpha;
static char     g_conv[300];
static int alpha_tex(PkIoStore *ios, const char *tex)
{
    if (!tex[0]) return -1;
    for (int i = 0; i < g_nalpha; i++) if (!strcmp(g_alpha[i].path, tex)) return g_alpha[i].a ? i : -1;
    if (g_nalpha == 128) { printf("[ERRO] texturas masked demais\n"); exit(1); }
    AlphaTex *A = &g_alpha[g_nalpha++];
    snprintf(A->path, sizeof(A->path), "%s", tex);
    char p[256];
    TpTex t;
    memset(&t, 0, sizeof(t));
    pk_game_path_to_ios(tex, p, sizeof(p));
    if (!tp_read(ios, g_conv, p, 1024, &t) || !t.d) { printf("  masked sem DXT (bloqueia inteiro): %s\n", tex); return -1; }
    if (!t.e.dxt1) {
        int bw = (t.e.w + 3) / 4, bh = (t.e.h + 3) / 4;
        long solid = 0;
        A->w = bw * 4; A->h = bh * 4;
        A->a = malloc((size_t)A->w * (size_t)A->h);
        for (int b = 0; b < bw * bh; b++) {
            uint8_t c[16][4];
            pk_dxt_decode_block(t.d + b * 16, 0, c);
            for (int k = 0; k < 16; k++) solid += (A->a[(b / bw * 4 + k / 4) * A->w + b % bw * 4 + k % 4] = c[k][3]) >= 85;
        }
        printf("  masked %s: %.0f%% opaco\n", tex, 100.0 * (double)solid / (A->w * A->h));
    }
    free(t.d);
    return A->a ? g_nalpha - 1 : -1;
}
static int tri_solid(const Tri *t, float u, float v)
{
    if (t->tex < 0) return 1;
    const AlphaTex *A = &g_alpha[t->tex];
    float x = t->uv[0][0] * (1 - u - v) + t->uv[1][0] * u + t->uv[2][0] * v, y = t->uv[0][1] * (1 - u - v) + t->uv[1][1] * u + t->uv[2][1] * v;
    int i = (int)((x - floorf(x)) * (float)A->w), j = (int)((y - floorf(y)) * (float)A->h);
    return A->a[(j < A->h ? j : A->h - 1) * A->w + (i < A->w ? i : A->w - 1)] >= 85;   /* OpacityMaskClipValue 0,3333 */
}

static void tri_box(const Tri *t, float lo[3], float hi[3])
{
    for (int k = 0; k < 3; k++) {
        float a = t->a[k], b = a + t->e1[k], c = a + t->e2[k];
        lo[k] = fminf(lo[k], fminf(a, fminf(b, c)));
        hi[k] = fmaxf(hi[k], fmaxf(a, fmaxf(b, c)));
    }
}

static int g_axis;
static int cmp_tri(const void *a, const void *b)
{
    const Tri *x = a, *y = b;
    float p = x->a[g_axis] * 3 + x->e1[g_axis] + x->e2[g_axis], q = y->a[g_axis] * 3 + y->e1[g_axis] + y->e2[g_axis];
    return p < q ? -1 : p > q;
}

static void build(int ni, int first, int n)
{
    Node *nd = &g_node[ni];
    for (int k = 0; k < 3; k++) { nd->lo[k] = 1e30f; nd->hi[k] = -1e30f; }
    for (int i = 0; i < n; i++) tri_box(&g_tri[first + i], nd->lo, nd->hi);
    nd->first = first;
    nd->n = n;
    if (n <= 4) return;
    float ext[3] = { nd->hi[0] - nd->lo[0], nd->hi[1] - nd->lo[1], nd->hi[2] - nd->lo[2] };
    g_axis = ext[0] > ext[1] ? (ext[0] > ext[2] ? 0 : 2) : (ext[1] > ext[2] ? 1 : 2);
    qsort(g_tri + first, (size_t)n, sizeof(Tri), cmp_tri);
    int l = g_nnode;
    g_nnode += 2;
    nd->first = l;
    nd->n = 0;
    build(l, first, n / 2);
    build(l + 1, first + n / 2, n - n / 2);
}

static int blocked(const float o[3], const float d[3], float tmax, int set)
{
    float inv[3];
    for (int k = 0; k < 3; k++) inv[k] = 1.0f / (fabsf(d[k]) > 1e-9f ? d[k] : 1e-9f);
    int st[64], sp = 0;
    st[sp++] = 0;
    while (sp) {
        const Node *n = &g_node[st[--sp]];
        float t0 = 0.0f, t1 = tmax;
        for (int k = 0; k < 3; k++) {
            float a = (n->lo[k] - o[k]) * inv[k], b = (n->hi[k] - o[k]) * inv[k];
            t0 = fmaxf(t0, fminf(a, b));
            t1 = fminf(t1, fmaxf(a, b));
        }
        if (t0 > t1) continue;
        if (!n->n) { st[sp++] = n->first; st[sp++] = n->first + 1; continue; }
        for (int i = 0; i < n->n; i++) {
            const Tri *t = &g_tri[n->first + i];
            if (!(t->sets >> set & 1)) continue;
            float p[3] = { d[1] * t->e2[2] - d[2] * t->e2[1], d[2] * t->e2[0] - d[0] * t->e2[2], d[0] * t->e2[1] - d[1] * t->e2[0] };
            float det = t->e1[0] * p[0] + t->e1[1] * p[1] + t->e1[2] * p[2];
            if (fabsf(det) < 1e-9f) continue;
            float id = 1.0f / det, s[3] = { o[0] - t->a[0], o[1] - t->a[1], o[2] - t->a[2] };
            float u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) * id;
            if (u < 0.0f || u > 1.0f) continue;
            float q[3] = { s[1] * t->e1[2] - s[2] * t->e1[1], s[2] * t->e1[0] - s[0] * t->e1[2], s[0] * t->e1[1] - s[1] * t->e1[0] };
            float v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * id;
            if (v < 0.0f || u + v > 1.0f) continue;
            float h = (t->e2[0] * q[0] + t->e2[1] * q[1] + t->e2[2] * q[2]) * id;
            if (h > 0.0f && h < tmax && det * (float)t->side >= 0.0f && tri_solid(t, u, v)) return 1;
        }
    }
    return 0;
}

/* raio primario: distancia e triangulo mais perto */
static const Tri *hit(const float o[3], const float d[3], int set, int light, float *best)
{
    const Tri *r = NULL;
    int st[64], sp = 0;
    st[sp++] = 0;
    while (sp) {
        const Node *n = &g_node[st[--sp]];
        float t0 = 0.0f, t1 = *best;
        for (int k = 0; k < 3; k++) {
            float iv = 1.0f / (fabsf(d[k]) > 1e-9f ? d[k] : 1e-9f), a = (n->lo[k] - o[k]) * iv, b = (n->hi[k] - o[k]) * iv;
            t0 = fmaxf(t0, fminf(a, b));
            t1 = fminf(t1, fmaxf(a, b));
        }
        if (t0 > t1) continue;
        if (!n->n) { st[sp++] = n->first; st[sp++] = n->first + 1; continue; }
        for (int i = 0; i < n->n; i++) {
            const Tri *t = &g_tri[n->first + i];
            if (!(t->sets >> set & 1)) continue;
            float p[3] = { d[1] * t->e2[2] - d[2] * t->e2[1], d[2] * t->e2[0] - d[0] * t->e2[2], d[0] * t->e2[1] - d[1] * t->e2[0] };
            float det = t->e1[0] * p[0] + t->e1[1] * p[1] + t->e1[2] * p[2];
            if (fabsf(det) < 1e-9f) continue;
            float id = 1.0f / det, s[3] = { o[0] - t->a[0], o[1] - t->a[1], o[2] - t->a[2] };
            float u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) * id;
            float q[3] = { s[1] * t->e1[2] - s[2] * t->e1[1], s[2] * t->e1[0] - s[0] * t->e1[2], s[0] * t->e1[1] - s[1] * t->e1[0] };
            float v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * id, h = (t->e2[0] * q[0] + t->e2[1] * q[1] + t->e2[2] * q[2]) * id;
            if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f && h > 0.0f && h < *best &&
                (!light || det * (float)t->side >= 0.0f) && tri_solid(t, u, v)) { *best = h; r = t; }
        }
    }
    return r;
}

/* fracao visivel da luz: 9 raios para pontos a ate 1 cm dela. A sombra das barras coladas no holofote cai na parede com o
 * tamanho da distancia entre vertices; com um raio so, cada vertice ficava todo aceso ou todo apagado */
static float light_vis(const float q[3], const float d[3], float dist, int dir, int set)
{
    if (dir) return blocked(q, d, dist - 1.0f, set) ? 0.0f : 1.0f;
    int a = fabsf(d[0]) < 0.6f ? 0 : 1, vis = 0;
    float x[3] = { 0, 0, 0 }, r[3], u[3], l = 0;
    x[a] = 1.0f;
    for (int k = 0; k < 3; k++) { r[k] = d[(k + 1) % 3] * x[(k + 2) % 3] - d[(k + 2) % 3] * x[(k + 1) % 3]; l += r[k] * r[k]; }
    l = 1.0f / sqrtf(l);
    for (int k = 0; k < 3; k++) r[k] *= l;
    for (int k = 0; k < 3; k++) u[k] = d[(k + 1) % 3] * r[(k + 2) % 3] - d[(k + 2) % 3] * r[(k + 1) % 3];
    for (int i = 0; i < 9; i++) {
        float t = (float)i * 2.399963f, ra = sqrtf((float)i / 8.0f), e[3], n = 0;
        for (int k = 0; k < 3; k++) { e[k] = d[k] * dist + (r[k] * cosf(t) + u[k] * sinf(t)) * ra; n += e[k] * e[k]; }
        n = sqrtf(n);
        for (int k = 0; k < 3; k++) e[k] /= n;
        vis += !blocked(q, e, dist - 1.0f, set);
    }
    return (float)vis / 9.0f;
}

/* "PROBE conjunto x y z nx ny nz": contribuicao de cada luz no ponto e o que a bloqueia */
static void probe(const PkScene *sc, char **a)
{
    int set = atoi(a[0]);
    float p[3], n[3];
    for (int k = 0; k < 3; k++) { p[k] = (float)atof(a[1 + k]); n[k] = (float)atof(a[4 + k]); }
    for (int i = 0; i < sc->nlights; i++) {
        const PkSceneLight *l = &sc->lights[i];
        float c[3], d[3], dist;
        if (!pk_light_level_in_set(sc, l->level, set) || !pk_light_eval(l, p, n, c, d, &dist)) continue;
        printf("PROBE luz %d %s tipo %d I %.0f pos(%.0f %.0f %.0f) dist %.0f: %.3f %.3f %.3f", i, sc->levels[l->level], l->type, l->intensity,
               l->pos[0], l->pos[1], l->pos[2], dist, c[0], c[1], c[2]);
        float q[3], left = dist - 1.0f;
        for (int k = 0; k < 3; k++) q[k] = p[k] + n[k] * 0.5f + d[k] * 0.5f;
        for (int h = 0, last = -1; l->shadows && h < 40 && left > 0.0f; h++) {
            float b = left;
            const Tri *t = hit(q, d, set, 1, &b);
            if (!t) break;
            if (t->inst != last) printf(" | %s a %.0f", strrchr(sc->meshes[t->inst].mesh, '/') + 1, dist - left + b);
            last = t->inst;
            for (int k = 0; k < 3; k++) q[k] += d[k] * (b + 0.05f);
            left -= b + 0.05f;
        }
        printf("\n");
    }
}

/* gabarito: a cena em cinza (albedo 0,3) com as luzes do conjunto, por raios; "RENDER conjunto x y z yaw pitch saida.ppm" */
static void render(const PkScene *sc, char **a)
{
    enum { W = 480, H = 272 };
    int set = atoi(a[0]);
    float o[3] = { (float)atof(a[1]), (float)atof(a[2]), (float)atof(a[3]) }, y = (float)atof(a[4]) / 57.29578f, pt = (float)atof(a[5]) / 57.29578f;
    float f[3] = { cosf(y) * cosf(pt), sinf(y) * cosf(pt), sinf(pt) }, r[3] = { -sinf(y), cosf(y), 0 };
    float up[3] = { -cosf(y) * sinf(pt), -sinf(y) * sinf(pt), cosf(pt) }, th = tanf(40.0f / 57.29578f);
    static uint8_t img[H][W][3];
#pragma omp parallel for schedule(dynamic, 4) num_threads(omp_get_num_procs() / 2 + 1)
    for (int j = 0; j < H; j++)
        for (int i = 0; i < W; i++) {
            float d[3], l = 0, u = ((float)i + 0.5f) / W * 2 - 1, v = 1 - ((float)j + 0.5f) / H * 2, best = 1e6f, sum[3] = { 0, 0, 0 }, c[3];
            for (int k = 0; k < 3; k++) { d[k] = f[k] + r[k] * u * th + up[k] * v * th * H / W; l += d[k] * d[k]; }
            for (int k = 0; k < 3; k++) d[k] /= sqrtf(l);
            const Tri *t = hit(o, d, set, 0, &best);
            if (!t) continue;
            float p[3], n[3], nl = 0, dd = 0;
            for (int k = 0; k < 3; k++) {
                p[k] = o[k] + d[k] * best;
                n[k] = t->e1[(k + 1) % 3] * t->e2[(k + 2) % 3] - t->e1[(k + 2) % 3] * t->e2[(k + 1) % 3];
                nl += n[k] * n[k];
                dd += n[k] * d[k];
            }
            for (int k = 0; k < 3; k++) n[k] *= (dd > 0 ? -1.0f : 1.0f) / sqrtf(nl);
            for (int q = 0; q < sc->nlights; q++) {
                float ld[3], dist, s[3];
                if (!pk_light_level_in_set(sc, sc->lights[q].level, set) || !pk_light_eval(&sc->lights[q], p, n, c, ld, &dist)) continue;
                for (int k = 0; k < 3; k++) s[k] = p[k] + n[k] * 0.5f + ld[k] * 0.5f;
                float vs = sc->lights[q].shadows ? light_vis(s, ld, dist, sc->lights[q].type == PK_LIGHT_DIRECTIONAL, set) : 1.0f;
                if (vs <= 0.0f) continue;
                for (int k = 0; k < 3; k++) c[k] *= vs;
                for (int k = 0; k < 3; k++) sum[k] += c[k];
            }
            for (int k = 0; k < 3; k++) sum[k] *= 0.3f * pk_light_exposure(set);
            pk_light_tonemap(sum, c);
            for (int k = 0; k < 3; k++) img[j][i][k] = (uint8_t)(c[k] * 255.0f + 0.5f);
        }
    FILE *fp = fopen(a[6], "wb");
    if (!fp) return;
    fprintf(fp, "P6 %d %d 255\n", W, H);
    fwrite(img, 1, sizeof(img), fp);
    fclose(fp);
}

int main(int argc, char **argv)
{
    if (argc < 5) { printf("uso: light_bake <utoc> <global.utoc> <schema.bin> <saida>\n"); return 1; }
    static const float t0c[2][3] = { { 4.270625f, 1.04f, 2.725625f }, { 30.53125f, 0.0f, 11.24875f } };   /* bottlelight / 16 */
    for (int i = 0; i < 2; i++) {
        float o[3];
        pk_light_tonemap(t0c[i], o);
        printf("curva de tom: %.3f %.3f %.3f (tonemap_ue.py: %s)\n", o[0], o[1], o[2], i ? "1 0,934 1" : "1 0,887 0,963");
    }
    PkIoStore ios, gl;
    static PkSchema s;
    static PkScene sc;
    if (pk_ios_open(&ios, argv[1]) || pk_ios_open(&gl, argv[2]) || pk_schema_load(&s, argv[3], &gl)) return 1;
    double t0 = omp_get_wtime();
    snprintf(g_conv, sizeof(g_conv), "%s", argv[3]);   /* data_out: a pasta do schema.bin */
    char *sl = strrchr(g_conv, '/');
    if (sl) *sl = 0; else snprintf(g_conv, sizeof(g_conv), ".");
    pk_scene_add_level(&sc, &ios, &s, MAIN_MAP, PK_SCENE_ALWAYS_LOADED);
    pk_scene_add_level(&sc, &ios, &s, FAM_MAP, 0);
    if (argc >= 7 && !strcmp(argv[5], "TEXLZ")) return texlz(&ios, argv[4], argv[6]);   /* tudo comprimido sem perda (pk_texlz.h) */
    if (argc >= 7 && !strcmp(argv[5], "TEXSMALL")) return texsmall(&ios, argv[4], argv[6]);   /* texturas ja reduzidas (pk_texpack.h) */
    if (argc >= 6 && !strcmp(argv[5], "LOOK")) {   /* tabelas do visual por nivel (pk_lookdata.h), relidas para conferir */
        uint8_t *px[PK_LD_COUNT];
        int sz[PK_LD_COUNT][2], bad = 0;
        for (int i = 0; i < PK_LD_COUNT; i++)
            if (!(px[i] = pk_lookdata_make(&ios, i, &sz[i][0], &sz[i][1]))) { printf("ERRO: tabela %d\n", i); return 1; }
        if (pk_lookdata_save(argv[4], px, sz) != 0) { printf("ERRO ao gravar\n"); return 1; }
        for (int i = 0; i < PK_LD_COUNT; i++) {
            int w = 0, h = 0;
            uint8_t *d = pk_lookdata_load(argv[4], i, &w, &h);
            int eq = d && w == sz[i][0] && h == sz[i][1] && !memcmp(d, px[i], (size_t)w * (size_t)h * 4);
            printf("tabela %d: %dx%d %s\n", i, w, h, eq ? "relida igual" : "ERRO");
            bad |= !eq;
            free(d);
        }
        return bad;
    }
    if (argc >= 6 && !strcmp(argv[5], "COLLIDE")) {   /* so a colisao pronta (pk_collide.h); a cena aqui e a mesma do load_world */
        PkCollide *c = pk_collide_build(&ios, &s, &sc), *b = NULL;
        int ok = pk_collide_save(c, &sc, argv[4]) == 0 && (b = pk_collide_load(argv[4], &sc)) && pk_collide_equal(c, b);
        printf("%s: %d triangulos, %s\n", argv[4], pk_collide_tris(c), ok ? "relido igual" : "ERRO");
        return !ok;
    }
    PkCollide *vcol = argc >= 8 && !strcmp(argv[5], "CELLS") ? pk_collide_load(argv[7], &sc) : NULL;   /* antes das luzes: a chave e desta cena */
    pk_light_add_levels(&sc, &ios, &s);
    if (argc >= 7 && !strcmp(argv[5], "TEXPACK")) return texpack(&ios, &s, &sc, argv[4], argv[6]);   /* texturas prontas (pk_texpack.h) */
    if (argc >= 8 && !strcmp(argv[5], "CELLS")) return vc_main(&ios, &s, &sc, vcol, argv + 5);   /* visibilidade por celula (pk_vis.h) */
    for (int i = 0; i < sc.nlights; i++) {
        const PkSceneLight *l = &sc.lights[i];
        printf("luz %-42s tipo %d pos(%.0f %.0f %.0f) dir(%.2f %.2f %.2f) I %.4g%s R %.0f cone %.2f/%.2f sombra %d\n", sc.levels[l->level],
               l->type, l->pos[0], l->pos[1], l->pos[2], l->dir[0], l->dir[1], l->dir[2], l->intensity, l->candelas ? " cd" : "",
               l->radius, l->cos_in, l->cos_out, l->shadows);
    }
    PkBakeInst *bi = calloc((size_t)sc.nmeshes, sizeof(*bi));
    int *mi = calloc((size_t)sc.nmeshes, sizeof(int));
    uint32_t total = 0;
    int db = pk_scene_find_class(&sc, "BP_DrinkBoard"), look = pk_scene_find_class(&sc, "BP_LookPlayerCamera");
    for (int i = 0; i < sc.nmeshes; i++) {
        PkSceneMesh *m = &sc.meshes[i];
        mi[i] = load_mesh(&ios, &s, &sc, m->mesh);
        const Mesh *me = &g_mesh[mi[i]];
        if (me->ok && strstr(m->mesh, "/SM_Shelf01")) {   /* sentido dos triangulos (usado no M_Outline do pk_world) */
            long pos = 0, neg = 0;
            for (uint32_t t = 0; t + 2 < me->md.nindices; t += 3) {
                const float *v[3];
                uint32_t ix = 0;
                for (int k = 2; k >= 0; k--) {
                    ix = me->md.is32 ? ((uint32_t *)me->md.indices)[t + k] : ((uint16_t *)me->md.indices)[t + k];
                    v[k] = &me->md.pos[ix * 3];
                }
                float a[3], b[3], d = 0;
                for (int k = 0; k < 3; k++) { a[k] = v[1][k] - v[0][k]; b[k] = v[2][k] - v[0][k]; }
                for (int k = 0; k < 3; k++)
                    d += (a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3]) * me->md.normal[ix * 4 + k];
                if (d > 0) pos++; else neg++;
            }
            printf("SM_Shelf01: %ld triangulos a favor da normal, %ld contra\n", pos, neg);
        }
        if (me->ok) { g_t0 += me->t0; g_t1 += me->md.nindices / 3; }
        bi[i] = (PkBakeInst){ pk_light_hash(m->mesh), me->ok ? me->md.nverts : 0, total };
        total += bi[i].nverts;
        /* a prateleira das garrafas fica 150 cm acima e desce (pk_glass): calcula na posicao de uso */
        int shelf = db >= 0 && m->owner == sc.actors[db].id;
        if (shelf) m->m[14] -= 150.0f;
        if (!me->ok || m->no_shadow || shelf || (look >= 0 && m->owner == sc.actors[look].id)) continue;
        const float *X = m->m, *Y = X + 4, *Z = X + 8;
        int side = X[0] * (Y[1] * Z[2] - Y[2] * Z[1]) + X[1] * (Y[2] * Z[0] - Y[0] * Z[2]) + X[2] * (Y[0] * Z[1] - Y[1] * Z[0]) < 0.0f ? -1 : 1;
        int sets = 0;
        for (int k = 0; k < PKL_SETS; k++) sets |= pk_light_level_in_set(&sc, m->level, k) << k;
        for (int se = 0; se < me->md.nsections; se++) {
            const PkMeshSection *sec = &me->md.sections[se];
            const char *mat = sec->material >= 0 && sec->material < m->nover && m->over[sec->material][0] ? m->over[sec->material]
                              : sec->material >= 0 && sec->material < me->md.nmats ? me->md.mats[sec->material] : "";
            PkMaterial M;
            int known = mat[0] && pk_mat_resolve(&ios, &s, mat, &M) == 0;
            if (known && (M.blend_mode >= 2 || strstr(mat, "Movie"))) continue;
            /* M_Outline: casco 1 cm maior que so mostra o verso; a malha de dentro ja faz a mesma sombra */
            if (known && strlen(M.root) > 10 && !strcmp(M.root + strlen(M.root) - 10, "/M_Outline")) continue;
            int at = known && M.blend_mode == 1 ? alpha_tex(&ios, M.base_tex) : -1;
            for (int t = 0; t < sec->num_tris; t++) {
                float v[3][3];
                for (int k = 0; k < 3; k++) {
                    size_t ix = (size_t)sec->first_index + (size_t)t * 3 + (size_t)k;
                    uint32_t vi = me->md.is32 ? ((uint32_t *)me->md.indices)[ix] : ((uint16_t *)me->md.indices)[ix];
                    xform(m->m, &me->md.pos[vi * 3], v[k]);
                }
                if (g_ntri == g_captri) { g_captri = g_captri ? g_captri * 2 : 65536; g_tri = realloc(g_tri, (size_t)g_captri * sizeof(Tri)); }
                Tri *T = &g_tri[g_ntri++];
                for (int k = 0; k < 3; k++) { T->a[k] = v[0][k]; T->e1[k] = v[1][k] - v[0][k]; T->e2[k] = v[2][k] - v[0][k]; }
                T->sets = sets;
                T->inst = i;
                T->side = known && M.two_sided > 0 ? 0 : side;
                T->tex = at;
                for (int k = 0; k < 3; k++) {
                    size_t ix = (size_t)sec->first_index + (size_t)t * 3 + (size_t)k;
                    uint32_t vi = me->md.is32 ? ((uint32_t *)me->md.indices)[ix] : ((uint16_t *)me->md.indices)[ix];
                    T->uv[k][0] = me->md.uv[vi * 2]; T->uv[k][1] = me->md.uv[vi * 2 + 1];
                }
            }
        }
    }
    printf("malhas unicas: %u -> %u vertices, indices %u -> %u KB\n", g_v0, g_v1, g_i0 / 1024, g_i1 / 1024);
    printf("cena inteira: %u -> %u triangulos\n", g_t0, g_t1);
    if (argc == 6) {   /* so medir: lista as instancias (nivel, posicao, triangulos) */
        for (int i = 0; i < sc.nmeshes; i++) {
            const Mesh *me = &g_mesh[mi[i]];
            if (me->ok) printf("INST %d nivel %d z %.0f x %.0f y %.0f tris %u %s\n", i, sc.meshes[i].level, sc.meshes[i].m[14], sc.meshes[i].m[12],
                               sc.meshes[i].m[13], me->md.nindices / 3, sc.meshes[i].mesh);
        }
        return 0;
    }
    g_node = malloc((size_t)g_ntri * 2 * sizeof(Node) + sizeof(Node));
    g_nnode = 1;
    build(0, 0, g_ntri);
    printf("%d instancias, %u vertices, %d triangulos de sombra (%.1f s)\n", sc.nmeshes, total, g_ntri, omp_get_wtime() - t0);
    fflush(stdout);
    if (argc >= 13 && !strcmp(argv[5], "PROBE")) { probe(&sc, argv + 6); return 0; }
    if (argc >= 13 && !strcmp(argv[5], "RENDER")) { render(&sc, argv + 6); return 0; }
    uint8_t *out = calloc((size_t)total * PKL_SETS, 4);
    int th = omp_get_num_procs() / 2;
    for (int set = 0; set < PKL_SETS; set++) {
        long lit = 0, over = 0;
        uint8_t *o = out + (size_t)set * total * 4;
#pragma omp parallel for schedule(dynamic, 1) num_threads(th > 0 ? th : 1) reduction(+ : lit, over)
        for (int i = 0; i < sc.nmeshes; i++) {
            const PkSceneMesh *m = &sc.meshes[i];
            if (!bi[i].nverts || !pk_light_level_in_set(&sc, m->level, set)) continue;
            const PkMeshData *md = &g_mesh[mi[i]].md;
            for (uint32_t v = 0; v < md->nverts; v++) {
                float p[3], n[3], sum[3] = { 0, 0, 0 };
                xform(m->m, &md->pos[v * 3], p);
                xnormal(m->m, &md->normal[v * 4], n);
                for (int k = 0; k < sc.nlights; k++) {
                    const PkSceneLight *l = &sc.lights[k];
                    float c[3], d[3], dist;
                    if (!pk_light_level_in_set(&sc, l->level, set) || !pk_light_eval(l, p, n, c, d, &dist)) continue;
                    if (c[0] + c[1] + c[2] < 1e-4f) continue;
                    if (l->shadows) {
                        float q[3];
                        for (int j = 0; j < 3; j++) q[j] = p[j] + n[j] * 0.5f + d[j] * 0.5f;
                        float vs = light_vis(q, d, dist, l->type == PK_LIGHT_DIRECTIONAL, set);
                        if (vs <= 0.0f) continue;
                        for (int j = 0; j < 3; j++) c[j] *= vs;
                    }
                    for (int j = 0; j < 3; j++) sum[j] += c[j];
                }
                uint8_t *q = o + (size_t)(bi[i].first + v) * 4;
                for (int j = 0; j < 3; j++) {
                    float e = powf(sum[j] / PK_LIGHT_MAX, 0.25f) * 255.0f + 0.5f;
                    if (e > 255.0f) { e = 255.0f; over++; }
                    q[j] = (uint8_t)e;
                }
                q[3] = 255;
                lit += sum[0] + sum[1] + sum[2] > 0.01f;
            }
        }
        printf("conjunto %d: %.1f%% dos vertices iluminados, %ld acima do maximo (%.1f s)\n", set, 100.0 * (double)lit / total, over,
               omp_get_wtime() - t0);
        fflush(stdout);
    }
    /* reducao: PK_SIMP = "geo uv luz" muda os limites (cm, cm, 0..255) para experimentar */
    float lg = 0.3f, lu = 0.6f, ll = 20.0f;
    if (getenv("PK_SIMP")) sscanf(getenv("PK_SIMP"), "%f %f %f", &lg, &lu, &ll);
    s_shown_init();
    PkMeshData *nw = calloc((size_t)g_nmesh, sizeof(*nw));
    uint32_t **from = calloc((size_t)g_nmesh, sizeof(*from));
#pragma omp parallel for schedule(dynamic, 1) num_threads(getenv("PK_SIMP_WHY") ? 1 : th > 0 ? th : 1)
    for (int g = 0; g < g_nmesh; g++) {
        if (!g_mesh[g].ok) continue;
        SimpLight L = { malloc((size_t)sc.nmeshes * PKL_SETS * sizeof(uint8_t *)), 0 };
        for (int i = 0; i < sc.nmeshes; i++)
            for (int k = 0; k < PKL_SETS && mi[i] == g; k++)
                if (pk_light_level_in_set(&sc, sc.meshes[i].level, k)) L.ch[L.nch++] = out + ((size_t)k * total + bi[i].first) * 4;
        int c = 0;
        for (int i = 0; i < sc.nmeshes; i++) c += mi[i] == g;
        /* malhas pesadas e repetidas (relevos, castical): mais folga */
        float k2 = (uint32_t)c * g_mesh[g].t0 > 35000 && c > 1 ? 1.8f : 1.0f;
        float sc1 = PK_LIGHT_EDGE / pk_light_mesh_edge(&sc, g_mesh[g].path);
        from[g] = mesh_simplify(&g_mesh[g].md, &L, (SimpLim){ lg * k2 / sc1, lu * k2 / sc1, 2.5f, ll * k2 }, &nw[g]);
        if (getenv("PK_SIMP_WHY")) printf("%s\n", g_mesh[g].path);
        free(L.ch);
    }
    uint32_t nt2 = 0, tot2 = 0;
    PkBakeInst *b2 = calloc((size_t)sc.nmeshes, sizeof(*b2));
    for (int i = 0; i < sc.nmeshes; i++) {
        b2[i] = (PkBakeInst){ bi[i].hash, nw[mi[i]].nverts, tot2 };
        tot2 += b2[i].nverts;
        nt2 += nw[mi[i]].nindices / 3;
    }
    printf("reducao (%.2f cm, uv %.2f cm, luz %.0f): %u -> %u triangulos, %u -> %u vertices (%.1f s)\n", lg, lu, ll, g_t1, nt2, total, tot2,
           omp_get_wtime() - t0);
    for (int g = 0; g < g_nmesh; g++) {
        int c = 0;
        for (int i = 0; i < sc.nmeshes; i++) c += mi[i] == g;
        if (g_mesh[g].ok && (uint32_t)c * nw[g].nindices > 24000)
            printf("  %3d x %6u (%6u, original %6u) %s\n", c, nw[g].nindices / 3, g_mesh[g].md.nindices / 3, g_mesh[g].t0, g_mesh[g].path);
    }
    FILE *f = fopen(argv[4], "wb");
    if (!f) return 1;
    uint32_t h[PK_LIGHT_HEADER / 4] = { 0x424C4B50u, PK_LIGHT_VERSION, (uint32_t)sc.nmeshes, PKL_SETS, tot2, (uint32_t)g_nmesh, 0, 0 };
    fwrite(h, 1, sizeof(h), f);
    fwrite(b2, sizeof(*b2), (size_t)sc.nmeshes, f);
    for (int k = 0; k < PKL_SETS; k++)
        for (int i = 0; i < sc.nmeshes; i++)
            for (uint32_t v = 0; v < b2[i].nverts; v++) fwrite(out + ((size_t)k * total + bi[i].first + from[mi[i]][v]) * 4, 4, 1, f);
    h[6] = (uint32_t)ftell(f);
    uint32_t at = h[6] + (uint32_t)g_nmesh * (uint32_t)sizeof(PkBakeMesh);
    for (int g = 0; g < g_nmesh; g++) {
        const PkMeshData *m = &nw[g];
        PkBakeMesh e;
        memset(&e, 0, sizeof(e));
        e.hash = pk_light_hash(g_mesh[g].path);
        e.nverts = m->nverts; e.nindices = m->nindices; e.is32 = (uint32_t)m->is32;
        e.nsections = (uint32_t)m->nsections; e.nmats = (uint32_t)m->nmats; e.offset = at;
        memcpy(e.bounds, m->bounds, sizeof(e.bounds));
        fwrite(&e, sizeof(e), 1, f);
        at += pk_bake_mesh_size(&e);
    }
    static const uint8_t pad[4];
    for (int g = 0; g < g_nmesh; g++) {
        const PkMeshData *m = &nw[g];
        if (!g_mesh[g].ok) continue;
        fwrite(m->mats, 160, (size_t)m->nmats, f);
        fwrite(m->sections, sizeof(PkMeshSection), (size_t)m->nsections, f);
        fwrite(m->pos, 12, m->nverts, f);
        fwrite(m->normal, 4, m->nverts, f);
        fwrite(m->uv, 8, m->nverts, f);
        size_t n = (size_t)m->nindices * (m->is32 ? 4 : 2);
        fwrite(m->indices, 1, n, f);
        fwrite(pad, 1, (4 - n % 4) % 4, f);
    }
    h[7] = at;
    at += pv_bake(&sc, &ios, &s, mi, nw, th > 0 ? th : 1, f);
    int ok = (uint32_t)ftell(f) == at && !ferror(f);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, sizeof(h), f);
    ok = fclose(f) == 0 && ok;
    printf("%s: %.1f MB%s\n", argv[4], (double)at / 1e6, ok ? "" : " ERRO");
    return ok ? 0 : 1;
}
