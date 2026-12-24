/* Visibilidade por celula (conv/vis.bin, formato no pk_vis.h): "light_bake <utoc> <global> <schema> <saida> CELLS <light.bin> <collide.bin>".
 * Onde a camera pode estar: enchente com o proprio pk_player_update a partir dos pontos de warp (passo de 4 cm), olho = centro + 65 +
 * boom de 25 (banheiro: -15) em todas as direcoes, mais os pontos de SetCameraOffset. Cubos de 10 cm por onde o olho passa = validos;
 * celulas = blocos desses cubos. De cada celula desenha a cena por software (cubo de 6 faces) de muitos pontos sorteados dentro
 * dos cubos validos; entra na lista o triangulo que passa no teste de profundidade e os vizinhos de aresta. So tapa quem e opaco,
 * fixo, sempre desenhado e esta a mais de VC_NEAR cm (o plano proximo do jogo e 15 cm; com o FOV maximo de 110 o canto da tela
 * corta ate 28,9 cm). */
#include "pk_player.h"
#include "pk_vis.h"

enum { VC_FACE = 1024, VC_BLK = 8 };
#define VC_GRP ((int)PK_VIS_GROUP)
#define VC_NEAR 29.0f
#define VC_TOL 0.998f    /* rejeicao por bloco */
#define VC_BIAS 0.1f     /* cm de folga na profundidade */

typedef struct { int inst, sec, occ, full, low, outl, two, blend; const char *mat; uint32_t tri0, n, g0; float lo[3], hi[3]; } VcSec;   /* g0 = 1o grupo de VC_GRP triangulos */   /* low = andar do banheiro */
typedef struct { const PkScene *sc; VcSec *sec; int nsec; float (*p)[9]; uint32_t ntri, ngrp; } Vc;

typedef struct { float z[VC_FACE * VC_FACE], b[(VC_FACE / VC_BLK) * (VC_FACE / VC_BLK)]; float eye[3]; int a, u, v; float s; } VcFace;

static uint32_t vc_rnd(uint32_t *h) { *h ^= *h << 13; *h ^= *h >> 17; *h ^= *h << 5; return *h; }
static float vc_rf(uint32_t *h) { return (float)(vc_rnd(h) >> 8) / 16777216.0f; }

/* ---- ordem dos triangulos ----
 * Fica a do light.bin. Reordenar para a fila de vertices da GPU daria ~13% menos vertices, mas 38 secoes tem faces sobrepostas no mesmo
 * plano: com a profundidade igual quem aparece e o ultimo desenhado, e a imagem mudava (conferido no Vita3K). */
static double vc_acmr(const uint16_t *ix, uint32_t nt, int cache)   /* vertices processados com uma fila de 'cache' */
{
    uint32_t q[64], n = 0;
    double miss = 0;
    memset(q, 255, sizeof(q));
    for (uint32_t i = 0; i < nt * 3; i++) {
        int h = 0;
        for (int k = 0; k < cache; k++) h |= q[k] == ix[i];
        if (!h) { q[n++ % (uint32_t)cache] = ix[i]; miss++; }
    }
    return miss;
}

/* secoes da cena, na ordem do pk_world (instancia, secao) */
static void vc_build(Vc *V, const PkScene *sc, PkIoStore *ios, PkSchema *s, const int *mi, const PkMeshData *md)
{
    uint32_t cap = 0;
    V->sc = sc;
    for (int i = 0; i < sc->nmeshes; i++) {
        const PkSceneMesh *m = &sc->meshes[i];
        if (mi[i] < 0) continue;
        const PkMeshData *d = &md[mi[i]];
        /* dyn = o jogo move, esconde ou troca (atores, chaves, armadura e espada do sw_passage_block): nunca tapa outro. A lista de
         * visiveis vale para eles enquanto estao na posicao original (o pk_world confere) */
        int dyn = m->no_main || strstr(m->mesh, "SM_GothicKnight") != NULL, common = 1;
        for (int a = 0; a < sc->nactors; a++) dyn |= m->owner && sc->actors[a].id == m->owner;
        for (int k = 0; k < m->nover; k++) dyn |= strstr(m->over[k], "MI_KEY_I_") != NULL;
        for (int k = 0; k < PKL_SETS; k++) common &= pk_light_level_in_set(sc, m->level, k);
        for (int e = 0; e < d->nsections; e++) {
            const PkMeshSection *q = &d->sections[e];
            const char *mat = q->material >= 0 && q->material < m->nover && m->over[q->material][0] ? m->over[q->material]
                              : q->material >= 0 && q->material < d->nmats ? d->mats[q->material] : "";
            PkMaterial M;
            memset(&M, 0, sizeof(M));
            int known = mat[0] && pk_mat_resolve(ios, s, mat, &M) == 0;
            size_t rl = strlen(M.root);
            int outl = rl > 10 && !strcmp(M.root + rl - 10, "/M_Outline");   /* como o pk_world */
            float grow = 1.0f / sqrtf(m->m[0] * m->m[0] + m->m[1] * m->m[1] + m->m[2] * m->m[2]);
            V->sec = realloc(V->sec, (size_t)(V->nsec + 1) * sizeof(VcSec));
            VcSec *S = &V->sec[V->nsec++];
            *S = (VcSec){ i, e, known && (M.blend_mode == 0 || (M.blend_mode == 1 && pv_no_alpha(ios, M.base_tex))) && !dyn && common &&
                          !strstr(mat, "Movie") && !outl, d->is32 != 0, 0, outl, known ? M.two_sided : 9, known ? M.blend_mode : 9, strdup(mat), V->ntri, (uint32_t)q->num_tris, V->ngrp,
                          { 1e9f, 1e9f, 1e9f }, { -1e9f, -1e9f, -1e9f } };
            V->ngrp += ((uint32_t)q->num_tris + VC_GRP - 1) / VC_GRP;
            for (int t = 0; t < q->num_tris; t++) {
                if (V->ntri == cap) V->p = realloc(V->p, (size_t)(cap = cap ? cap * 2 : 65536) * sizeof(*V->p));
                float *T = V->p[V->ntri++];
                for (int k = 0; k < 3; k++) {
                    size_t ix = (size_t)q->first_index + (size_t)t * 3 + (size_t)k;
                    uint32_t v = d->is32 ? ((uint32_t *)d->indices)[ix] : ((uint16_t *)d->indices)[ix];
                    float l[3];
                    for (uint32_t a = 0; a < 3; a++) l[a] = d->pos[v * 3 + a] + (outl ? (float)d->normal[v * 4 + a] / 127.0f * grow : 0.0f);
                    xform(m->m, l, T + k * 3);
                    for (int a = 0; a < 3; a++) { S->lo[a] = fminf(S->lo[a], T[k * 3 + a]); S->hi[a] = fmaxf(S->hi[a], T[k * 3 + a]); }
                }
            }
        }
        float det = m->m[0] * (m->m[5] * m->m[10] - m->m[6] * m->m[9]) + m->m[1] * (m->m[6] * m->m[8] - m->m[4] * m->m[10]) + m->m[2] * (m->m[4] * m->m[9] - m->m[5] * m->m[8]);
        for (int e = V->nsec - d->nsections; e < V->nsec; e++) if (V->sec[e].outl) V->sec[e].outl = det < 0 ? -1 : 1;
        /* andar: mesma conta do other_floor do pk_world */
        const float *b = d->bounds;
        float c = m->m[2] * b[0] + m->m[6] * b[1] + m->m[10] * b[2] + m->m[14], sm = 0;
        for (int k = 0; k < 3; k++) sm = fmaxf(sm, sqrtf(m->m[k * 4] * m->m[k * 4] + m->m[k * 4 + 1] * m->m[k * 4 + 1] + m->m[k * 4 + 2] * m->m[k * 4 + 2]));
        for (int e = V->nsec - d->nsections; e < V->nsec; e++) V->sec[e].low = c + b[6] * sm < -100.0f ? 1 : c - b[6] * sm > -100.0f ? 0 : 2;
    }
}

/* contorno: so se desenha a face de tras. Na malha da UE (b - a) x (c - a) aponta contra a normal (det da matriz > 0) */
static inline int vc_back(const VcSec *S, const float *t, const float *eye)
{
    float a[3], b[3], c[3], d[3];
    s_sub(t + 3, t, a); s_sub(t + 6, t, b); s_cross(a, b, c); s_sub(t, eye, d);
    return s_dot(c, d) * (float)S->outl < 0.0f;
}

/* triangulo na face: devolve o poligono projetado (x, y, 1/prof) */
static inline int vc_proj(const VcFace *f, const float *t, float nearz, float q[4][3])
{
    float v[3][3];
    int in = 0, n = 0;
    for (int i = 0; i < 3; i++) {
        v[i][0] = (t[i * 3 + f->a] - f->eye[f->a]) * f->s;
        v[i][1] = t[i * 3 + f->u] - f->eye[f->u];
        v[i][2] = t[i * 3 + f->v] - f->eye[f->v];
        in += v[i][0] >= nearz;
    }
    if (!in) return 0;
    for (int k = 1; k < 3; k++) {
        if (v[0][k] > v[0][0] && v[1][k] > v[1][0] && v[2][k] > v[2][0]) return 0;
        if (-v[0][k] > v[0][0] && -v[1][k] > v[1][0] && -v[2][k] > v[2][0]) return 0;
    }
    float c[4][3];
    if (in == 3) { memcpy(c, v, sizeof(v)); n = 3; }
    else for (int i = 0; i < 3; i++) {
        const float *a = v[i], *b = v[(i + 1) % 3];
        if (a[0] >= nearz) memcpy(c[n++], a, 12);
        if ((a[0] >= nearz) != (b[0] >= nearz)) {
            float s = (nearz - a[0]) / (b[0] - a[0]);
            for (int k = 0; k < 3; k++) c[n][k] = a[k] + (b[k] - a[k]) * s;
            n++;
        }
    }
    for (int i = 0; i < n; i++) {
        q[i][2] = 1.0f / c[i][0];
        q[i][0] = (c[i][1] * q[i][2] + 1.0f) * 0.5f * VC_FACE;
        q[i][1] = (c[i][2] * q[i][2] + 1.0f) * 0.5f * VC_FACE;
    }
    return n;
}

/* test 0 = grava 1/z; 1 = 1 se algum pixel tocado passa (conservador); 2 = quantos pixels passam, como a GPU */
static int vc_raster(VcFace *f, float q[4][3], int n, int test)
{
    int cnt = 0;
    for (int g = 2; g < n; g++) {
        const float *A = q[0], *B = q[g - 1], *C = q[g];
        double area = ((double)B[0] - A[0]) * ((double)C[1] - A[1]) - ((double)B[1] - A[1]) * ((double)C[0] - A[0]);
        if (fabs(area) < 1e-9) continue;
        float x0 = fminf(A[0], fminf(B[0], C[0])), x1 = fmaxf(A[0], fmaxf(B[0], C[0]));
        float y0 = fminf(A[1], fminf(B[1], C[1])), y1 = fmaxf(A[1], fmaxf(B[1], C[1]));
        float ex = test == 1 ? 0.5f : 0.0f;   /* teste conservador: qualquer pixel tocado, nao so os de centro coberto */
        int ix0 = (int)fmaxf(ceilf(x0 - 0.5f - ex), 0), ix1 = (int)fminf(floorf(x1 - 0.5f + ex), VC_FACE - 1);
        int iy0 = (int)fmaxf(ceilf(y0 - 0.5f - ex), 0), iy1 = (int)fminf(floorf(y1 - 0.5f + ex), VC_FACE - 1);
        if (ix0 > ix1 || iy0 > iy1) continue;
        float zm = fmaxf(A[2], fmaxf(B[2], C[2]));
        if (test) {   /* todo atras do que ja esta nos blocos? */
            int hid = 1;
            for (int y = iy0 / VC_BLK; y <= iy1 / VC_BLK && hid; y++)
                for (int x = ix0 / VC_BLK; x <= ix1 / VC_BLK && hid; x++) hid = zm < f->b[y * (VC_FACE / VC_BLK) + x] * VC_TOL;
            if (hid) continue;
        }
        double k = 1.0 / area;
        /* wb, wc e 1/z sao lineares em x */
        double bx = ((double)C[1] - A[1]) * k, by = -((double)C[0] - A[0]) * k, cx = -((double)B[1] - A[1]) * k, cy = ((double)B[0] - A[0]) * k;
        double ey[3] = { fabs(by), fabs(cy), fabs(by + cy) };
        double dz = (B[2] - A[2]) * bx + (C[2] - A[2]) * cx;
        for (int y = iy0; y <= iy1; y++) {
            double py = y + 0.5 - A[1], wb0 = py * by - A[0] * bx, wc0 = py * cy - A[0] * cx, l = ix0 + 0.5, r = ix1 + 0.5;
            /* wb >= 0, wc >= 0, wb + wc <= 1 -> faixa de x */
            double co[3][2] = { { bx, wb0 }, { cx, wc0 }, { -bx - cx, 1.0 - wb0 - wc0 } };
            for (int e = 0; e < 3; e++) {
                if (test == 1) co[e][1] += ex * (fabs(co[e][0]) + ey[e]);
                if (co[e][0] > 0) l = fmax(l, -co[e][1] / co[e][0]);
                else if (co[e][0] < 0) r = fmin(r, -co[e][1] / co[e][0]);
                else if (co[e][1] < 0) r = -1;
            }
            if (l > r) continue;
            int a = (int)ceil(l - 0.5), b = (int)floor(r - 0.5);
            float z0 = (float)(A[2] + (B[2] - A[2]) * wb0 + (C[2] - A[2]) * wc0), *z = f->z + (size_t)y * VC_FACE;
            for (int x = a; x <= b; x++) {
                float iz = z0 + (float)(dz * (x + 0.5));
                if (test == 2) cnt += iz >= z[x] * 1.00001f;
                else if (test) { iz = fminf(iz, zm); if (iz * (1.0f + VC_BIAS * z[x]) >= z[x]) return 1; }
                else if (iz > z[x]) z[x] = iz;
            }
        }
    }
    return cnt;
}

static int vc_face_sees(const VcFace *f, const VcSec *S)
{
    float d = f->s > 0 ? S->hi[f->a] - f->eye[f->a] : f->eye[f->a] - S->lo[f->a];
    if (d < 1.0f) return 0;
    if (S->lo[f->u] - f->eye[f->u] > d || f->eye[f->u] - S->hi[f->u] > d) return 0;
    return !(S->lo[f->v] - f->eye[f->v] > d || f->eye[f->v] - S->hi[f->v] > d);
}

/* um ponto de vista: marca em seen os grupos que aparecem; devolve quantos novos */
static int vc_point(const Vc *V, VcFace *f, const float eye[3], uint8_t *seen)
{
    int nw = 0, low = eye[2] < -100.0f;
    float q[4][3];
    memcpy(f->eye, eye, 12);
    for (int face = 0; face < 6; face++) {
        f->a = face / 2; f->u = (f->a + 1) % 3; f->v = (f->a + 2) % 3; f->s = face & 1 ? -1.0f : 1.0f;
        memset(f->z, 0, sizeof(f->z));
        for (int i = 0; i < V->nsec; i++) {
            const VcSec *S = &V->sec[i];
            if (!S->occ || S->low != low || !vc_face_sees(f, S)) continue;
            for (uint32_t t = S->tri0; t < S->tri0 + S->n; t++) {
                int n = vc_proj(f, V->p[t], VC_NEAR, q);
                if (n) vc_raster(f, q, n, 0);
            }
        }
        for (int y = 0; y < VC_FACE / VC_BLK; y++)
            for (int x = 0; x < VC_FACE / VC_BLK; x++) {
                float m = 1e9f;
                for (int j = 0; j < VC_BLK; j++) for (int i = 0; i < VC_BLK; i++) m = fminf(m, f->z[(y * VC_BLK + j) * VC_FACE + x * VC_BLK + i]);
                f->b[y * (VC_FACE / VC_BLK) + x] = m;
            }
        for (int i = 0; i < V->nsec; i++) {
            const VcSec *S = &V->sec[i];
            if (S->full || (S->low != low && S->low != 2) || !vc_face_sees(f, S)) continue;
            for (uint32_t t = S->tri0; t < S->tri0 + S->n; t++) {
                uint32_t g = S->g0 + (t - S->tri0) / VC_GRP;
                if (seen[g] || (S->outl && !vc_back(S, V->p[t], eye))) continue;
                int n = vc_proj(f, V->p[t], 1.0f, q);
                if (n && vc_raster(f, q, n, 1)) { seen[g] = 1; nw++; }
            }
        }
    }
    return nw;
}

/* ---- onde a camera pode estar ---- */
#define VC_VOX PK_VIS_VOX
typedef struct { uint64_t *k; int cap, n; } VcSet;   /* conjunto de chaves (ix, iy, iz) */
static uint64_t vc_key(int x, int y, int z) { return (uint64_t)(uint32_t)(x + 100000) << 40 | (uint64_t)(uint32_t)(y + 100000) << 20 | (uint64_t)(uint32_t)(z + 100000) | 1ull << 63; }
static void vc_unkey(uint64_t k, int o[3]) { o[0] = (int)(k >> 40 & 0x7FFFFF) - 100000; o[1] = (int)(k >> 20 & 0xFFFFF) - 100000; o[2] = (int)(k & 0xFFFFF) - 100000; }
static int vc_add(VcSet *s, uint64_t k)
{
    if (s->n * 2 >= s->cap) {
        VcSet o = *s;
        s->cap = o.cap ? o.cap * 2 : 4096;
        s->k = calloc((size_t)s->cap, 8);
        s->n = 0;
        for (int i = 0; i < o.cap; i++) if (o.k[i]) vc_add(s, o.k[i]);
        free(o.k);
    }
    uint32_t h = (uint32_t)((k * 0x9E3779B97F4A7C15ull) >> 40) & (uint32_t)(s->cap - 1);
    while (s->k[h]) { if (s->k[h] == k) return 0; h = (h + 1) & (uint32_t)(s->cap - 1); }
    s->k[h] = k;
    s->n++;
    return 1;
}

static void vc_eye(VcSet *vox, const float p[3])
{
    vc_add(vox, vc_key((int)floorf(p[0] / VC_VOX), (int)floorf(p[1] / VC_VOX), (int)floorf(p[2] / VC_VOX)));
}

/* enchente: centros da capsula alcancaveis; grava os cubos do olho */
static int vc_flood(const PkScene *sc, const PkCollide *col, VcSet *vox)
{
    VcSet seen = { 0 };
    float (*st)[3] = malloc(sizeof(*st) * 4000000);
    int n = 0, nc = 0;
    static const float rot[3] = { 0, 0, 0 };
    PkPlayer p;
    for (int i = -1; i < sc->nactors; i++) {
        float z[3] = { 0, 0, 94 };
        if (i >= 0 && strcmp(sc->actors[i].cls, "BP_WarpPoint")) continue;
        pk_player_init(&p);
        pk_player_warp(&p, col, i < 0 ? z : &sc->actors[i].m[12], rot);
        printf("  warp %s -> %.0f %.0f %.0f chao %d\n", i < 0 ? "spawn" : sc->actors[i].tag, p.pos[0], p.pos[1], p.pos[2], p.on_floor);
        memcpy(st[n++], p.pos, 12);
    }
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    while (n) {
        float c[3];
        memcpy(c, st[--n], 12);
        if (!vc_add(&seen, vc_key((int)floorf(c[0] / 4), (int)floorf(c[1] / 4), (int)floorf(c[2] / 10)))) continue;
        nc++;
        for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], c[k]); hi[k] = fmaxf(hi[k], c[k]); }
        float boom = c[2] < -100.0f ? PK_PLAYER_BOOM - 40.0f : PK_PLAYER_BOOM;
        for (int a = 0; a <= 12; a++)
            for (int b = 0; b < 24; b++) {
                float t = (float)a * 7.42f / 57.29578f, y = (float)b * 15.0f / 57.29578f;
                float e[3] = { c[0] + boom * sinf(t) * cosf(y), c[1] + boom * sinf(t) * sinf(y), c[2] + PK_PLAYER_CAM_Z + boom * cosf(t) };
                vc_eye(vox, e);
            }
        for (int d = 0; d < 8 && n < 3999990; d++) {
            pk_player_init(&p);
            memcpy(p.pos, c, 12);
            p.on_floor = 1;
            p.control = 1;
            p.yaw = (float)d * 45.0f;
            pk_player_update(&p, col, 4.2f / PK_PLAYER_WALK, 0, 1, 0, 0);
            for (int k = 0; k < 60 && !p.on_floor; k++) pk_player_update(&p, col, 1.0f / 60.0f, 0, 0, 0, 0);
            if (p.on_floor) memcpy(st[n++], p.pos, 12);
        }
    }
    printf("  %d centros, x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f\n", nc, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]);
    free(st);
    free(seen.k);
    return nc;
}

/* cameras de script: partida (k_main_rig do main.c, com as misturas entre elas) e jogador sentado no OP_SitChair (search_camera), com os
 * SetCameraOffset dos scripts (assets_test/cs); o olho anda em linha reta entre a pose e o deslocamento */
static void vc_seg(VcSet *vox, const float a[3], const float b[3])
{
    for (int i = 0; i <= 400; i++) {
        float p[3];
        for (int k = 0; k < 3; k++) p[k] = a[k] + (b[k] - a[k]) * (float)i / 400.0f;
        for (int k = 0; k < 8; k++) {   /* folga de 0,5 cm */
            float q[3] = { p[0] + (k & 1 ? 0.5f : -0.5f), p[1] + (k & 2 ? 0.5f : -0.5f), p[2] + (k & 4 ? 0.5f : -0.5f) };
            vc_eye(vox, q);
        }
    }
}
static void vc_events(const PkScene *sc, const PkCollide *col, VcSet *vox)
{
    static const float off[][3] = { { 0, 0, 0 }, { 20, 0, -20 }, { 20, 0, 0 }, { -2, 0, -21.15f }, { -20, 0, -36.15f }, { 100, -55, 25 }, { 32, 0, -16 }, { 63, 60, -11.15f },
                                    { 70, -45, 10 }, { 90, -60, 10 }, { 90, -60, 50 } };
    static const float rig[4][4] = { { 0, 10, -10, 0 }, { 0, -28, -15, 0 }, { 60, -93, -5, 0 }, { 0, 10, -10, -15 } };
    enum { NO = sizeof(off) / sizeof(off[0]) };
    const PkSceneActor *pw = &sc->actors[pk_scene_find_class(sc, "BP_Drinker_Player")];
    float r0[3], one[3] = { 1, 1, 1 }, z3[3] = { 0, 0, 0 }, e[5][NO][3];
    pk_ue_rotator(pw->m, r0);
    for (int v = 0; v < 5; v++) {
        float r[3] = { r0[0], r0[1], r0[2] }, m[16], b[3];
        if (v < 4) {
            r[1] += rig[v][3];
            for (int k = 0; k < 3; k++) b[k] = pw->m[12 + k] + (k == 1 ? 50.0f : k == 2 ? 10.0f : 0.0f) + rig[v][k];
        } else {
            PkPlayer p;
            for (int i = 0; i < sc->nactors; i++)
                if (!strcmp(sc->actors[i].cls, "BP_WarpPoint") && !strcmp(sc->actors[i].tag, "OP_SitChair")) {
                    pk_player_init(&p);
                    pk_player_warp(&p, col, &sc->actors[i].m[12], sc->actors[i].has_cam ? sc->actors[i].cam_rot : r0);
                    pk_player_camera(&p, m);
                    memcpy(b, m + 12, 12);
                    r[0] = p.pitch; r[1] = p.yaw; r[2] = 0;
                }
        }
        pk_ue_transform(z3, r, one, m);
        printf("  camera de script %d: %.1f %.1f %.1f yaw %.0f\n", v, b[0], b[1], b[2], r[1]);
        for (int o = 0; o < NO; o++) {
            for (int k = 0; k < 3; k++) e[v][o][k] = b[k] + m[k] * off[o][0] + m[4 + k] * off[o][1] + m[8 + k] * off[o][2];
            vc_seg(vox, b, e[v][o]);
        }
    }
    for (int a = 0; a < 4; a++) for (int b = 0; b < a; b++) for (int o = 0; o < 3; o++) for (int q = 0; q < 3; q++) vc_seg(vox, e[a][o], e[b][q]);
}

typedef struct { int k[3], n, cap; uint64_t *vox; uint8_t *bits; int npt; } VcCell;
/* S = cubos por lado da celula; a altura inteira do andar numa celula so */
static int vc_cells(const VcSet *vox, int S, VcCell **out)
{
    VcCell *c = NULL;
    int n = 0;
    for (int i = 0; i < vox->cap; i++) {
        if (!vox->k[i]) continue;
        int o[3], j;
        vc_unkey(vox->k[i], o);
        int k[3] = { (int)floorf((float)o[0] / (float)S), (int)floorf((float)o[1] / (float)S), o[2] < -10 ? 0 : 1 };
        for (j = 0; j < n && memcmp(c[j].k, k, sizeof(k)); j++);
        if (j == n) { c = realloc(c, (size_t)(n + 1) * sizeof(*c)); memset(&c[n], 0, sizeof(*c)); memcpy(c[n++].k, k, sizeof(k)); }
        if (c[j].n == c[j].cap) c[j].vox = realloc(c[j].vox, (size_t)(c[j].cap = c[j].cap ? c[j].cap * 2 : 64) * 8);
        c[j].vox[c[j].n++] = vox->k[i];
    }
    *out = c;
    return n;
}

/* secao no frustum (caixa contra a piramide) como o visible() do pk_world, mas por instancia */
static int vc_infrustum(const Vc *V, const PkMeshData *md, const int *mi, int inst, const float eye[3], const float ax[3][3], float tx, float ty)
{
    const PkSceneMesh *m = &V->sc->meshes[inst];
    const float *b = md[mi[inst]].bounds;
    float c[3], v[3], sm = 0;
    for (int k = 0; k < 3; k++) {
        c[k] = m->m[k] * b[0] + m->m[4 + k] * b[1] + m->m[8 + k] * b[2] + m->m[12 + k] - eye[k];
        sm = fmaxf(sm, sqrtf(m->m[k * 4] * m->m[k * 4] + m->m[k * 4 + 1] * m->m[k * 4 + 1] + m->m[k * 4 + 2] * m->m[k * 4 + 2]));
    }
    float r = b[6] * sm;
    for (int a = 0; a < 3; a++) v[a] = s_dot(c, ax[a]);
    return v[0] + r >= 0 && (fabsf(v[1]) - v[0] * tx) <= r * sqrtf(1 + tx * tx) && (fabsf(v[2]) - v[0] * ty) <= r * sqrtf(1 + ty * ty);
}

/* ---- pontos e celulas ---- */
typedef struct { uint64_t key; uint8_t *bits; } VcPt;
static int vc_ptcmp(const void *a, const void *b) { uint64_t x = ((const VcPt *)a)->key, y = ((const VcPt *)b)->key; return x < y ? -1 : x > y; }

/* camera sorteada: quantos pixels ficariam errados com a lista (grupos em 'have'); o que faltou entra em 'add' */
/* o triangulo e o da frente em algum pixel onde a lista deixa buraco? */
static int vc_hole(const VcFace *f, const float *zl, float q[4][3], int n)
{
    for (int g = 2; g < n; g++) {
        const float *A = q[0], *B = q[g - 1], *C = q[g];
        double area = ((double)B[0] - A[0]) * ((double)C[1] - A[1]) - ((double)B[1] - A[1]) * ((double)C[0] - A[0]);
        if (fabs(area) < 1e-9) continue;
        int ix0 = (int)fmaxf(ceilf(fminf(A[0], fminf(B[0], C[0])) - 0.5f), 0), ix1 = (int)fminf(floorf(fmaxf(A[0], fmaxf(B[0], C[0])) - 0.5f), VC_FACE - 1);
        int iy0 = (int)fmaxf(ceilf(fminf(A[1], fminf(B[1], C[1])) - 0.5f), 0), iy1 = (int)fminf(floorf(fmaxf(A[1], fmaxf(B[1], C[1])) - 0.5f), VC_FACE - 1);
        for (int y = iy0; y <= iy1; y++)
            for (int x = ix0; x <= ix1; x++) {
                size_t k = (size_t)y * VC_FACE + (size_t)x;
                if (zl[k] >= f->z[k] * 0.99999f) continue;
                double px = x + 0.5 - A[0], py = y + 0.5 - A[1];
                double b = (px * ((double)C[1] - A[1]) - py * ((double)C[0] - A[0])) / area, c = (py * ((double)B[0] - A[0]) - px * ((double)B[1] - A[1])) / area;
                if (b < -1e-6 || c < -1e-6 || b + c > 1 + 1e-6) continue;
                if (A[2] + (B[2] - A[2]) * b + (C[2] - A[2]) * c >= f->z[k] * 0.99999) return 1;
            }
    }
    return 0;
}

static int vc_check(const Vc *V, VcFace *f, const float eye[3], float yaw, float pit, float fov, const uint8_t *have, uint8_t *add, int inside, int set)
{
    float rot[3] = { pit, yaw, 0 }, one[3] = { 1, 1, 1 }, z3[3] = { 0, 0, 0 }, m[16], q[4][3], tx = tanf(fov / 114.59156f), ty = tx * 544 / 960;
    pk_ue_transform(z3, rot, one, m);
    int low = eye[2] < -100.0f, bad = 0;
    memset(f->eye, 0, 12);
    memset(f->z, 0, sizeof(f->z));
    f->a = 0; f->u = 1; f->v = 2; f->s = 1;
    /* zl = so os tapadores que estao na lista. Um tapador que falta esta no proprio z: comparar com o z nao o acusa; vale o buraco zl < z */
    static __thread float *zl;
    if (!zl) zl = malloc(sizeof(f->z));
    for (int pass = -1; pass < 2; pass++) {
        if (!pass) { memcpy(zl, f->z, sizeof(f->z)); memset(f->z, 0, sizeof(f->z)); }
        if (pass > 0) for (int k = 0; k < VC_FACE * VC_FACE; k++) bad += zl[k] < f->z[k] * 0.99999f;
        if (pass > 0) for (int y = 0; y < VC_FACE / VC_BLK; y++)
            for (int x = 0; x < VC_FACE / VC_BLK; x++) {
                float mn = 1e9f;
                for (int j = 0; j < VC_BLK; j++) for (int i = 0; i < VC_BLK; i++) mn = fminf(mn, f->z[(y * VC_BLK + j) * VC_FACE + x * VC_BLK + i]);
                f->b[y * (VC_FACE / VC_BLK) + x] = mn;
            }
        for (int i = 0; i < V->nsec; i++) {
            const VcSec *S = &V->sec[i];
            if (S->full || (pass < 1 && !S->occ) || (S->low != low && S->low != 2)) continue;
            if (!pk_light_level_in_set(V->sc, V->sc->meshes[S->inst].level, set)) continue;
            float c[3], w[3], r = 0;
            for (int k = 0; k < 3; k++) { c[k] = (S->lo[k] + S->hi[k]) * 0.5f - eye[k]; r += (S->hi[k] - S->lo[k]) * (S->hi[k] - S->lo[k]) * 0.25f; }
            r = sqrtf(r);
            for (int k = 0; k < 3; k++) w[k] = s_dot(c, &m[k * 4]);
            if (w[0] + r < 15 || fabsf(w[1]) - w[0] * tx > r * (1 + tx) || fabsf(w[2]) - w[0] * ty > r * (1 + ty)) continue;
            for (uint32_t t = 0; t < S->n; t++) {
                const float *p = V->p[S->tri0 + t];
                uint32_t g = S->g0 + t / VC_GRP;
                if (pass && (have[g >> 3] >> (g & 7) & 1) != (pass < 0)) continue;
                if (pass > 0 && S->occ && !add) continue;   /* ja contado em zl */
                if (pass > 0 && S->outl && !vc_back(S, p, eye)) continue;
                float o[9];
                for (int k = 0; k < 3; k++) {
                    float d[3] = { p[k * 3] - eye[0], p[k * 3 + 1] - eye[1], p[k * 3 + 2] - eye[2] };
                    o[k * 3] = s_dot(d, m); o[k * 3 + 1] = s_dot(d, m + 4) / tx; o[k * 3 + 2] = s_dot(d, m + 8) / ty;
                }
                int n = vc_proj(f, o, 15.0f, q);
                if (!n) continue;
                if (pass > 0 && S->occ) { if (vc_hole(f, zl, q, n)) add[g] = 1; continue; }
                int k = vc_raster(f, q, n, pass > 0 ? 2 : 0);
                if (pass > 0 && k) { bad += k; if (add) add[g] = 1; }
            }
        }
    }
    (void)inside;
    return bad;
}

static int vc_write(const char *path, const Vc *V, const PkScene *sc, const PkMeshData *md, const int *mi, const PkBakeMesh *bm, const uint32_t *lh, const VcCell *cell, int nc, int S, uint32_t nb)
{
    PkVisHead H;
    memset(&H, 0, sizeof(H));
    H.magic = PK_VIS_MAGIC; H.version = PK_VIS_VERSION; H.light = pk_vis_light_key(bm, lh[5], lh[4]);
    H.nmesh = lh[5]; H.ninst = (uint32_t)sc->nmeshes; H.nsec = (uint32_t)V->nsec; H.ngrp = V->ngrp; H.ncell = (uint32_t)nc;
    int lo[3] = { 1 << 20, 1 << 20, 1 << 20 }, hi[3] = { -(1 << 20), -(1 << 20), -(1 << 20) }, zl[2] = { 1 << 20, 1 << 20 }, zh[2] = { -(1 << 20), -(1 << 20) };
    for (int c = 0; c < nc; c++)
        for (int i = 0; i < cell[c].n; i++) {
            int o[3], f;
            vc_unkey(cell[c].vox[i], o);
            for (int k = 0; k < 3; k++) { lo[k] = o[k] < lo[k] ? o[k] : lo[k]; hi[k] = o[k] > hi[k] ? o[k] : hi[k]; }
            f = o[2] < -10;
            zl[f] = o[2] < zl[f] ? o[2] : zl[f]; zh[f] = o[2] > zh[f] ? o[2] : zh[f];
        }
    if (zh[0] - zl[0] > 15 || zh[1] - zl[1] > 15) { printf("ERRO: alturas %d..%d %d..%d\n", zl[0], zh[0], zl[1], zh[1]); return 1; }
    H.x0 = lo[0]; H.y0 = lo[1]; H.nx = (uint32_t)(hi[0] - lo[0] + 1); H.ny = (uint32_t)(hi[1] - lo[1] + 1); H.z0[0] = zl[0]; H.z0[1] = zl[1];
    size_t ng = (size_t)H.nx * H.ny * 2;
    uint16_t *grid = calloc(ng, 2), *zok = calloc(ng, 2);
    for (int c = 0; c < nc; c++)
        for (int i = 0; i < cell[c].n; i++) {
            int o[3];
            vc_unkey(cell[c].vox[i], o);
            int f = o[2] < -10;
            size_t k = ((size_t)f * H.ny + (size_t)(o[1] - H.y0)) * H.nx + (size_t)(o[0] - H.x0);
            grid[k] = (uint16_t)(c + 1);
            zok[k] |= (uint16_t)(1 << (o[2] - zl[f]));
        }
    uint32_t *mesh = malloc(H.nmesh * 4 + 4), *base = malloc(H.ninst * 4 + 4), *g0 = malloc(H.nsec * 4 + 4), *co = malloc(H.ncell * 4 + 4);
    for (uint32_t i = 0; i < H.nmesh; i++) {
        mesh[i] = bm[i].nverts && !md[i].is32 ? H.nidx : 0xFFFFFFFFu;
        if (mesh[i] != 0xFFFFFFFFu) H.nidx += md[i].nindices;
    }
    memset(base, 255, H.ninst * 4);
    for (int i = V->nsec - 1; i >= 0; i--) { if (mesh[mi[V->sec[i].inst]] != 0xFFFFFFFFu) base[V->sec[i].inst] = (uint32_t)i; g0[i] = V->sec[i].g0; }
    g0[V->nsec] = V->ngrp;
    uint8_t *out = malloc((size_t)nc * (nb + nb / 4 + 8));
    for (int c = 0; c < nc; c++) {
        uint32_t tr = 0;
        for (int i = 0; i < V->nsec; i++)
            for (uint32_t g = V->sec[i].g0; g < g0[i + 1]; g++) if (cell[c].bits[g >> 3] >> (g & 7) & 1) tr += PK_VIS_GROUP;
        H.max_tris = tr > H.max_tris ? tr : H.max_tris;
        co[c] = H.bits;
        uint8_t *tag = out + H.bits, *lit = tag + (nb + 3) / 4;
        memset(tag, 0, (nb + 3) / 4);
        for (uint32_t i = 0; i < nb; i++) {
            uint8_t b = cell[c].bits[i];
            if (b == 0xFF) tag[i >> 2] |= (uint8_t)(1 << (i & 3) * 2);
            else if (b) { tag[i >> 2] |= (uint8_t)(2 << (i & 3) * 2); *lit++ = b; }
        }
        H.bits = (uint32_t)(lit - out);
    }
    H.bits = (H.bits + 3) & ~3u;
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    static const uint8_t pad[4];
    fwrite(&H, sizeof(H), 1, f);
    fwrite(mesh, 4, H.nmesh, f); fwrite(base, 4, H.ninst, f); fwrite(g0, 4, H.nsec + 1, f);
    fwrite(grid, 2, ng, f); fwrite(zok, 2, ng, f);
    for (uint32_t i = 0; i < H.nmesh; i++) if (mesh[i] != 0xFFFFFFFFu) fwrite(md[i].indices, 2, md[i].nindices, f);
    fwrite(pad, 1, H.nidx * 2 % 4, f);
    fwrite(co, 4, H.ncell, f);
    fwrite(out, 1, H.bits, f);
    long sz = ftell(f);
    int ok = !ferror(f);
    ok = fclose(f) == 0 && ok;
    printf("%s: %.2f MB (celulas %.2f, %u bytes de mapa cada), ate %u triangulos por celula%s\n", path, (double)sz / 1e6, H.bits / 1e6, nb, H.max_tris, ok ? "" : " ERRO");
    /* releitura: a lista montada pelo codigo do jogo tem de ser a da celula */
    PkVis R;
    int r = pk_vis_load(&R, path, H.light, H.ninst), dif = 0;
    uint8_t *map = malloc(nb + 4);
    uint16_t *buf = malloc((size_t)H.max_tris * 6 + 6);
    for (int c = 0; !r && c < nc; c++) {
        int v[3];
        vc_unkey(cell[c].vox[cell[c].n / 2], v);
        float e[3] = { ((float)v[0] + 0.5f) * VC_VOX, ((float)v[1] + 0.5f) * VC_VOX, ((float)v[2] + 0.5f) * VC_VOX };
        dif += pk_vis_cell(&R, e) != c;
        pk_vis_unpack(&R, c, map);
        dif += memcmp(map, cell[c].bits, nb) != 0;
        for (int i = 0; i < V->nsec; i++) {
            const VcSec *q = &V->sec[i];
            const PkMeshData *d = &md[mi[q->inst]];
            if (R.mesh[mi[q->inst]] == 0xFFFFFFFFu) continue;
            uint32_t n = pk_vis_gather(&R, map, R.base[q->inst] + (uint32_t)q->sec, R.idx + R.mesh[mi[q->inst]] + d->sections[q->sec].first_index, q->n * 3, buf), k = 0;
            for (uint32_t t = 0; t < q->n; t++)
                if (cell[c].bits[(q->g0 + t / PK_VIS_GROUP) >> 3] >> ((q->g0 + t / PK_VIS_GROUP) & 7) & 1) {
                    dif += k + 3 > n || memcmp(buf + k, (const uint16_t *)d->indices + d->sections[q->sec].first_index + t * 3, 6) != 0;
                    k += 3;
                }
            dif += k != n;
        }
    }
    printf("releitura: %s (%d diferencas)\n", r || dif ? "ERRO" : "igual", dif);
    (void)S;
    return !ok || r || dif;
}

/* TESTE <vis.bin> <n> <semente>: so mede, com o arquivo lido pelo codigo do jogo. Metade das cameras: posicao qualquer na caixa das
 * celulas (com 1 m de folga, a maioria fora do que foi calculado); metade: jogador andando ao acaso com o pk_player, camera da busca
 * (com e sem os -40 cm da derrota). FOV 70 a 110, os 4 conjuntos de luz. */
static int vc_test(const Vc *V, const PkCollide *col, const char *path, uint32_t key, int nq, uint32_t seed)
{
    PkVis O;
    int r0 = pk_vis_load(&O, path, key, (uint32_t)V->sc->nmeshes);
    if (r0) { printf("%s nao serve (%d)\n", path, r0); return 1; }
    long ctl = 0, nctl = 0, bad[2] = { 0 }, hist[4] = { 0 };
    int nl[2] = { 0 }, nb[2] = { 0 }, worst[2] = { 0 }, wp[64], nwp = 0;
    for (int i = 0; i < V->sc->nactors && nwp < 64; i++) if (!strcmp(V->sc->actors[i].cls, "BP_WarpPoint")) wp[nwp++] = i;
#pragma omp parallel for schedule(dynamic, 2) num_threads(4)
    for (int q = 0; q < nq; q++) {
        static __thread VcFace *f;
        static __thread uint8_t *map;
        if (!f) { f = malloc(sizeof(*f)); map = malloc((O.h.ngrp + 7) / 8 + 4); }
        uint32_t r = 0x2345671u + (uint32_t)q * 104729u + seed * 32452843u;
        for (int k = 0; k < 8; k++) vc_rnd(&r);
        int walk = q & 1, low = vc_rf(&r) < 0.2f;
        float e[3], yaw = vc_rf(&r) * 360, pit = (vc_rf(&r) + vc_rf(&r) - 1) * 85, fov = 70 + (float)(int)(vc_rf(&r) * 5) * 10;
        if (walk) {
            PkPlayer p;
            float rot[3] = { 0, 0, 0 }, m[16];
            pk_player_init(&p);
            pk_player_warp(&p, col, &V->sc->actors[wp[vc_rnd(&r) % (uint32_t)nwp]].m[12], rot);
            p.control = 1;
            for (int s = 0, n = (int)(vc_rnd(&r) % 60); s < n; s++) {
                p.yaw = vc_rf(&r) * 360;
                for (int k = 0; k < 40; k++) pk_player_update(&p, col, 1.0f / 30.0f, 0, 1, 0, 0);
            }
            p.yaw = yaw; p.pitch = pit;
            pk_player_camera(&p, m);
            float o = p.pos[2] < -100.0f || vc_rf(&r) < 0.1f ? -40.0f : 0.0f;
            for (int k = 0; k < 3; k++) e[k] = m[12 + k] + m[8 + k] * o;
        } else {
            e[0] = ((float)O.h.x0 + vc_rf(&r) * (float)O.h.nx) * VC_VOX + (vc_rf(&r) - 0.5f) * 200;
            e[1] = ((float)O.h.y0 + vc_rf(&r) * (float)O.h.ny) * VC_VOX + (vc_rf(&r) - 0.5f) * 200;
            e[2] = ((float)O.h.z0[low] + vc_rf(&r) * 16) * VC_VOX;
        }
        int c = pk_vis_cell(&O, e), k = 0;
        if (c >= 0) {
            pk_vis_unpack(&O, c, map);
            k = vc_check(V, f, e, yaw, pit, fov, map, NULL, 0, q / 2 % PKL_SETS);
            if (q % 40 == 1) {   /* controle: sem 1 em cada 50 grupos da lista o teste tem de acusar */
                for (uint32_t g = (uint32_t)q % 50; g < O.h.ngrp; g += 50) map[g >> 3] &= (uint8_t)~(1u << (g & 7));
                int kc = vc_check(V, f, e, yaw, pit, fov, map, NULL, 0, q / 2 % PKL_SETS);
#pragma omp critical
                { ctl += kc; nctl++; }
            }
        }
#pragma omp critical
        {
            nl[walk] += c >= 0; bad[walk] += k; nb[walk] += k > 0; worst[walk] = k > worst[walk] ? k : worst[walk];
            hist[k == 0 ? 0 : k <= 2 ? 1 : k <= 20 ? 2 : 3]++;
            if (k > 20) printf("  %d pixels: %.1f %.1f %.1f pitch %.1f yaw %.1f fov %.0f conjunto %d\n", k, e[0], e[1], e[2], pit, yaw, fov, q / 2 % PKL_SETS);
        }
    }
    for (int i = 0; i < 2; i++)
        printf("%s: %d cameras, %d com lista (as outras: malha inteira), %d com pixel faltando, %ld pixels, pior %d de 1048576\n", i ? "andando" : "posicao qualquer", nq / 2, nl[i], nb[i], bad[i], worst[i]);
    printf("controle (1 grupo em 50 tirado): %ld pixels em media, %ld cameras\n", nctl ? ctl / nctl : 0, nctl);
    printf("cameras com 0 / 1-2 / 3-20 / mais pixels: %ld %ld %ld %ld\n", hist[0], hist[1], hist[2], hist[3]);
    pk_vis_free(&O);
    return 0;
}

static int vc_main(PkIoStore *ios, PkSchema *s, const PkScene *sc, const PkCollide *col, char **a)
{
    double t0 = omp_get_wtime();
    PkFile *lf = pk_file_open(a[1]);
    uint32_t h[PK_LIGHT_HEADER / 4];
    if (!lf || pk_file_read_at(lf, 0, h, sizeof(h)) || h[1] != PK_LIGHT_VERSION || h[2] != (uint32_t)sc->nmeshes) { printf("ERRO: %s\n", a[1]); return 1; }
    PkBakeMesh *bm = malloc(h[5] * sizeof(*bm));
    pk_file_read_at(lf, h[6], bm, h[5] * sizeof(*bm));
    PkMeshData *md = calloc(h[5], sizeof(*md));
    for (uint32_t i = 0; i < h[5]; i++) {
        uint32_t n = pk_bake_mesh_size(&bm[i]);
        uint8_t *b = malloc(n);
        if (bm[i].nverts && (pk_file_read_at(lf, bm[i].offset, b, n) || pk_bake_mesh_read(&bm[i], b, &md[i]))) { printf("ERRO: malha %u\n", i); return 1; }
        free(b);
    }
    int *mi = malloc((size_t)sc->nmeshes * sizeof(int));
    for (int i = 0; i < sc->nmeshes; i++) {
        uint32_t k = pk_light_hash(sc->meshes[i].mesh), j = 0;
        while (j < h[5] && bm[j].hash != k) j++;
        mi[i] = j < h[5] && bm[j].nverts ? (int)j : -1;
    }
    Vc V = { 0 };
    vc_build(&V, sc, ios, s, mi, md);
    uint32_t occ = 0, full = 0, low = 0;
    for (int i = 0; i < V.nsec; i++) { occ += V.sec[i].occ ? V.sec[i].n : 0; full += V.sec[i].full ? V.sec[i].n : 0; low += V.sec[i].low == 1 ? V.sec[i].n : 0; }
    printf("%d secoes, %u triangulos (%u tapam, %u sempre inteiros, %u no banheiro)\n", V.nsec, V.ntri, occ, full, low);
    for (int i = 0; i < V.nsec; i++) if (V.sec[i].full && V.sec[i].n > 500) printf("  inteiro %6u %s\n", V.sec[i].n, sc->meshes[V.sec[i].inst].mesh);
    if (!col) { printf("ERRO: %s\n", a[2]); return 1; }
    VcSet vox = { 0 };
    vc_flood(sc, col, &vox);
    vc_events(sc, col, &vox);
    if (a[3] && !strcmp(a[3], "TESTE") && a[4] && a[5] && a[6]) return vc_test(&V, col, a[4], pk_vis_light_key(bm, h[5], h[4]), atoi(a[5]), (uint32_t)atoi(a[6]));
    /* MAIS <vis.bin> <pontos por celula> <semente>: parte de um arquivo pronto e so acrescenta pontos sorteados */
    int more = a[3] && !strcmp(a[3], "MAIS") && a[4] && a[5] && a[6];
    int L = more ? 1000 : a[3] ? atoi(a[3]) : 1, S = !more && a[3] && a[4] ? atoi(a[4]) : 4, part = !more && a[3] && a[4] && a[5] ? atoi(a[5]) : 0;
    uint32_t seed = more ? (uint32_t)atoi(a[6]) : 0;
    /* celulas (S cubos de lado) e os cantos de cubos validos de L em L que cada uma usa */
    VcCell *cell;
    int nc = vc_cells(&vox, S, &cell);
    VcSet ps = { 0 };
    int np = 0;
    for (int c = 0; c < nc; c++) {
        if (part && c % part) continue;
        for (int i = 0; i < cell[c].n; i++) {
            int o[3];
            vc_unkey(cell[c].vox[i], o);
            for (int k = 0; k < 8; k++) {
                int x = o[0] + (k & 1), y = o[1] + (k >> 1 & 1), z = o[2] + (k >> 2);
                if ((x % L) || (y % L)) continue;
                vc_add(&ps, vc_key(x, y, z));
            }
        }
    }
    VcPt *pt = malloc((size_t)(ps.n + 1) * sizeof(*pt));
    for (int i = 0; i < ps.cap; i++) if (ps.k[i]) pt[np++].key = ps.k[i];
    qsort(pt, (size_t)np, sizeof(*pt), vc_ptcmp);
    uint32_t nb = (V.ngrp + 7) / 8;
    printf("%d cubos validos, %d celulas de %d cm, %d pontos, %u grupos (%.1f s)\n", vox.n, nc, S * 10, np, V.ngrp, omp_get_wtime() - t0);
    fflush(stdout);
#pragma omp parallel num_threads(4)
    {
        VcFace *f = malloc(sizeof(*f));
        uint8_t *seen = malloc(V.ngrp + 1);
#pragma omp for schedule(dynamic, 4)
        for (int i = 0; i < np; i++) {
            int o[3];
            vc_unkey(pt[i].key, o);
            float e[3] = { (float)o[0] * VC_VOX, (float)o[1] * VC_VOX, (float)o[2] * VC_VOX };
            memset(seen, 0, V.ngrp + 1);
            vc_point(&V, f, e, seen);
            pt[i].bits = calloc(nb, 1);
            for (uint32_t g = 0; g < V.ngrp; g++) pt[i].bits[g >> 3] |= (uint8_t)(seen[g] << (g & 7));
        }
        free(f); free(seen);
    }
    printf("pontos prontos (%.1f s)\n", omp_get_wtime() - t0);
    fflush(stdout);
    for (int c = 0; c < nc; c++) {
        if (part && c % part) continue;
        uint8_t *b = cell[c].bits = calloc(nb, 1);
        for (int i = 0; i < cell[c].n; i++) {
            int o[3];
            vc_unkey(cell[c].vox[i], o);
            for (int k = 0; k < 8; k++) {
                int x = o[0] + (k & 1), y = o[1] + (k >> 1 & 1), z = o[2] + (k >> 2);
                if ((x % L) || (y % L)) continue;
                VcPt w = { vc_key(x, y, z), NULL }, *r = bsearch(&w, pt, (size_t)np, sizeof(*pt), vc_ptcmp);
                for (uint32_t j = 0; j < nb; j++) b[j] |= r->bits[j];
                cell[c].npt++;
            }
        }
    }
    if (more) {
        PkVis O;
        if (pk_vis_load(&O, a[4], pk_vis_light_key(bm, h[5], h[4]), (uint32_t)sc->nmeshes) || O.h.ncell != (uint32_t)nc || O.h.ngrp != V.ngrp) { printf("%s nao serve\n", a[4]); return 1; }
        uint8_t *mp = malloc(nb + 4);
        for (int c = 0; c < nc; c++) { pk_vis_unpack(&O, c, mp); memcpy(cell[c].bits, mp, nb); }
        free(mp);
        pk_vis_free(&O);
        if (a[7] && !strcmp(a[7], "VIZINHAS")) {   /* folga: cada celula leva tambem o que as 8 em volta (mesmo andar) veem */
            uint8_t **nw = calloc((size_t)nc, sizeof(*nw));
            for (int c = 0; c < nc; c++) {
                int o[3], u[3];
                nw[c] = malloc(nb);
                memcpy(nw[c], cell[c].bits, nb);
                vc_unkey(cell[c].vox[0], o);
                for (int d = 0; d < nc; d++) {
                    vc_unkey(cell[d].vox[0], u);
                    int dx = (int)floorf((float)o[0] / (float)S) - (int)floorf((float)u[0] / (float)S), dy = (int)floorf((float)o[1] / (float)S) - (int)floorf((float)u[1] / (float)S);
                    if (d == c || abs(dx) > 1 || abs(dy) > 1 || abs(o[2] - u[2]) > 30) continue;
                    for (uint32_t j = 0; j < nb; j++) nw[c][j] |= cell[d].bits[j];
                }
            }
            for (int c = 0; c < nc; c++) { free(cell[c].bits); cell[c].bits = nw[c]; }
            free(nw);
        }
    }
    if (more && getenv("PK_POSE")) {   /* "x y z pitch yaw fov conjunto": o que a lista perde nesta camera; e quem esta na frente do que a lista nao tem */
        float e[3], pi, ya, fo;
        int set, c = -1;
        sscanf(getenv("PK_POSE"), "%f %f %f %f %f %f %d", &e[0], &e[1], &e[2], &pi, &ya, &fo, &set);
        for (int i = 0; i < nc && c < 0; i++) for (int k = 0; k < cell[i].n; k++) if (cell[i].vox[k] == vc_key((int)floorf(e[0] / VC_VOX), (int)floorf(e[1] / VC_VOX), (int)floorf(e[2] / VC_VOX))) c = i;
        VcFace *f = malloc(sizeof(*f));
        uint8_t *add = calloc(V.ngrp + 1, 1);
        printf("celula %d: %d pixels errados\n", c, vc_check(&V, f, e, ya, pi, fo, cell[c].bits, add, 0, set));
        for (int j = 0; j < V.nsec; j++) {   /* tira um tapador de cada vez */
            if (!V.sec[j].occ) continue;
            V.sec[j].occ = 0;
            int k = vc_check(&V, f, e, ya, pi, fo, cell[c].bits, NULL, 0, set);
            V.sec[j].occ = 1;
            if (k > 500) printf("  sem %s (secao %d, inst %d, %s, dono %x): %d\n", sc->meshes[V.sec[j].inst].mesh, V.sec[j].sec, V.sec[j].inst, V.sec[j].mat, (unsigned)sc->meshes[V.sec[j].inst].owner, k);
        }
        return 0;
    }
    /* mais pontos, sorteados no volume da celula */
#pragma omp parallel num_threads(4)
    {
        VcFace *f = malloc(sizeof(*f));
        uint8_t *seen = malloc(V.ngrp + 1);
#pragma omp for schedule(dynamic, 1)
        for (int c = 0; c < nc; c++) {
            if (part && c % part) continue;
            uint32_t r = 0x51AB123u + (uint32_t)c * 7919u + seed * 15485863u;
            for (uint32_t g = 0; g < V.ngrp; g++) seen[g] = cell[c].bits[g >> 3] >> (g & 7) & 1;
            for (int q = 0; q < (more ? atoi(a[5]) : cell[c].npt < 8 ? 14 - cell[c].npt : 6); q++) {
                int v[3];
                float e[3];
                for (int k = 0; k < 4; k++) vc_rnd(&r);
                vc_unkey(cell[c].vox[vc_rnd(&r) % (uint32_t)cell[c].n], v);
                for (int k = 0; k < 3; k++) e[k] = ((float)v[k] + vc_rf(&r)) * VC_VOX;
                vc_point(&V, f, e, seen);
            }
            for (uint32_t g = 0; g < V.ngrp; g++) cell[c].bits[g >> 3] |= (uint8_t)(seen[g] << (g & 7));
        }
        free(f); free(seen);
    }
    printf("celulas prontas (%.1f s)\n", omp_get_wtime() - t0);
    fflush(stdout);
    /* cameras sorteadas: pixels que faltariam. As 3 primeiras rodadas ensinam (o que faltou entra na lista), a ultima so mede */
    int nq = part ? 400 : 3000, R = part ? 1 : 4;
    for (int rd = 0; rd < R; rd++) {
        double nfull = 0, ncut = 0;
        long bad = 0;
        int nbad = 0, worst = 0;
#pragma omp parallel for schedule(dynamic, 4) num_threads(4) reduction(+ : nfull, ncut, bad, nbad) reduction(max : worst)
        for (int q = 0; q < nq; q++) {
            static __thread VcFace *f;
            static __thread uint8_t *add;
            if (!f) { f = malloc(sizeof(*f)); add = malloc(V.ngrp + 1); }
            uint32_t r = 0x7654321u + (uint32_t)(q + rd * nq) * 104729u + seed * 32452843u;
            for (int k = 0; k < 8; k++) vc_rnd(&r);
            int c, v[3];
            do c = (int)(vc_rnd(&r) % (uint32_t)nc); while (part && c % part);
            vc_unkey(cell[c].vox[vc_rnd(&r) % (uint32_t)cell[c].n], v);
            float e[3], yaw = vc_rf(&r) * 360, pit = (vc_rf(&r) + vc_rf(&r) - 1) * 80, fov = q % 8 ? 80 : 110;
            for (int k = 0; k < 3; k++) e[k] = ((float)v[k] + vc_rf(&r)) * VC_VOX;
            int set = q % 3 == 0 ? PKL_EVENT000 : q % 3 == 1 ? PKL_SEARCH : PKL_MAIN;
            memset(add, 0, V.ngrp);
            int k = vc_check(&V, f, e, yaw, pit, fov, cell[c].bits, add, 0, set);
            bad += k; nbad += k > 0; worst = k > worst ? k : worst;
            float rot[3] = { pit, yaw, 0 }, one[3] = { 1, 1, 1 }, z3[3] = { 0, 0, 0 }, m[16], ax[3][3], tx = tanf(fov / 114.59156f);
            pk_ue_transform(z3, rot, one, m);
            for (int j = 0; j < 3; j++) for (int g = 0; g < 3; g++) ax[g][j] = m[g * 4 + j];
            for (int i = 0; i < V.nsec; i++) {
                const VcSec *s = &V.sec[i];
                if (s->low != 2 && s->low != (e[2] < -100)) continue;
                if (!pk_light_level_in_set(sc, sc->meshes[s->inst].level, set) || !vc_infrustum(&V, md, mi, s->inst, e, ax, tx, tx * 544 / 960)) continue;
                nfull += s->n;
                for (uint32_t g = 0; g < (s->n + VC_GRP - 1) / VC_GRP; g++)
                    if (cell[c].bits[(s->g0 + g) >> 3] >> ((s->g0 + g) & 7) & 1) ncut += g * VC_GRP + VC_GRP <= s->n ? VC_GRP : s->n % VC_GRP;
            }
            if (k && rd < R - 1)
#pragma omp critical
                for (uint32_t g = 0; g < V.ngrp; g++) cell[c].bits[g >> 3] |= (uint8_t)(add[g] << (g & 7));
        }
        printf("%d cameras: triangulos %.0f -> %.0f; pixels errados %ld em %d cameras (pior %d de 1048576) (%.1f s)\n", nq, nfull / nq, ncut / nq, bad, nbad, worst, omp_get_wtime() - t0);
        fflush(stdout);
    }
    /* vistas conhecidas: entrada do bar do modo de medicao (vista 1) e as pesadas do log do aparelho; com e sem a lista */
    static const float kv[][5] = { { 539.6f, 17.7f, 184, -160, 80 }, { 0, 40, 170, -90, 70 }, { 20, 40, 150, -90, 70 }, { 0, 20, 184, -90, 80 }, { 300, -30, 184, 180, 80 }, { 0, 0, 184, 0, 80 } };
    for (int q = 0; q < (int)(sizeof(kv) / sizeof(kv[0])); q++) {
        int c = -1, o[3] = { (int)floorf(kv[q][0] / VC_VOX), (int)floorf(kv[q][1] / VC_VOX), (int)floorf(kv[q][2] / VC_VOX) };
        for (int i = 0; i < nc && c < 0; i++) for (int k = 0; k < cell[i].n; k++) if (cell[i].vox[k] == vc_key(o[0], o[1], o[2])) c = i;
        float rot[3] = { 0, kv[q][3], 0 }, one[3] = { 1, 1, 1 }, z3[3] = { 0, 0, 0 }, m[16], ax[3][3], tx = tanf(kv[q][4] / 114.59156f);
        pk_ue_transform(z3, rot, one, m);
        for (int j = 0; j < 3; j++) for (int g = 0; g < 3; g++) ax[g][j] = m[g * 4 + j];
        uint32_t t0n = 0, t1n = 0, d0 = 0, d1 = 0;
        double v0 = 0, v1 = 0;
        uint16_t *b = malloc(3000000);
        for (int i = 0; i < V.nsec && c >= 0; i++) {
            const VcSec *s = &V.sec[i];
            const PkMeshData *d = &md[mi[s->inst]];
            if (s->low == 1 || sc->meshes[s->inst].no_main || !pk_light_level_in_set(sc, sc->meshes[s->inst].level, q ? PKL_MAIN : PKL_EVENT000) || !vc_infrustum(&V, md, mi, s->inst, kv[q], ax, tx, tx * 544 / 960)) continue;
            const uint16_t *ix = (const uint16_t *)d->indices + d->sections[s->sec].first_index;
            uint32_t n = 0;
            for (uint32_t k = 0; k < s->n; k++)
                if (cell[c].bits[(s->g0 + k / PK_VIS_GROUP) >> 3] >> ((s->g0 + k / PK_VIS_GROUP) & 7) & 1) memcpy(b + n++ * 3, ix + k * 3, 6);
            t0n += s->n; d0++; t1n += n; d1 += n > 0;
            v0 += vc_acmr(ix, s->n, 16); v1 += vc_acmr(b, n, 16);
        }
        free(b);
        printf("vista (%.0f %.0f %.0f yaw %.0f fov %.0f) celula %d: desenhos %u -> %u, triangulos %u -> %u, vertices processados (fila de 16) %.0f -> %.0f\n", kv[q][0], kv[q][1], kv[q][2], kv[q][3], kv[q][4], c,
               d0, d1, t0n, t1n, v0, v1);
    }
    return part ? 0 : vc_write(a[0 - 1], &V, sc, md, mi, bm, h, cell, nc, S, nb);
}
