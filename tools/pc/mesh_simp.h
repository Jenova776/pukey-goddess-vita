/* Reducao de malha para o light_bake: colapsa vertice em vertice vizinho (nada de posicao nova) enquanto o erro ACUMULADO
 * ficar abaixo dos limites: distancia a superficie nova, deslocamento da textura (em cm), giro da normal e luz calculada
 * (como aparece na tela, 0..255, num material de albedo 0,4; em todas as instancias e conjuntos). Bordas, costuras de UV/normal e secoes so andam ao longo delas mesmas. */
typedef struct { float geo, uv, nrm, light; } SimpLim;
typedef struct { uint8_t **ch; int nch; } SimpLight;   /* ch[i][v * 4 + 0..2] */

typedef struct { int *t; int n, cap; } SRing;
typedef struct {
    const PkMeshData *m;
    uint32_t (*tri)[3];
    uint8_t  *dead;
    uint32_t *pid;       /* vertice -> posicao soldada (1o vertice com ela) */
    SRing    *ring;      /* por posicao */
    float   (*acc)[4];
    const SimpLight *L;
    SimpLim   lim;
    float     uvcm;
} Simp;

static float g_shown[257];
static void s_shown_init(void)
{
    for (int i = 0; i < 257; i++) {
        float e = (float)i / 255.0f, c[3], o[3];
        c[0] = c[1] = c[2] = 0.4f * e * e * e * e * PK_LIGHT_MAX * pk_light_exposure(PKL_MAIN);
        pk_light_tonemap(c, o);
        g_shown[i] = o[1] * 255.0f;
    }
}
static float s_shown(float x) { int i = (int)x; return g_shown[i] + (g_shown[i + 1] - g_shown[i]) * (x - (float)i); }

static void s_sub(const float *a, const float *b, float o[3]) { for (int k = 0; k < 3; k++) o[k] = a[k] - b[k]; }
static float s_dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void s_cross(const float *a, const float *b, float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}

/* ponto do triangulo mais perto de p (Ericson, Real-Time Collision Detection 5.1.5): baricentricas; devolve dist^2 */
static float s_closest(const float *p, const float *a, const float *b, const float *c, float w[3])
{
    float ab[3], ac[3], ap[3], bp[3], cp[3];
    s_sub(b, a, ab); s_sub(c, a, ac); s_sub(p, a, ap); s_sub(p, b, bp); s_sub(p, c, cp);
    float d1 = s_dot(ab, ap), d2 = s_dot(ac, ap), d3 = s_dot(ab, bp), d4 = s_dot(ac, bp), d5 = s_dot(ab, cp), d6 = s_dot(ac, cp);
    float vc = d1 * d4 - d3 * d2, vb = d5 * d2 - d1 * d6, va = d3 * d6 - d5 * d4, v, u;
    if (d1 <= 0 && d2 <= 0) { v = 0; u = 0; }
    else if (d3 >= 0 && d4 <= d3) { v = 1; u = 0; }
    else if (vc <= 0 && d1 >= 0 && d3 <= 0) { v = d1 / (d1 - d3); u = 0; }
    else if (d6 >= 0 && d5 <= d6) { v = 0; u = 1; }
    else if (vb <= 0 && d2 >= 0 && d6 <= 0) { v = 0; u = d2 / (d2 - d6); }
    else if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { u = (d4 - d3) / (d4 - d3 + d5 - d6); v = 1 - u; }
    else { float s = va + vb + vc; if (s <= 0) { v = 0; u = 0; } else { v = vb / s; u = vc / s; } }
    w[0] = 1 - v - u; w[1] = v; w[2] = u;
    float q[3], e[3];
    for (int k = 0; k < 3; k++) q[k] = a[k] * w[0] + b[k] * w[1] + c[k] * w[2];
    s_sub(p, q, e);
    return s_dot(e, e);
}

#define SMAX 48
typedef struct { uint32_t p; int n; uint32_t wu[2], wn[2]; } SNb;   /* vizinho: triangulos na aresta e cantos nos dois lados */

static int s_neighbors(const Simp *s, uint32_t u, SNb *nb)
{
    int n = 0;
    const SRing *r = &s->ring[u];
    for (int i = 0; i < r->n; i++) {
        const uint32_t *t = s->tri[r->t[i]];
        int c = s->pid[t[0]] == u ? 0 : s->pid[t[1]] == u ? 1 : 2;
        for (int k = 1; k < 3; k++) {
            uint32_t w = t[(c + k) % 3], p = s->pid[w];
            int j = 0;
            while (j < n && nb[j].p != p) j++;
            if (j == n) {
                if (n == SMAX) return -1;
                nb[n++] = (SNb){ p, 0, { 0, 0 }, { 0, 0 } };
            }
            if (nb[j].n == 2) return -1;   /* mais de 2 triangulos na aresta */
            nb[j].wu[nb[j].n] = t[c];
            nb[j].wn[nb[j].n++] = w;
        }
    }
    return n;
}
static int s_crease(const SNb *e) { return e->n == 1 || e->wu[0] != e->wu[1] || e->wn[0] != e->wn[1]; }

/* custo (1 = no limite) de levar a posicao u para o vizinho nb[vi]; err = erro acumulado por canto mapeado */
static float s_cost(const Simp *s, uint32_t u, const SNb *nb, int nn, int vi, float cut, uint32_t map[8][2], int *nmap, float err[8][4])
{
    const float *P = s->m->pos, *pu = &P[u * 3];
    uint32_t v = nb[vi].p;
    const SRing *r = &s->ring[u], *rv = &s->ring[v];
    int nc = 0, other = -1, nm = 0;
    for (int i = 0; i < nn; i++) if (s_crease(&nb[i])) { nc++; if (i != vi) other = i; }
    if (nc && (nc != 2 || !s_crease(&nb[vi]))) return 9;
    if (nc && nb[vi].n != nb[other].n) return 9;
    /* vizinhos em comum = triangulos da aresta */
    int common = 0;
    for (int i = 0; i < nn; i++) {
        if (i == vi) continue;
        int f = 0;
        for (int j = 0; j < rv->n && !f; j++) for (int k = 0; k < 3; k++) f |= s->pid[s->tri[rv->t[j]][k]] == nb[i].p;
        common += f;
    }
    if (common != nb[vi].n) return 9;
    for (int i = 0; i < nb[vi].n; i++) {
        int j = 0;
        while (j < nm && map[j][0] != nb[vi].wu[i]) j++;
        if (j < nm) { if (map[j][1] != nb[vi].wn[i]) return 9; continue; }
        map[nm][0] = nb[vi].wu[i];
        map[nm++][1] = nb[vi].wn[i];
    }
    float gl = 0;
    if (nc) {   /* a borda/costura anda: distancia de u ao segmento novo */
        float w[3];
        gl = s_closest(pu, &P[v * 3], &P[nb[other].p * 3], &P[nb[other].p * 3], w);
    }
    float worst = 0;
    float bd[8], bw[8][3];
    uint32_t bt[8][3];
    for (int j = 0; j < nm; j++) bd[j] = 1e30f;
    for (int i = 0; i < r->n; i++) {
        const uint32_t *t = s->tri[r->t[i]];
        int c = s->pid[t[0]] == u ? 0 : s->pid[t[1]] == u ? 1 : 2;
        uint32_t a = t[(c + 1) % 3], b = t[(c + 2) % 3];
        if (s->pid[a] == v || s->pid[b] == v) continue;
        int j = 0;
        while (j < nm && map[j][0] != t[c]) j++;
        if (j == nm) return 9;
        float e1[3], e2[3], n0[3], n1[3];
        s_sub(&P[a * 3], pu, e1); s_sub(&P[b * 3], pu, e2); s_cross(e1, e2, n0);
        s_sub(&P[a * 3], &P[v * 3], e1); s_sub(&P[b * 3], &P[v * 3], e2); s_cross(e1, e2, n1);
        float l0 = s_dot(n0, n0), l1 = s_dot(n1, n1), d = s_dot(n0, n1), e3[3];
        s_sub(e1, e2, e3);
        float mx = fmaxf(s_dot(e1, e1), fmaxf(s_dot(e2, e2), s_dot(e3, e3)));
        if (l1 <= 1e-5f * mx * mx || (l0 > 0 && (d <= 0 || d * d < 0.25f * l0 * l1))) return 9;   /* fiapo ou giro > 60 graus */
        float w[3], q = s_closest(pu, &P[v * 3], &P[a * 3], &P[b * 3], w);
        if (q < bd[j]) { bd[j] = q; memcpy(bw[j], w, 12); bt[j][0] = map[j][1]; bt[j][1] = a; bt[j][2] = b; }
    }
    for (int j = 0; j < nm; j++) {
        uint32_t o = map[j][0];
        if (bd[j] > 1e29f) {   /* todos os triangulos do canto somem: compara com o vertice de destino */
            bw[j][0] = 1; bw[j][1] = bw[j][2] = 0;
            bt[j][0] = bt[j][1] = bt[j][2] = map[j][1];
            float e[3];
            s_sub(pu, &P[v * 3], e);
            bd[j] = s_dot(e, e);
        }
        float *E = err[j];
        E[0] = s->acc[o][0] + sqrtf(fmaxf(bd[j], gl));
        worst = fmaxf(worst, E[0] / s->lim.geo);
        if (worst > cut) return worst;
        float du[2] = { 0, 0 }, n[3] = { 0, 0, 0 };
        for (int k = 0; k < 2; k++) {
            for (int q = 0; q < 3; q++) du[k] += s->m->uv[bt[j][q] * 2 + (uint32_t)k] * bw[j][q];
            du[k] -= s->m->uv[o * 2 + (uint32_t)k];
        }
        E[1] = s->acc[o][1] + sqrtf(du[0] * du[0] + du[1] * du[1]) * s->uvcm;
        worst = fmaxf(worst, E[1] / s->lim.uv);
        if (worst > cut) return worst;
        float ln = 0, lo = 0, dt = 0;
        for (int k = 0; k < 3; k++) {
            for (int q = 0; q < 3; q++) n[k] += (float)s->m->normal[bt[j][q] * 4 + (uint32_t)k] * bw[j][q];
            float y = s->m->normal[o * 4 + (uint32_t)k];
            ln += n[k] * n[k]; lo += y * y; dt += n[k] * y;
        }
        E[2] = s->acc[o][2] + (ln > 0 && lo > 0 ? 1.0f - dt / sqrtf(ln * lo) : 0);
        worst = fmaxf(worst, E[2] / s->lim.nrm);
        float dl = 0, room = cut * s->lim.light - s->acc[o][3];
        for (int c = 0; c < s->L->nch && dl <= room; c++)
            for (int k = 0; k < 3; k++) {
                const uint8_t *l = s->L->ch[c] + k;
                float x = (float)l[bt[j][0] * 4] * bw[j][0] + (float)l[bt[j][1] * 4] * bw[j][1] + (float)l[bt[j][2] * 4] * bw[j][2];
                dl = fmaxf(dl, fabsf(s_shown(x) - s_shown((float)l[o * 4])));
            }
        E[3] = s->acc[o][3] + dl;
        worst = fmaxf(worst, E[3] / s->lim.light);
        if (worst > cut) return worst;
    }
    *nmap = nm;
    return worst;
}

typedef struct { float c; uint32_t u; } SCand;
static int s_cmp(const void *a, const void *b)
{
    const SCand *x = a, *y = b;
    return x->c < y->c ? -1 : x->c > y->c ? 1 : x->u < y->u ? -1 : x->u > y->u;
}

/* devolve a malha nova em 'o' (vertices na ordem de uso); from[novo] = vertice antigo (malloc) */
static uint32_t *mesh_simplify(const PkMeshData *m, const SimpLight *L, SimpLim lim, PkMeshData *o)
{
    uint32_t nv = m->nverts, nt = m->nindices / 3;
    Simp s = { m, malloc((size_t)nt * 12 + 12), calloc(nt + 1, 1), malloc((size_t)nv * 4 + 4), calloc(nv + 1, sizeof(SRing)),
               calloc(nv + 1, 16), L, lim, 0 };
    for (uint32_t i = 0; i < nt * 3; i++) s.tri[i / 3][i % 3] = m->is32 ? ((const uint32_t *)m->indices)[i] : ((const uint16_t *)m->indices)[i];
    uint32_t hn = 64;
    while (hn < nv * 2) hn *= 2;
    uint32_t *h = calloc(hn, 4);
    for (uint32_t v = 0; v < nv; v++) {
        float p[3];
        for (uint32_t k = 0; k < 3; k++) p[k] = m->pos[v * 3 + k] + 0.0f;   /* -0 = 0 */
        uint32_t b[3];
        memcpy(b, p, 12);
        uint32_t i = (b[0] * 73856093u ^ b[1] * 19349663u ^ b[2] * 83492791u);
        i = (i ^ i >> 15) & (hn - 1);
        while (h[i] && (m->pos[(h[i] - 1) * 3] != p[0] || m->pos[(h[i] - 1) * 3 + 1] != p[1] || m->pos[(h[i] - 1) * 3 + 2] != p[2])) i = (i + 1) & (hn - 1);
        if (!h[i]) h[i] = v + 1;
        s.pid[v] = h[i] - 1;
    }
    free(h);
    /* cantos separados so pela normal (que o Vita nao usa com luz calculada) viram um, com a luz media, quando a luz deles e
     * parecida; malha toda facetada (3 vertices por triangulo) sempre junta. APROXIMACAO: sombreado liso no lugar de facetado */
    int facet = nv > nt * 5 / 2;
    uint32_t *nx = malloc((size_t)nv * 4 + 4), *rep = malloc((size_t)nv * 4 + 4), *cnt = calloc(nv + 1, 4);
    for (uint32_t v = 0; v < nv; v++) {   /* lista por posicao: pid -> proximos */
        rep[v] = v;
        nx[v] = 0;
        if (s.pid[v] != v) { nx[v] = nx[s.pid[v]]; nx[s.pid[v]] = v; }
    }
    float *lsum = calloc((size_t)(L->nch ? L->nch : 1) * 3 * 64, 4);
    for (uint32_t p = 0; p < nv; p++) {
        if (s.pid[p] != p || !nx[p]) continue;
        uint32_t g[64];
        int ng = 0;
        for (uint32_t v = p, first = 1; first || v; v = nx[v], first = 0) {
            int j = 0;
            for (; j < ng; j++) {
                uint32_t r = g[j];
                int ok = fabsf(m->uv[r * 2] - m->uv[v * 2]) + fabsf(m->uv[r * 2 + 1] - m->uv[v * 2 + 1]) < 1e-4f;
                if (!facet) for (int c = 0; c < L->nch && ok; c++) for (int k = 0; k < 3; k++) ok &= abs(L->ch[c][r * 4 + (uint32_t)k] - L->ch[c][v * 4 + (uint32_t)k]) <= 48 || fabsf(g_shown[L->ch[c][r * 4 + (uint32_t)k]] - g_shown[L->ch[c][v * 4 + (uint32_t)k]]) < 24.0f;
                if (ok) break;
            }
            if (j == ng) {
                if (ng == 64) break;
                g[ng++] = v;
                memset(lsum + (size_t)j * (size_t)L->nch * 3, 0, (size_t)L->nch * 12);
            }
            rep[v] = g[j];
            cnt[g[j]]++;
            for (int c = 0; c < L->nch; c++) for (int k = 0; k < 3; k++) lsum[(j * L->nch + c) * 3 + k] += L->ch[c][v * 4 + (uint32_t)k];
        }
        for (int j = 0; j < ng; j++)
            for (int c = 0; c < L->nch; c++) for (int k = 0; k < 3; k++) L->ch[c][g[j] * 4 + (uint32_t)k] = (uint8_t)(lsum[(j * L->nch + c) * 3 + k] / (float)cnt[g[j]] + 0.5f);
    }
    for (uint32_t i = 0; i < nt * 3; i++) s.tri[i / 3][i % 3] = rep[s.tri[i / 3][i % 3]];
    free(nx); free(rep); free(cnt); free(lsum);
    double a3 = 0, a2 = 0;
    for (uint32_t t = 0; t < nt; t++) {
        const uint32_t *q = s.tri[t];
        uint32_t p[3] = { s.pid[q[0]], s.pid[q[1]], s.pid[q[2]] };
        if (p[0] == p[1] || p[1] == p[2] || p[0] == p[2]) { s.dead[t] = 1; continue; }
        float e1[3], e2[3], c[3];
        s_sub(&m->pos[q[1] * 3], &m->pos[q[0] * 3], e1); s_sub(&m->pos[q[2] * 3], &m->pos[q[0] * 3], e2); s_cross(e1, e2, c);
        a3 += sqrtf(s_dot(c, c));
        const float *A = &m->uv[q[0] * 2], *B = &m->uv[q[1] * 2], *C = &m->uv[q[2] * 2];
        a2 += fabsf((B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]));
        for (int k = 0; k < 3; k++) {
            SRing *r = &s.ring[p[k]];
            if (r->n == r->cap) r->t = realloc(r->t, (size_t)(r->cap = r->cap ? r->cap * 2 : 8) * 4);
            r->t[r->n++] = (int)t;
        }
    }
    s.uvcm = a2 > 1e-12 ? (float)sqrt(a3 / a2) : 0;
    SCand *cand = malloc((size_t)nv * sizeof(*cand) + sizeof(*cand));
    uint8_t *lock = malloc(nv + 1);
    uint32_t map[8][2];
    float err[8][4];
    int nm;
    for (int pass = 0; pass < 80; pass++) {
        float cut = fminf(1.0f, 0.1f * (float)(pass + 1));
        uint32_t nc = 0, done = 0;
        SNb nb[SMAX];
        for (uint32_t u = 0; u < nv; u++) {
            if (!s.ring[u].n) continue;
            int n = s_neighbors(&s, u, nb);
            float best = cut;
            int ok = 0;
            for (int i = 0; i < n; i++) {
                float c = s_cost(&s, u, nb, n, i, best, map, &nm, err);
                if (c <= best) { best = c; ok = 1; }
            }
            if (ok) cand[nc++] = (SCand){ best, u };
        }
        qsort(cand, nc, sizeof(*cand), s_cmp);
        memset(lock, 0, nv);
        for (uint32_t i = 0; i < nc; i++) {
            uint32_t u = cand[i].u;
            if (lock[u]) continue;
            int n = s_neighbors(&s, u, nb), bi = -1, held = 0;
            for (int k = 0; k < n; k++) held |= lock[nb[k].p];
            if (held || n < 0) continue;
            float best = cut;
            for (int k = 0; k < n; k++) {   /* empate: aresta mais curta */
                float c = s_cost(&s, u, nb, n, k, best, map, &nm, err), e[3], f[3];
                if (c > best) continue;
                if (bi >= 0 && c == best) {
                    s_sub(&m->pos[u * 3], &m->pos[nb[k].p * 3], e);
                    s_sub(&m->pos[u * 3], &m->pos[nb[bi].p * 3], f);
                    if (s_dot(e, e) >= s_dot(f, f)) continue;
                }
                best = c;
                bi = k;
            }
            if (bi < 0 || s_cost(&s, u, nb, n, bi, cut, map, &nm, err) > cut) continue;
            uint32_t v = nb[bi].p;
            for (int k = 0; k < n; k++) lock[nb[k].p] = 1;
            for (int j = 0; j < nm; j++)
                for (int k = 0; k < 4; k++) s.acc[map[j][1]][k] = fmaxf(s.acc[map[j][1]][k], err[j][k]);
            SRing *r = &s.ring[u];
            for (int q = 0; q < r->n; q++) {
                int t = r->t[q], gone = 0;
                for (int k = 0; k < 3; k++) gone |= s.pid[s.tri[t][k]] == v;
                if (gone) {
                    s.dead[t] = 1;
                    for (int k = 0; k < 3; k++) {
                        uint32_t p = s.pid[s.tri[t][k]];
                        if (p == u) continue;
                        SRing *x = &s.ring[p];
                        for (int y = 0; y < x->n; y++) if (x->t[y] == t) { x->t[y] = x->t[--x->n]; break; }
                    }
                    continue;
                }
                for (int k = 0; k < 3; k++)
                    for (int j = 0; j < nm; j++) if (s.tri[t][k] == map[j][0]) { s.tri[t][k] = map[j][1]; break; }
                SRing *x = &s.ring[v];
                if (x->n == x->cap) x->t = realloc(x->t, (size_t)(x->cap = x->cap ? x->cap * 2 : 8) * 4);
                x->t[x->n++] = t;
            }
            r->n = 0;
            done++;
        }
        if (cut >= 1.0f && done * 500 < nc + 500) break;
    }
    if (getenv("PK_SIMP_WHY")) {   /* o que segura os vertices que sobraram */
        int why[8] = { 0 };
        for (uint32_t u = 0; u < nv; u++) {
            SNb nb[SMAX];
            if (!s.ring[u].n) continue;
            int n = s_neighbors(&s, u, nb), nc = 0, w = 0;
            if (n < 0) { why[0]++; continue; }
            for (int i = 0; i < n; i++) nc += s_crease(&nb[i]);
            if (nc && nc != 2) { why[1]++; continue; }
            SimpLim keep = s.lim;
            for (int k = 0; k < 4 && !w; k++) {
                s.lim = keep;
                if (k == 0) s.lim.geo = 1e9f; else if (k == 1) s.lim.uv = 1e9f; else if (k == 2) s.lim.nrm = 1e9f; else s.lim.light = 1e9f;
                for (int i = 0; i < n && !w; i++) if (s_cost(&s, u, nb, n, i, 1, map, &nm, err) <= 1) w = 2 + k;
            }
            s.lim = keep;
            why[w ? w : 6]++;
        }
        printf("PORQUE nv %u aresta>2 %d canto %d forma %d uv %d normal %d luz %d varios %d ", nv, why[0], why[1], why[2], why[3], why[4], why[5], why[6]);
    }
    *o = *m;
    uint32_t *from = malloc((size_t)nv * 4 + 4), *to = malloc((size_t)nv * 4 + 4), *ix = malloc((size_t)nt * 12 + 12), n = 0, k = 0;
    memset(to, 255, (size_t)nv * 4);
    o->sections = malloc((size_t)m->nsections * sizeof(PkMeshSection) + 1);
    for (int e = 0; e < m->nsections; e++) {
        PkMeshSection *q = &o->sections[e];
        *q = m->sections[e];
        uint32_t f = (uint32_t)q->first_index / 3, start = k;
        for (uint32_t t = f; t < f + (uint32_t)q->num_tris && t < nt; t++) {
            if (s.dead[t]) continue;
            for (int c = 0; c < 3; c++) {
                uint32_t v = s.tri[t][c];
                if (to[v] == 0xFFFFFFFFu) { to[v] = n; from[n++] = v; }
                ix[k++] = to[v];
            }
        }
        q->first_index = (int32_t)start;
        q->num_tris = (int32_t)((k - start) / 3);
    }
    o->nverts = n;
    o->nindices = k;
    o->is32 = n > 65536;
    if (!o->is32) for (uint32_t i = 0; i < k; i++) ((uint16_t *)ix)[i] = (uint16_t)ix[i];
    o->indices = ix;
    o->pos = malloc((size_t)n * 12 + 1); o->uv = malloc((size_t)n * 8 + 1); o->normal = malloc((size_t)n * 4 + 1);
    for (uint32_t i = 0; i < n; i++) {
        memcpy(&o->pos[i * 3], &m->pos[from[i] * 3], 12);
        memcpy(&o->uv[i * 2], &m->uv[from[i] * 2], 8);
        memcpy(&o->normal[i * 4], &m->normal[from[i] * 4], 4);
    }
    for (uint32_t i = 0; i < nv; i++) free(s.ring[i].t);
    free(s.tri); free(s.dead); free(s.pid); free(s.ring); free(s.acc); free(cand); free(lock); free(to);
    return from;
}
