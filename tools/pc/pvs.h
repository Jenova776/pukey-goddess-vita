/* Triangulos que podem aparecer (light_bake): desenha a cena por software de cada camera fixa da partida (27 posicoes a ate
 * 0,25 cm x 2 direcoes, 3x a resolucao do Vita). Fora delas (busca, prologo, eventos) o jogo usa a malha inteira: uma lista unica para todo
 * lugar onde a camera cabe so tirava 9%. Marca o triangulo que passa no teste de profundidade em algum pixel e
 * os vizinhos dele. So malha opaca, fixa e comum a todos os conjuntos tapa outra; atores (placar, prateleira, chaves...),
 * contorno e indices de 32 bits ficam com a lista inteira. */
typedef struct { int inst, sec, occ; uint32_t tri0, n; } PvSec;   /* tri0 = 1o triangulo no vetor geral */
typedef struct { float p[3][3]; } PvTri;
typedef struct { const PkScene *sc; PvSec *sec; int nsec; PvTri *tri; uint32_t ntri; float (*bs)[4]; } Pv;

typedef struct { float eye[3], ax[3][3], tx, ty; int w, h; float *z; } PvCam;   /* ax = frente, direita, cima */

static float g_pv_tol;
/* rasteriza um triangulo; test = 0 grava 1/z, 1 = devolve 1 se algum pixel passa */
static int pv_raster(PvCam *c, const PvTri *t, int test)
{
    enum { NEAR_CM = 15 };
    float v[3][3], q[4][3];
    int in = 0, n = 0;
    for (int i = 0; i < 3; i++) {
        float d[3];
        for (int k = 0; k < 3; k++) d[k] = t->p[i][k] - c->eye[k];
        for (int a = 0; a < 3; a++) v[i][a] = d[0] * c->ax[a][0] + d[1] * c->ax[a][1] + d[2] * c->ax[a][2];
        in += v[i][0] >= NEAR_CM;
    }
    if (!in) return 0;
    for (int i = 0; i < 3; i++) {
        const float *a = v[i], *b = v[(i + 1) % 3];
        if (a[0] >= NEAR_CM) memcpy(q[n++], a, 12);
        if ((a[0] >= NEAR_CM) != (b[0] >= NEAR_CM)) {
            float s = (NEAR_CM - a[0]) / (b[0] - a[0]);
            for (int k = 0; k < 3; k++) q[n][k] = a[k] + (b[k] - a[k]) * s;
            n++;
        }
    }
    float s[4][3];
    for (int i = 0; i < n; i++) {
        s[i][2] = 1.0f / q[i][0];
        s[i][0] = (q[i][1] * s[i][2] / c->tx + 1.0f) * 0.5f * (float)c->w;
        s[i][1] = (1.0f - q[i][2] * s[i][2] / c->ty) * 0.5f * (float)c->h;
    }
    for (int f = 2; f < n; f++) {
        const float *A = s[0], *B = s[f - 1], *C = s[f];
        double area = ((double)B[0] - A[0]) * ((double)C[1] - A[1]) - ((double)B[1] - A[1]) * ((double)C[0] - A[0]);
        if (fabs(area) < 1e-9) continue;
        float x0 = fminf(A[0], fminf(B[0], C[0])), x1 = fmaxf(A[0], fmaxf(B[0], C[0]));
        float y0 = fminf(A[1], fminf(B[1], C[1])), y1 = fmaxf(A[1], fmaxf(B[1], C[1]));
        if (x1 < 0 || y1 < 0 || x0 > (float)c->w || y0 > (float)c->h) continue;
        int ix0 = (int)fmaxf(ceilf(x0 - 0.5f), 0), ix1 = (int)fminf(floorf(x1 - 0.5f), (float)(c->w - 1));
        int iy0 = (int)fmaxf(ceilf(y0 - 0.5f), 0), iy1 = (int)fminf(floorf(y1 - 0.5f), (float)(c->h - 1));
        double k = 1.0 / area;
        for (int y = iy0; y <= iy1; y++) {
            double py = y + 0.5;
            float *z = c->z + (size_t)y * (size_t)c->w;
            for (int x = ix0; x <= ix1; x++) {
                double px = x + 0.5;
                double wb = ((px - A[0]) * ((double)C[1] - A[1]) - (py - A[1]) * ((double)C[0] - A[0])) * k;
                double wc = (((double)B[0] - A[0]) * (py - A[1]) - ((double)B[1] - A[1]) * (px - A[0])) * k;
                if (wb < 0 || wc < 0 || wb + wc > 1) continue;
                float iz = (float)(A[2] + (B[2] - A[2]) * wb + (C[2] - A[2]) * wc);
                if (test) { if (iz >= z[x] * g_pv_tol) return 1; }
                else if (iz > z[x]) z[x] = iz;
            }
        }
    }
    return 0;
}

/* masked com textura DXT1 (sem alfa): o pk_world desenha como opaco (get_tex) */
static int pv_no_alpha(PkIoStore *ios, const char *tex)
{
    static char name[256][160];
    static int8_t val[256];
    static int n;
    for (int i = 0; i < n; i++) if (!strcmp(name[i], tex)) return val[i];
    int r = 0;
    char p[256];
    pk_game_path_to_ios(tex, p, sizeof(p));
    int idx = tex[0] ? pk_ios_find(ios, p) : -1;
    uint8_t *b = NULL;
    size_t sz = 0;
    if (idx >= 0 && pk_ios_read_all(ios, (uint32_t)idx, &b, &sz) == 0) {
        for (size_t i = 0; i + 7 < sz && !r; i++) r = !memcmp(b + i, "PF_DXT1", 8);
    }
    free(b);
    if (n < 256) { snprintf(name[n], 160, "%s", tex); val[n++] = (int8_t)r; }
    return r;
}

static float g_pv_tol = 0.998f;
static void pv_view(const Pv *P, PvCam *c, uint8_t *seen)
{
    memset(c->z, 0, (size_t)c->w * (size_t)c->h * 4);
    float nx = 1.0f / sqrtf(1 + c->tx * c->tx), ny = 1.0f / sqrtf(1 + c->ty * c->ty);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < P->nsec; i++) {
            const PvSec *e = &P->sec[i];
            if ((!pass && !e->occ) || !e->n) continue;
            float d[3], v[3], r = P->bs[i][3];
            for (int k = 0; k < 3; k++) d[k] = P->bs[i][k] - c->eye[k];
            for (int a = 0; a < 3; a++) v[a] = s_dot(d, c->ax[a]);
            if (v[0] + r < 15 || (fabsf(v[1]) - v[0] * c->tx) * nx > r || (fabsf(v[2]) - v[0] * c->ty) * ny > r) continue;
            for (uint32_t t = e->tri0; t < e->tri0 + e->n; t++) {
                if (!pass) pv_raster(c, &P->tri[t], 0);
                else if (!seen[t] && pv_raster(c, &P->tri[t], 1)) seen[t] = 1;   /* corrida benigna: so grava 1 */
            }
        }
}

/* grava o bloco (pk_light.h, PkPvsHead) em 'f'; devolve bytes */
static uint32_t pv_bake(const PkScene *sc, PkIoStore *ios, PkSchema *s, const int *mi, const PkMeshData *nw, int nth, FILE *f)
{
    double t0 = omp_get_wtime();
    Pv P = { sc, NULL, 0, NULL, 0, NULL };
    uint32_t cap = 0;
    uint8_t *full = NULL;
    int *why = NULL;
    for (int i = 0; i < sc->nmeshes; i++) {
        const PkSceneMesh *m = &sc->meshes[i];
        const PkMeshData *d = &nw[mi[i]];
        int dyn = d->is32, common = 1;
        for (int a = 0; a < sc->nactors; a++) dyn |= m->owner && sc->actors[a].id == m->owner;
        for (int k = 0; k < m->nover; k++) dyn |= strstr(m->over[k], "MI_KEY_I_") != NULL;   /* chaves: sw_keys_tick esconde */
        for (int k = 0; k < PKL_SETS; k++) common &= pk_light_level_in_set(sc, m->level, k);
        for (int e = 0; e < (d->nverts ? d->nsections : 0); e++) {
            const PkMeshSection *q = &d->sections[e];
            const char *mat = q->material >= 0 && q->material < m->nover && m->over[q->material][0] ? m->over[q->material]
                              : q->material >= 0 && q->material < d->nmats ? d->mats[q->material] : "";
            PkMaterial M;
            memset(&M, 0, sizeof(M));
            int known = mat[0] && pk_mat_resolve(ios, s, mat, &M) == 0;
            P.sec = realloc(P.sec, (size_t)(P.nsec + 1) * sizeof(PvSec));
            P.bs = realloc(P.bs, (size_t)(P.nsec + 1) * sizeof(*P.bs));
            full = realloc(full, (size_t)P.nsec + 1);
            PvSec *S = &P.sec[P.nsec];
            *S = (PvSec){ i, e, known && (M.blend_mode == 0 || (M.blend_mode == 1 && pv_no_alpha(ios, M.base_tex))) && !dyn && common && !strstr(mat, "Movie"), P.ntri, (uint32_t)q->num_tris };
            why = realloc(why, (size_t)(P.nsec + 1) * sizeof(int));
            why[P.nsec] = known * 1000 + M.blend_mode * 100 + dyn * 10 + common;
            full[P.nsec] = (uint8_t)(dyn || strstr(mat, "Outline") != NULL || strstr(mat, "Movie") != NULL);
            float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
            for (int t = 0; t < q->num_tris; t++) {
                if (P.ntri == cap) P.tri = realloc(P.tri, (size_t)(cap = cap ? cap * 2 : 65536) * sizeof(PvTri));
                PvTri *T = &P.tri[P.ntri++];
                for (int k = 0; k < 3; k++) {
                    size_t ix = (size_t)q->first_index + (size_t)t * 3 + (size_t)k;
                    uint32_t v = d->is32 ? ((uint32_t *)d->indices)[ix] : ((uint16_t *)d->indices)[ix];
                    xform(m->m, &d->pos[v * 3], T->p[k]);
                    for (int a = 0; a < 3; a++) { lo[a] = fminf(lo[a], T->p[k][a]); hi[a] = fmaxf(hi[a], T->p[k][a]); }
                }
            }
            float h[3];
            s_sub(hi, lo, h);
            for (int a = 0; a < 3; a++) P.bs[P.nsec][a] = (lo[a] + hi[a]) * 0.5f;
            P.bs[P.nsec++][3] = sqrtf(s_dot(h, h)) * 0.5f;
        }
    }
    PkPvsHead H;
    memset(&H, 0, sizeof(H));
    H.nview = PK_PVS_VIEWS;
    H.nsec = (uint32_t)P.nsec;
    /* cameras da partida: main_camera (main.c) = BP_Drinker_Player + (0,50,10) + k_main_rig */
    static const float rig[4][4] = { { 0, 10, -10, 0 }, { 0, -28, -15, 0 }, { 60, -93, -5, 0 }, { 0, 10, -10, -15 } };
    const PkSceneActor *pw = &sc->actors[pk_scene_find_class(sc, "BP_Drinker_Player")];
    float rot[3];
    pk_ue_rotator(pw->m, rot);
    uint8_t *seen = calloc(P.ntri + 1, PK_PVS_VIEWS);
    enum { JIT = 54, PW = 2880, PH = 1632 };
#pragma omp parallel for schedule(dynamic, 1) num_threads(nth) collapse(2)
    for (int v = 0; v < 4; v++)
        for (int j = 0; j < JIT; j++) {
            /* a 2a metade repete as posicoes com ate 0,06 grau de giro (outros pixels do mesmo lugar) */
            float w = j >= 27 ? 0.06f : 0.0f, r[3] = { rot[0] + w * sinf((float)j * 2.4f), rot[1] + rig[v][3] + w * cosf((float)j * 2.4f), rot[2] };
            float one[3] = { 1, 1, 1 }, m[16], z3[3] = { 0, 0, 0 };
            pk_ue_transform(z3, r, one, m);
            PvCam c;
            for (int k = 0; k < 3; k++) {
                float p = pw->m[12 + k] + (k == 1 ? 50.0f : k == 2 ? 10.0f : 0.0f) + rig[v][k];
                if (!j) H.pos[v][k] = p;
                c.eye[k] = p + 0.25f * (float)((k == 0 ? j : k == 1 ? j / 3 : j / 9 % 3) % 3 - 1);
                for (int a = 0; a < 3; a++) c.ax[a][k] = m[a * 4 + k];
                if (!j) H.fwd[v][k] = m[k];
            }
            c.tx = tanf(35.0f / 57.29578f) * 1.01f; c.ty = c.tx * PH / PW;
            c.w = PW; c.h = PH;
            c.z = malloc((size_t)PW * PH * 4);
            pv_view(&P, &c, seen + (size_t)v * P.ntri);
            free(c.z);
        }
    /* vizinhos (cantos em comum) e gravacao */
    uint32_t (*tab)[2] = calloc((size_t)P.nsec * PK_PVS_VIEWS + 1, 8);
    uint16_t *ix[PK_PVS_VIEWS];
    uint8_t *kp = calloc(P.ntri + 1, PK_PVS_VIEWS);   /* entrou na lista (conferencia) */
    for (int v = 0; v < PK_PVS_VIEWS; v++) {
        uint8_t *sn = seen + (size_t)v * P.ntri;
        ix[v] = malloc((size_t)P.ntri * 6 + 6);
        uint32_t n = 0, all = 0, kept = 0;
        for (int i = 0; i < P.nsec; i++) {
            const PvSec *e = &P.sec[i];
            const PkMeshData *d = &nw[mi[e->inst]];
            const PkMeshSection *q = &d->sections[e->sec];
            uint32_t *T = tab[v * P.nsec + i], first = n;
            all += e->n;
            if (full[i]) { memset(kp + (size_t)v * P.ntri + e->tri0, 1, e->n); T[1] = 0xFFFFFFFFu; kept += e->n; continue; }
            const uint16_t *src = (const uint16_t *)d->indices + q->first_index;
            uint8_t *used = calloc(d->nverts + 1, 1);
            for (uint32_t t = 0; t < e->n; t++) if (sn[e->tri0 + t]) for (int k = 0; k < 3; k++) used[src[t * 3 + (uint32_t)k]] = 1;
            for (uint32_t t = 0; t < e->n; t++) {
                const uint16_t *c = src + t * 3;
                /* vizinho so entra se divide uma aresta com um visto: 2 cantos usados */
                if (!sn[e->tri0 + t] && used[c[0]] + used[c[1]] + used[c[2]] < 2) continue;
                kp[(size_t)v * P.ntri + e->tri0 + t] = 1;
                memcpy(ix[v] + n, c, 6);
                n += 3;
            }
            free(used);
            T[0] = first;
            T[1] = n - first;
            if (T[1] == e->n * 3) { T[1] = 0xFFFFFFFFu; n = first; }
            kept += T[1] == 0xFFFFFFFFu ? e->n : T[1] / 3;
            if (getenv("PK_SIMP_WHY")) {
                uint32_t c = 0;
                for (uint32_t t = 0; t < e->n; t++) c += sn[e->tri0 + t];
                printf("PVS %d %u %u %u occ%d.b%d %s\n", v, T[1] == 0xFFFFFFFFu ? e->n : T[1] / 3, c, e->n, e->occ, (int)why[i], sc->meshes[e->inst].mesh);
            }
        }
        H.nidx[v] = n;
        printf("  vista %d: %u de %u triangulos (%u indices proprios)\n", v, kept, all, n);
    }
    /* conferencia: cameras sorteadas dentro da folga, na resolucao do Vita; nenhum triangulo visto pode faltar */
    g_pv_tol = 0.99999f;
    uint32_t miss = 0, tot = 0;
#pragma omp parallel for schedule(dynamic, 1) num_threads(nth) reduction(+ : miss, tot)
    for (int q = 0; q < 48; q++) {
        int v = q % 4;
        uint32_t h = (uint32_t)q * 2654435761u + 12345u;
#define RND ((float)((h = h * 1664525u + 1013904223u) >> 8) / 8388608.0f - 1.0f)
        float r[3] = { rot[0] + RND * 0.05f, rot[1] + rig[v][3] + RND * 0.05f, rot[2] }, one[3] = { 1, 1, 1 }, m[16], z3[3] = { 0, 0, 0 };
        pk_ue_transform(z3, r, one, m);
        PvCam c;
        for (int k = 0; k < 3; k++) {
            c.eye[k] = H.pos[v][k] + 0.25f * RND;
            for (int a = 0; a < 3; a++) c.ax[a][k] = m[a * 4 + k];
        }
#undef RND
        c.tx = tanf(35.0f / 57.29578f); c.ty = c.tx * 544.0f / 960.0f;
        c.w = 960; c.h = 544;
        c.z = malloc(960 * 544 * 4);
        uint8_t *sn = calloc(P.ntri + 1, 1);
        pv_view(&P, &c, sn);
        for (uint32_t t = 0; t < P.ntri; t++) if (sn[t]) { tot++; miss += !kp[(size_t)v * P.ntri + t]; }
        free(sn); free(c.z);
    }
    free(kp);
    printf("  conferencia: %u vistos em 48 cameras sorteadas, %u fora da lista\n", tot, miss);
    printf("visibilidade pronta (%.1f s)\n", omp_get_wtime() - t0);
    uint32_t bytes = (uint32_t)sizeof(H);
    fwrite(&H, sizeof(H), 1, f);
    uint32_t *base = calloc((size_t)sc->nmeshes + 1, 4);
    for (int i = P.nsec - 1; i >= 0; i--) base[P.sec[i].inst] = (uint32_t)i;
    fwrite(base, 4, (size_t)sc->nmeshes, f); bytes += (uint32_t)sc->nmeshes * 4;
    free(base);
    fwrite(tab, 8, (size_t)P.nsec * PK_PVS_VIEWS, f); bytes += (uint32_t)P.nsec * PK_PVS_VIEWS * 8;
    static const uint8_t pad[4];
    for (int v = 0; v < PK_PVS_VIEWS; v++) {
        fwrite(ix[v], 2, H.nidx[v], f);
        fwrite(pad, 1, (4 - H.nidx[v] * 2 % 4) % 4, f);
        bytes += (H.nidx[v] * 2 + 3) & ~3u;
        free(ix[v]);
    }
    free(tab); free(seen); free(P.tri); free(P.sec); free(P.bs); free(full); free(why);
    return bytes;
}
