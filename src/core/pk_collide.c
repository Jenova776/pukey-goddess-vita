#include "pk_collide.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_smesh.h"
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define CL_LOG pk_logf
#else
#define CL_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define CELL 64.0f   /* lado da celula da grade (cm) */

typedef struct {
    float   v[9];
    float   n[3];
    float   zmin, zmax;
    uint8_t level;
} Tri;

struct PkCollide {
    Tri      *tri;
    int       ntri, cap;
    uint32_t *stamp;      /* visita por consulta (um triangulo pode estar em varias celulas) */
    uint32_t  qid;
    float     ox, oy;
    int       nx, ny;
    int      *cstart;     /* nx*ny + 1 */
    int      *cidx;
    uint32_t  levels;
    float     box[2][3];  /* pk_collide_set_box */
    int       box_on;
};

/* ---------- montagem ---------- */

typedef struct {
    float *t;      /* triangulos locais (9 floats cada) */
    int    n, cap;
    int    block;  /* perfil padrao do BodySetup bloqueia */
} LocalGeom;

static int lg_push(LocalGeom *g, const float a[3], const float b[3], const float c[3])
{
    if (g->n == g->cap) {
        int nc = g->cap ? g->cap * 2 : 64;
        float *p = realloc(g->t, (size_t)nc * 9 * sizeof(float));
        if (!p) return -1;
        g->t = p;
        g->cap = nc;
    }
    float *d = g->t + (size_t)g->n * 9;
    memcpy(d, a, 12);
    memcpy(d + 3, b, 12);
    memcpy(d + 6, c, 12);
    g->n++;
    return 0;
}

/* caixa orientada: centro, eixos (ja escalados pela meia-extensao) */
static void lg_box(LocalGeom *g, const float c[3], const float ax[3], const float ay[3], const float az[3])
{
    float p[8][3];
    for (int i = 0; i < 8; i++) {
        float sx = (i & 1) ? 1.f : -1.f, sy = (i & 2) ? 1.f : -1.f, sz = (i & 4) ? 1.f : -1.f;
        for (int k = 0; k < 3; k++) p[i][k] = c[k] + sx * ax[k] + sy * ay[k] + sz * az[k];
    }
    static const int f[12][3] = { { 0, 2, 1 }, { 1, 2, 3 }, { 4, 5, 6 }, { 5, 7, 6 }, { 0, 1, 4 }, { 1, 5, 4 },
                                  { 2, 6, 3 }, { 3, 6, 7 }, { 0, 4, 2 }, { 2, 4, 6 }, { 1, 3, 5 }, { 3, 7, 5 } };
    for (int i = 0; i < 12; i++) lg_push(g, p[f[i][0]], p[f[i][1]], p[f[i][2]]);
}

static double rdd(const uint8_t *p)
{
    double d;
    memcpy(&d, p, 8);
    return d;
}

static int read_struct(const PkSchema *s, const PkPropVal *v, PkPropVal *out, int max)
{
    if (!v || v->zero || v->p->type != PKP_STRUCT) return 0;
    int cnt = 0;
    const char *err = NULL;
    if (!pk_uprops_read(s, v->p->stype, v->data, v->data + v->size, out, max, &cnt, &err)) return -1;
    return cnt;
}

static int read_elem(const PkSchema *s, const PkPropVal *arr, const uint8_t *el, PkPropVal *out, int max)
{
    const PkSProp *kid = &arr->p->kids[0];
    const uint8_t *e = pk_uprops_skip(s, kid, el, arr->data + arr->size);
    if (!e) return -1;
    int cnt = 0;
    const char *err = NULL;
    if (!pk_uprops_read(s, kid->stype, el, e, out, max, &cnt, &err)) return -1;
    return cnt;
}

static float pf(const PkPropVal *v, int n, const char *name, float def)
{
    const PkPropVal *x = pk_uprops_find(v, n, name);
    return x ? pk_prop_f32(x) : def;
}

static void pv3(const PkPropVal *v, int n, const char *name, float out[3])
{
    const PkPropVal *x = pk_uprops_find(v, n, name);
    out[0] = out[1] = out[2] = 0;
    if (x) pk_prop_vec3(x, out);
}

/* caixa local com rotacao (Rotator) e meia-extensao */
static void elem_box(LocalGeom *g, const float c[3], const float rot[3], const float he[3])
{
    float one[3] = { 1, 1, 1 }, m[16];
    pk_ue_transform(c, rot, one, m);
    float ax[3], ay[3], az[3];
    for (int k = 0; k < 3; k++) { ax[k] = m[k] * he[0]; ay[k] = m[4 + k] * he[1]; az[k] = m[8 + k] * he[2]; }
    lg_box(g, c, ax, ay, az);
}

#define MAX_ELEMS 256

static void agg_geom(const PkSchema *s, const PkPropVal *ag, LocalGeom *g, int *nconv, int *nbox)
{
    static PkPropVal av[16], ev[32];
    int an = read_struct(s, ag, av, 16);
    if (an <= 0) return;
    static const uint8_t *el[MAX_ELEMS];
    const PkPropVal *arr;
    if ((arr = pk_uprops_find(av, an, "ConvexElems"))) {
        int n = pk_prop_array(s, arr, el, MAX_ELEMS);
        if (n > MAX_ELEMS) n = MAX_ELEMS;
        for (int i = 0; i < n; i++) {
            int en = read_elem(s, arr, el[i], ev, 32);
            if (en <= 0) continue;
            const PkPropVal *vd = pk_uprops_find(ev, en, "VertexData");
            const PkPropVal *id = pk_uprops_find(ev, en, "IndexData");
            if (!vd) continue;
            /* Transform do elemento (FTransform: Rotation quat, Translation, Scale3D; ausente = identidade) */
            double q[4] = { 0, 0, 0, 1 }, tr[3] = { 0, 0, 0 }, sc[3] = { 1, 1, 1 };
            {
                static PkPropVal tv[8];
                int tn = read_struct(s, pk_uprops_find(ev, en, "Transform"), tv, 8);
                const PkPropVal *x;
                if (tn > 0 && (x = pk_uprops_find(tv, tn, "Rotation")) && !x->zero && x->size >= 32)
                    for (int j = 0; j < 4; j++) q[j] = rdd(x->data + j * 8);
                if (tn > 0 && (x = pk_uprops_find(tv, tn, "Translation")) && !x->zero && x->size >= 24)
                    for (int j = 0; j < 3; j++) tr[j] = rdd(x->data + j * 8);
                if (tn > 0 && (x = pk_uprops_find(tv, tn, "Scale3D")))
                    for (int j = 0; j < 3; j++) sc[j] = x->zero || x->size < 24 ? 0.0 : rdd(x->data + j * 8);
                double ql = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
                if (ql < 1e-12) { q[0] = q[1] = q[2] = 0; q[3] = 1; }
            }
            int nv = pk_prop_array(s, vd, NULL, 0);
            if (nv <= 0) continue;
            const uint8_t **vp = malloc((size_t)nv * sizeof(*vp));
            float *pos = malloc((size_t)nv * 3 * sizeof(float));
            if (!vp || !pos) { free(vp); free(pos); continue; }
            pk_prop_array(s, vd, vp, nv);
            for (int k = 0; k < nv; k++) {
                /* v' = R(S v) + T (rotacao por quaternion: v + 2w(u x v) + 2u x (u x v)) */
                double v[3];
                for (int j = 0; j < 3; j++) v[j] = rdd(vp[k] + j * 8) * sc[j];
                double t[3] = { 2 * (q[1] * v[2] - q[2] * v[1]), 2 * (q[2] * v[0] - q[0] * v[2]), 2 * (q[0] * v[1] - q[1] * v[0]) };
                double r[3] = { v[0] + q[3] * t[0] + (q[1] * t[2] - q[2] * t[1]), v[1] + q[3] * t[1] + (q[2] * t[0] - q[0] * t[2]),
                                v[2] + q[3] * t[2] + (q[0] * t[1] - q[1] * t[0]) };
                for (int j = 0; j < 3; j++) pos[k * 3 + j] = (float)(r[j] + tr[j]);
            }
            int ni = id ? pk_prop_array(s, id, NULL, 0) : 0;
            if (ni >= 3) {
                const uint8_t **ip = malloc((size_t)ni * sizeof(*ip));
                if (ip) {
                    pk_prop_array(s, id, ip, ni);
                    for (int k = 0; k + 2 < ni; k += 3) {
                        int32_t a, b, c;
                        memcpy(&a, ip[k], 4);
                        memcpy(&b, ip[k + 1], 4);
                        memcpy(&c, ip[k + 2], 4);
                        if (a < 0 || b < 0 || c < 0 || a >= nv || b >= nv || c >= nv) continue;
                        lg_push(g, pos + a * 3, pos + b * 3, pos + c * 3);
                    }
                    free(ip);
                }
            } else {
                /* sem indices: caixa alinhada dos vertices */
                float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
                for (int k = 0; k < nv; k++)
                    for (int j = 0; j < 3; j++) {
                        if (pos[k * 3 + j] < mn[j]) mn[j] = pos[k * 3 + j];
                        if (pos[k * 3 + j] > mx[j]) mx[j] = pos[k * 3 + j];
                    }
                float c[3], ax[3] = { (mx[0] - mn[0]) * .5f, 0, 0 }, ay[3] = { 0, (mx[1] - mn[1]) * .5f, 0 },
                            az[3] = { 0, 0, (mx[2] - mn[2]) * .5f };
                for (int j = 0; j < 3; j++) c[j] = (mn[j] + mx[j]) * .5f;
                lg_box(g, c, ax, ay, az);
            }
            free(vp);
            free(pos);
            (*nconv)++;
        }
    }
    if ((arr = pk_uprops_find(av, an, "BoxElems"))) {
        int n = pk_prop_array(s, arr, el, MAX_ELEMS);
        if (n > MAX_ELEMS) n = MAX_ELEMS;
        for (int i = 0; i < n; i++) {
            int en = read_elem(s, arr, el[i], ev, 32);
            if (en < 0) continue;
            float c[3], r[3], he[3] = { pf(ev, en, "X", 1) * .5f, pf(ev, en, "Y", 1) * .5f, pf(ev, en, "Z", 1) * .5f };
            pv3(ev, en, "Center", c);
            pv3(ev, en, "Rotation", r);
            elem_box(g, c, r, he);
            (*nbox)++;
        }
    }
    if ((arr = pk_uprops_find(av, an, "SphylElems"))) {
        int n = pk_prop_array(s, arr, el, MAX_ELEMS);
        if (n > MAX_ELEMS) n = MAX_ELEMS;
        for (int i = 0; i < n; i++) {
            int en = read_elem(s, arr, el[i], ev, 32);
            if (en < 0) continue;
            float rad = pf(ev, en, "Radius", 1), len = pf(ev, en, "Length", 1);
            float c[3], r[3], he[3] = { rad, rad, len * .5f + rad };
            pv3(ev, en, "Center", c);
            pv3(ev, en, "Rotation", r);
            elem_box(g, c, r, he);
            (*nbox)++;
        }
    }
    if ((arr = pk_uprops_find(av, an, "SphereElems"))) {
        int n = pk_prop_array(s, arr, el, MAX_ELEMS);
        if (n > MAX_ELEMS) n = MAX_ELEMS;
        for (int i = 0; i < n; i++) {
            int en = read_elem(s, arr, el[i], ev, 32);
            if (en < 0) continue;
            float rad = pf(ev, en, "Radius", 1);
            float c[3], r[3] = { 0, 0, 0 }, he[3] = { rad, rad, rad };
            pv3(ev, en, "Center", c);
            elem_box(g, c, r, he);
            (*nbox)++;
        }
    }
}

/* geometria de colisao (local) de um StaticMesh */
static void mesh_geom(PkIoStore *ios, const PkSchema *s, const char *game_path, LocalGeom *g)
{
    memset(g, 0, sizeof(*g));
    g->block = 1;
    char p[256];
    pk_game_path_to_ios(game_path, p, sizeof(p));
    int idx = pk_ios_find(ios, p);
    uint8_t *b = NULL;
    size_t n = 0;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) return;
    PkZenPackage z;
    if (pk_zen_parse(&z, b, n) != 0) { free(b); return; }
    int t_bs = pk_schema_find(s, "BodySetup", 0);
    int ctf = 0, found = 0, nconv = 0, nbox = 0;
    char prof[64] = "";
    static PkPropVal vals[64], iv[64];
    for (uint32_t e = 0; e < z.export_count && t_bs >= 0; e++) {
        const PkZenExport *x = &z.exports[e];
        if (PK_ZEN_IMPORT_TYPE(x->class_index) != 1) continue;
        const char *cn = pk_schema_script_name(s, x->class_index);
        if (!cn || strcmp(cn, "BodySetup")) continue;
        const uint8_t *q = b + z.header_size + x->serial_offset;
        int cnt = 0;
        const char *err = NULL;
        if (!pk_uprops_read(s, t_bs, q, q + x->serial_size, vals, 64, &cnt, &err)) {
            CL_LOG("[COLL] %s: BodySetup ilegivel (%s)", game_path, err ? err : "?");
            break;
        }
        found = 1;
        const PkPropVal *v;
        if ((v = pk_uprops_find(vals, cnt, "CollisionTraceFlag"))) ctf = pk_prop_i32(v);
        int in = read_struct(s, pk_uprops_find(vals, cnt, "DefaultInstance"), iv, 64);
        if (in > 0) {
            const PkPropVal *pn = pk_uprops_find(iv, in, "CollisionProfileName");
            const PkPropVal *ce = pk_uprops_find(iv, in, "CollisionEnabled");
            if (pn) pk_prop_name(pn, &z, prof, sizeof(prof));
            if ((ce && pk_prop_i32(ce) == 0) || !strcmp(prof, "NoCollision") || !strncmp(prof, "Overlap", 7) ||
                !strcmp(prof, "Trigger") || !strcmp(prof, "UI") || !strcmp(prof, "IgnoreOnlyPawn"))
                g->block = 0;
        }
        if (ctf != 3) agg_geom(s, pk_uprops_find(vals, cnt, "AggGeom"), g, &nconv, &nbox);
        break;
    }
    if (found && ctf == 3) {
        PkMeshData md;
        if (pk_smesh_parse_pkg(s, &z, &md) == 0) {
            for (uint32_t i = 0; i + 2 < md.nindices; i += 3) {
                uint32_t a, bb, c;
                if (md.is32) {
                    const uint32_t *ix = md.indices;
                    a = ix[i]; bb = ix[i + 1]; c = ix[i + 2];
                } else {
                    const uint16_t *ix = md.indices;
                    a = ix[i]; bb = ix[i + 1]; c = ix[i + 2];
                }
                if (a >= md.nverts || bb >= md.nverts || c >= md.nverts) continue;
                lg_push(g, md.pos + a * 3, md.pos + bb * 3, md.pos + c * 3);
            }
            pk_smesh_free(&md);
        }
    }
    CL_LOG("[COLL] %s: %s, %d tris%s%s", strrchr(game_path, '/') ? strrchr(game_path, '/') + 1 : game_path,
           !found ? "sem BodySetup" : ctf == 3 ? "complexa" : "simples", g->n, g->block ? "" : " (nao bloqueia: ",
           g->block ? "" : prof);
    pk_zen_free(&z);
    free(b);
}

static int push_tri(PkCollide *c, const float *v, int level)
{
    if (c->ntri == c->cap) {
        int nc = c->cap ? c->cap * 2 : 4096;
        Tri *p = realloc(c->tri, (size_t)nc * sizeof(Tri));
        if (!p) return -1;
        c->tri = p;
        c->cap = nc;
    }
    Tri *t = &c->tri[c->ntri];
    memset(t, 0, sizeof(*t));   /* a folga do struct vai para o collide.bin: saida igual a cada rodada */
    memcpy(t->v, v, sizeof(t->v));
    float e1[3], e2[3];
    for (int k = 0; k < 3; k++) { e1[k] = v[3 + k] - v[k]; e2[k] = v[6 + k] - v[k]; }
    float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
    float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-6f) return 0;   /* degenerado */
    for (int k = 0; k < 3; k++) t->n[k] = n[k] / l;
    t->zmin = fminf(v[2], fminf(v[5], v[8]));
    t->zmax = fmaxf(v[2], fmaxf(v[5], v[8]));
    t->level = (uint8_t)level;
    c->ntri++;
    return 0;
}

PkCollide *pk_collide_build(PkIoStore *ios, const PkSchema *s, const PkScene *sc)
{
    PkCollide *c = calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->levels = 0xFFFFFFFFu;
    /* geometria por mesh (cache local da montagem) */
    typedef struct { const char *path; LocalGeom g; } Ent;
    Ent *ents = calloc((size_t)(sc->nmeshes ? sc->nmeshes : 1), sizeof(Ent));
    int nent = 0;
    for (int i = 0; i < sc->nmeshes; i++) {
        const PkSceneMesh *m = &sc->meshes[i];
        if (m->coll == 0) continue;
        int k;
        for (k = 0; k < nent; k++)
            if (!strcmp(ents[k].path, m->mesh)) break;
        if (k == nent) {
            ents[k].path = m->mesh;
            mesh_geom(ios, s, m->mesh, &ents[k].g);
            nent++;
        }
        LocalGeom *g = &ents[k].g;
        if (!g->n || (m->coll < 0 && !g->block)) continue;
        for (int t = 0; t < g->n; t++) {
            float w[9];
            const float *l = g->t + (size_t)t * 9;
            for (int j = 0; j < 3; j++)
                for (int r = 0; r < 3; r++)
                    w[j * 3 + r] = m->m[r] * l[j * 3] + m->m[4 + r] * l[j * 3 + 1] + m->m[8 + r] * l[j * 3 + 2] + m->m[12 + r];
            push_tri(c, w, m->level);
        }
    }
    for (int k = 0; k < nent; k++) free(ents[k].g.t);
    free(ents);
    /* grade 2D */
    float mn[2] = { 1e30f, 1e30f }, mx[2] = { -1e30f, -1e30f };
    for (int i = 0; i < c->ntri; i++)
        for (int j = 0; j < 3; j++)
            for (int a = 0; a < 2; a++) {
                if (c->tri[i].v[j * 3 + a] < mn[a]) mn[a] = c->tri[i].v[j * 3 + a];
                if (c->tri[i].v[j * 3 + a] > mx[a]) mx[a] = c->tri[i].v[j * 3 + a];
            }
    if (!c->ntri) { mn[0] = mn[1] = 0; mx[0] = mx[1] = 1; }
    /* limita a area (lixo muito longe nao estoura a grade) */
    for (int a = 0; a < 2; a++) {
        if (mn[a] < -20000) mn[a] = -20000;
        if (mx[a] > 20000) mx[a] = 20000;
    }
    c->ox = mn[0];
    c->oy = mn[1];
    c->nx = (int)((mx[0] - mn[0]) / CELL) + 1;
    c->ny = (int)((mx[1] - mn[1]) / CELL) + 1;
    int ncell = c->nx * c->ny;
    c->cstart = calloc((size_t)ncell + 1, sizeof(int));
    c->stamp = calloc((size_t)(c->ntri ? c->ntri : 1), sizeof(uint32_t));
    if (!c->cstart || !c->stamp) { pk_collide_free(c); return NULL; }
    for (int pass = 0; pass < 2; pass++) {
        int *fill = NULL;
        if (pass == 1) {
            for (int i = 0; i < ncell; i++) c->cstart[i + 1] += c->cstart[i];
            c->cidx = malloc((size_t)(c->cstart[ncell] ? c->cstart[ncell] : 1) * sizeof(int));
            fill = calloc((size_t)ncell, sizeof(int));
            if (!c->cidx || !fill) { free(fill); pk_collide_free(c); return NULL; }
        }
        for (int i = 0; i < c->ntri; i++) {
            const float *v = c->tri[i].v;
            float x0 = fminf(v[0], fminf(v[3], v[6])), x1 = fmaxf(v[0], fmaxf(v[3], v[6]));
            float y0 = fminf(v[1], fminf(v[4], v[7])), y1 = fmaxf(v[1], fmaxf(v[4], v[7]));
            int cx0 = (int)floorf((x0 - c->ox) / CELL), cx1 = (int)floorf((x1 - c->ox) / CELL);
            int cy0 = (int)floorf((y0 - c->oy) / CELL), cy1 = (int)floorf((y1 - c->oy) / CELL);
            if (cx0 < 0) cx0 = 0;
            if (cy0 < 0) cy0 = 0;
            if (cx1 >= c->nx) cx1 = c->nx - 1;
            if (cy1 >= c->ny) cy1 = c->ny - 1;
            for (int y = cy0; y <= cy1; y++)
                for (int x = cx0; x <= cx1; x++) {
                    int cell = y * c->nx + x;
                    if (pass == 0) c->cstart[cell + 1]++;
                    else c->cidx[c->cstart[cell] + fill[cell]++] = i;
                }
        }
        free(fill);
    }
    CL_LOG("[COLL] %d triangulos, grade %dx%d (%d refs), %d meshes", c->ntri, c->nx, c->ny, c->cstart[ncell], nent);
    return c;
}

static uint32_t scene_key(const PkScene *sc)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < sc->nmeshes; i++) {
        const PkSceneMesh *m = &sc->meshes[i];
        for (const char *p = m->mesh; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
        h = (h ^ (uint8_t)m->coll) * 16777619u;
        h = (h ^ (uint8_t)m->level) * 16777619u;
    }
    return h;
}

int pk_collide_save(const PkCollide *c, const PkScene *sc, const char *path)
{
    if (!c || !c->ntri) return -1;
    size_t nc = (size_t)(c->nx * c->ny) + 1, nr = (size_t)c->cstart[nc - 1];
    uint32_t h[8] = { 0x4C434B50u, PK_COLLIDE_VERSION, scene_key(sc), (uint32_t)c->ntri, (uint32_t)c->nx, (uint32_t)c->ny, (uint32_t)nr, sizeof(Tri) };
    float o[2] = { c->ox, c->oy };
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int ok = fwrite(h, sizeof(h), 1, f) == 1 && fwrite(o, sizeof(o), 1, f) == 1 && fwrite(c->tri, sizeof(Tri), (size_t)c->ntri, f) == (size_t)c->ntri &&
             fwrite(c->cstart, sizeof(int), nc, f) == nc && fwrite(c->cidx, sizeof(int), nr, f) == nr;
    return fclose(f) == 0 && ok ? 0 : -1;
}

PkCollide *pk_collide_load(const char *path, const PkScene *sc)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint32_t h[8];
    float o[2];
    PkCollide *c = NULL;
    const char *why = "cabecalho";
    if (fread(h, sizeof(h), 1, f) != 1 || fread(o, sizeof(o), 1, f) != 1 || h[0] != 0x4C434B50u || h[1] != PK_COLLIDE_VERSION || h[7] != sizeof(Tri)) goto bad;
    why = "outra cena";
    if (h[2] != scene_key(sc)) goto bad;
    why = "tamanho";
    if (!h[3] || h[3] > 1000000u || !h[4] || !h[5] || h[4] > 1000u || h[5] > 1000u || h[6] > 8000000u) goto bad;
    size_t nc = (size_t)h[4] * h[5] + 1;
    c = calloc(1, sizeof(*c));
    if (!c) goto bad;
    c->levels = 0xFFFFFFFFu;
    c->ntri = c->cap = (int)h[3];
    c->nx = (int)h[4];
    c->ny = (int)h[5];
    c->ox = o[0];
    c->oy = o[1];
    c->tri = malloc((size_t)h[3] * sizeof(Tri));
    c->stamp = calloc(h[3], sizeof(uint32_t));
    c->cstart = malloc(nc * sizeof(int));
    c->cidx = malloc(((size_t)h[6] + 1) * sizeof(int));
    why = "leitura";
    if (!c->tri || !c->stamp || !c->cstart || !c->cidx || fread(c->tri, sizeof(Tri), h[3], f) != h[3] || fread(c->cstart, sizeof(int), nc, f) != nc ||
        fread(c->cidx, sizeof(int), h[6], f) != h[6]) goto bad;
    why = "indices";
    if (c->cstart[0] != 0 || c->cstart[nc - 1] != (int)h[6]) goto bad;
    for (size_t i = 1; i < nc; i++) if (c->cstart[i] < c->cstart[i - 1]) goto bad;
    for (size_t i = 0; i < h[6]; i++) if ((uint32_t)c->cidx[i] >= h[3]) goto bad;
    fclose(f);
    CL_LOG("[COLL] %s: %d triangulos, grade %dx%d", path, c->ntri, c->nx, c->ny);
    return c;
bad:
    CL_LOG("[COLL] %s recusado (%s): monta a colisao na hora", path, why);
    fclose(f);
    pk_collide_free(c);
    return NULL;
}

int pk_collide_equal(const PkCollide *a, const PkCollide *b)
{
    if (!a || !b || a->ntri != b->ntri || a->nx != b->nx || a->ny != b->ny || a->ox != b->ox || a->oy != b->oy) return 0;
    size_t nc = (size_t)(a->nx * a->ny) + 1;
    if (memcmp(a->cstart, b->cstart, nc * sizeof(int)) || memcmp(a->cidx, b->cidx, (size_t)a->cstart[nc - 1] * sizeof(int))) return 0;
    for (int i = 0; i < a->ntri; i++) {
        const Tri *p = &a->tri[i], *q = &b->tri[i];
        if (memcmp(p->v, q->v, sizeof(p->v)) || memcmp(p->n, q->n, sizeof(p->n)) || p->zmin != q->zmin || p->zmax != q->zmax || p->level != q->level) return 0;
    }
    return 1;
}

void pk_collide_free(PkCollide *c)
{
    if (!c) return;
    free(c->tri);
    free(c->stamp);
    free(c->cstart);
    free(c->cidx);
    free(c);
}

void pk_collide_set_levels(PkCollide *c, uint32_t mask)
{
    if (c) c->levels = mask;
}

int pk_collide_tris(const PkCollide *c) { return c ? c->ntri : 0; }

/* ---------- consultas ---------- */

static uint32_t next_query(const PkCollide *cc)
{
    PkCollide *c = (PkCollide *)cc;
    if (++c->qid == 0) {
        memset(c->stamp, 0, (size_t)c->ntri * sizeof(uint32_t));
        c->qid = 1;
    }
    return c->qid;
}

static int lvl_ok(const PkCollide *c, const Tri *t) { return t->level >= 32 || (c->levels >> t->level) & 1u; }

int pk_collide_floor(const PkCollide *c, float x, float y, float zmin, float zmax, float min_nz, float *z, float *nz)
{
    if (!c || !c->ntri) return 0;
    int cx = (int)floorf((x - c->ox) / CELL), cy = (int)floorf((y - c->oy) / CELL);
    if (cx < 0 || cy < 0 || cx >= c->nx || cy >= c->ny) return 0;
    int cell = cy * c->nx + cx, found = 0;
    float best = -1e30f, bnz = 0;
    for (int k = c->cstart[cell]; k < c->cstart[cell + 1]; k++) {
        const Tri *t = &c->tri[c->cidx[k]];
        if (t->zmax < zmin || t->zmin > zmax || !lvl_ok(c, t)) continue;
        float anz = fabsf(t->n[2]);
        if (anz < min_nz) continue;
        const float *v = t->v;
        /* ponto dentro do triangulo em xy (sinais das arestas) */
        float d0 = (v[3] - v[0]) * (y - v[1]) - (v[4] - v[1]) * (x - v[0]);
        float d1 = (v[6] - v[3]) * (y - v[4]) - (v[7] - v[4]) * (x - v[3]);
        float d2 = (v[0] - v[6]) * (y - v[7]) - (v[1] - v[7]) * (x - v[6]);
        int neg = d0 < 0 || d1 < 0 || d2 < 0, pos = d0 > 0 || d1 > 0 || d2 > 0;
        if (neg && pos) continue;
        float zz = v[2] - (t->n[0] * (x - v[0]) + t->n[1] * (y - v[1])) / t->n[2];
        if (zz < zmin || zz > zmax || zz <= best) continue;
        best = zz;
        bnz = anz;
        found = 1;
    }
    if (found) {
        *z = best;
        if (nz) *nz = bnz;
    }
    return found;
}

/* ponto do triangulo mais proximo de p (Ericson, Real-Time Collision Detection 5.1.5) */
static void closest_on_tri(const float p[3], const float *v, float out[3])
{
    const float *a = v, *b = v + 3, *c = v + 6;
    float ab[3], ac[3], ap[3];
    for (int k = 0; k < 3; k++) { ab[k] = b[k] - a[k]; ac[k] = c[k] - a[k]; ap[k] = p[k] - a[k]; }
#define DOT(u, w) ((u)[0] * (w)[0] + (u)[1] * (w)[1] + (u)[2] * (w)[2])
    float d1 = DOT(ab, ap), d2 = DOT(ac, ap);
    if (d1 <= 0 && d2 <= 0) { memcpy(out, a, 12); return; }
    float bp[3] = { p[0] - b[0], p[1] - b[1], p[2] - b[2] };
    float d3 = DOT(ab, bp), d4 = DOT(ac, bp);
    if (d3 >= 0 && d4 <= d3) { memcpy(out, b, 12); return; }
    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        float t = d1 / (d1 - d3);
        for (int k = 0; k < 3; k++) out[k] = a[k] + t * ab[k];
        return;
    }
    float cp[3] = { p[0] - c[0], p[1] - c[1], p[2] - c[2] };
    float d5 = DOT(ab, cp), d6 = DOT(ac, cp);
    if (d6 >= 0 && d5 <= d6) { memcpy(out, c, 12); return; }
    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        float t = d2 / (d2 - d6);
        for (int k = 0; k < 3; k++) out[k] = a[k] + t * ac[k];
        return;
    }
    float va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
        float t = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        for (int k = 0; k < 3; k++) out[k] = b[k] + t * (c[k] - b[k]);
        return;
    }
    float den = 1.0f / (va + vb + vc), v_ = vb * den, w_ = vc * den;
    for (int k = 0; k < 3; k++) out[k] = a[k] + ab[k] * v_ + ac[k] * w_;
#undef DOT
}

void pk_collide_set_box(PkCollide *c, const float lo[3], const float hi[3])
{
    if (!c) return;
    c->box_on = lo != NULL;
    if (!lo) return;
    memcpy(c->box[0], lo, sizeof(c->box[0]));
    memcpy(c->box[1], hi, sizeof(c->box[1]));
}

/* penetracao da esfera na caixa extra, no plano xy; dir = para fora */
static float box_pen(const PkCollide *c, const float p[3], float r, float dir[2])
{
    const float *lo = c->box[0], *hi = c->box[1];
    if (!c->box_on || p[2] + r < lo[2] || p[2] - r > hi[2]) return 0.0f;
    float d[2];
    for (int k = 0; k < 2; k++) d[k] = p[k] < lo[k] ? p[k] - lo[k] : p[k] > hi[k] ? p[k] - hi[k] : 0.0f;
    float l = sqrtf(d[0] * d[0] + d[1] * d[1]);
    if (l >= r) return 0.0f;
    if (l > 1e-3f) { dir[0] = d[0] / l; dir[1] = d[1] / l; return r - l; }
    float best = 1e30f;   /* centro dentro: sai pela face mais proxima */
    for (int k = 0; k < 2; k++)
        for (int s = 0; s < 2; s++) {
            float e = s ? hi[k] - p[k] : p[k] - lo[k];
            if (e >= best) continue;
            best = e;
            dir[k] = s ? 1.0f : -1.0f;
            dir[1 - k] = 0.0f;
        }
    return best + r;
}

int pk_collide_push_xy(const PkCollide *c, float p[3], float r, float skip_nz)
{
    if (!c || !c->ntri) return 0;
    int hits = 0;
    for (int it = 0; it < 8; it++) {
        uint32_t q = next_query(c);
        int cx0 = (int)floorf((p[0] - r - c->ox) / CELL), cx1 = (int)floorf((p[0] + r - c->ox) / CELL);
        int cy0 = (int)floorf((p[1] - r - c->oy) / CELL), cy1 = (int)floorf((p[1] + r - c->oy) / CELL);
        if (cx0 < 0) cx0 = 0;
        if (cy0 < 0) cy0 = 0;
        if (cx1 >= c->nx) cx1 = c->nx - 1;
        if (cy1 >= c->ny) cy1 = c->ny - 1;
        /* contato mais profundo; empurra so por ele e repete (cantos convergem em poucas iteracoes) */
        float bd[2] = { 0, 0 }, best = box_pen(c, p, r, bd), bx = bd[0], by = bd[1];
        for (int y = cy0; y <= cy1; y++)
            for (int x = cx0; x <= cx1; x++) {
                int cell = y * c->nx + x;
                for (int k = c->cstart[cell]; k < c->cstart[cell + 1]; k++) {
                    int ti = c->cidx[k];
                    if (c->stamp[ti] == q) continue;
                    c->stamp[ti] = q;
                    const Tri *t = &c->tri[ti];
                    if (t->zmax < p[2] - r || t->zmin > p[2] + r || !lvl_ok(c, t)) continue;
                    if (fabsf(t->n[2]) >= skip_nz) continue;
                    float cpt[3];
                    closest_on_tri(p, t->v, cpt);
                    float d[3] = { p[0] - cpt[0], p[1] - cpt[1], p[2] - cpt[2] };
                    float d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
                    if (d2 >= r * r) continue;
                    float hx = d[0], hy = d[1], hl = sqrtf(hx * hx + hy * hy);
                    if (hl < 1e-3f) {
                        /* centro em cima do plano: empurra para o lado da normal */
                        hx = t->n[0];
                        hy = t->n[1];
                        hl = sqrtf(hx * hx + hy * hy);
                        if (hl < 1e-3f) continue;
                    }
                    /* penetracao medida no plano xy (a esfera e tratada como cilindro na altura do contato) */
                    float dz = d[2], rh = sqrtf(r * r - dz * dz);
                    float pen = rh - sqrtf(d[0] * d[0] + d[1] * d[1]);
                    if (pen <= best) continue;
                    best = pen;
                    bx = hx / hl;
                    by = hy / hl;
                }
            }
        if (best <= 0) break;
        hits++;
        p[0] += bx * (best + 0.01f);
        p[1] += by * (best + 0.01f);
    }
    return hits;
}

int pk_collide_segment(const PkCollide *c, const float a[3], const float b[3])
{
    if (!c || !c->ntri) return 0;
    uint32_t q = next_query(c);
    float zlo = fminf(a[2], b[2]), zhi = fmaxf(a[2], b[2]);
    int cx0 = (int)floorf((fminf(a[0], b[0]) - c->ox) / CELL), cx1 = (int)floorf((fmaxf(a[0], b[0]) - c->ox) / CELL);
    int cy0 = (int)floorf((fminf(a[1], b[1]) - c->oy) / CELL), cy1 = (int)floorf((fmaxf(a[1], b[1]) - c->oy) / CELL);
    if (cx0 < 0) cx0 = 0;
    if (cy0 < 0) cy0 = 0;
    if (cx1 >= c->nx) cx1 = c->nx - 1;
    if (cy1 >= c->ny) cy1 = c->ny - 1;
    float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    for (int y = cy0; y <= cy1; y++)
        for (int x = cx0; x <= cx1; x++) {
            int cell = y * c->nx + x;
            for (int k = c->cstart[cell]; k < c->cstart[cell + 1]; k++) {
                int ti = c->cidx[k];
                if (c->stamp[ti] == q) continue;
                c->stamp[ti] = q;
                const Tri *t = &c->tri[ti];
                if (t->zmax < zlo || t->zmin > zhi || !lvl_ok(c, t)) continue;
                /* Moller-Trumbore, dos dois lados */
                const float *v = t->v;
                float e1[3], e2[3], s[3];
                for (int j = 0; j < 3; j++) { e1[j] = v[3 + j] - v[j]; e2[j] = v[6 + j] - v[j]; s[j] = a[j] - v[j]; }
                float p[3] = { d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0] };
                float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
                if (fabsf(det) < 1e-6f) continue;
                float u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) / det;
                if (u < 0.0f || u > 1.0f) continue;
                float r[3] = { s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0] };
                float w = (d[0] * r[0] + d[1] * r[1] + d[2] * r[2]) / det;
                if (w < 0.0f || u + w > 1.0f) continue;
                float h = (e2[0] * r[0] + e2[1] * r[1] + e2[2] * r[2]) / det;
                if (h >= 0.0f && h <= 1.0f) return 1;
            }
        }
    return 0;
}

void pk_collide_bounds(const PkCollide *c, float lo[3], float hi[3])
{
    for (int k = 0; k < 3; k++) { lo[k] = 1e30f; hi[k] = -1e30f; }
    for (int i = 0; i < c->ntri; i++)
        for (int j = 0; j < 9; j++) {
            if (c->tri[i].v[j] < lo[j % 3]) lo[j % 3] = c->tri[i].v[j];
            if (c->tri[i].v[j] > hi[j % 3]) hi[j % 3] = c->tri[i].v[j];
        }
}
