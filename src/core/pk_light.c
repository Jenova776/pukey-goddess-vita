#include "pk_light.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAPS "/Game/Bacchus/Maps/Sandbox/MainGame/"
static const char *const k_levels[4] = {
    "LV_Sandbox_MainGame_Light_MainGame_Backup", "LV_Sandbox_MainGame_Light_Search_Backup",
    "LV_Sandbox_MainGame_Light_Event000", "LV_Sandbox_Opening_Light",
};
/* niveis (bits de k_levels) ligados em cada conjunto */
static const unsigned char k_sets[PKL_SETS] = { 1, 2, 4 | 8, 1 | 8 };

/* atores BP_SRS_Fog: Z do ator, Fog Half Density Height, Camera Distance Scale, Fog Color */
const PkFog pk_fogs[PKF_COUNT] = {
    { 57.652f, 54.934f, 830.0014f, { 2.4783f, 2.1766f, 2.3812f } },
    { 40.0f, 35.281f, 1226.4416f, { 2.4783f, 2.1766f, 2.3812f } },
    { -497.0f, 35.281f, 1226.4416f, { 2.4783f, 2.1766f, 2.3812f } },
    { 40.0f, 35.281f, 1226.4416f, { 1.8587f, 1.6324f, 1.7859f } },
};
const float pk_cel_tint[2][3] = { { 6.57997f, 4.9f, 7.0f }, { 5.57351f, 4.869565f, 7.0f } };
const float pk_cel_shadow[3] = { 0.454902f, 0.454902f, 0.498039f };

float pk_light_exposure(int set) { return powf(2.0f, set == PKL_EVENT000 ? 0.5f : 1.0f) / 32.0f; }

int pk_light_add_levels(PkScene *sc, PkIoStore *ios, PkSchema *s)
{
    int r = 0;
    for (int i = 0; i < 4; i++) {
        char p[160] = MAPS;
        strncat(p, k_levels[i], sizeof(p) - strlen(p) - 1);
        if (pk_scene_add_level(sc, ios, s, p, 0) != 0) r = -1;
    }
    return r;
}

int pk_light_level_in_set(const PkScene *sc, int level, int set)
{
    if (level < 0 || level >= sc->nlevels) return 1;
    for (int i = 0; i < 4; i++)
        if (!strcmp(sc->levels[level], k_levels[i])) return k_sets[set] >> i & 1;
    return 1;
}

int pk_light_is_level(const PkScene *sc, int level)
{
    for (int i = 0; i < 4 && level >= 0 && level < sc->nlevels; i++)
        if (!strcmp(sc->levels[level], k_levels[i])) return 1;
    return 0;
}

/* DeferredLightingCommon/ComputeLightBrightness da UE: candelas x 1e4 (cm) e sem unidade x 16, sobre d^2 + 1; janela
 * (1 - (d/R)^4)^2; cone ((cos - cosExt) / (cosInt - cosExt))^2. Direcional em lux. */
int pk_light_eval(const PkSceneLight *l, const float p[3], const float n[3], float out[3], float dir[3], float *dist)
{
    float a = l->intensity, d2 = 0.0f;
    if (l->type == PK_LIGHT_DIRECTIONAL) {
        for (int k = 0; k < 3; k++) dir[k] = -l->dir[k];
        *dist = 1.0e5f;
    } else {
        for (int k = 0; k < 3; k++) { dir[k] = l->pos[k] - p[k]; d2 += dir[k] * dir[k]; }
        if (d2 >= l->radius * l->radius) return 0;
        float d = sqrtf(d2 > 1e-6f ? d2 : 1e-6f), r2 = d2 / (l->radius * l->radius);
        for (int k = 0; k < 3; k++) dir[k] /= d;
        *dist = d;
        if (l->inverse_square) {
            float w = 1.0f - r2 * r2;
            a *= (l->candelas ? 1.0e4f : 16.0f) / (d2 + 1.0f) * w * w;
        } else a *= powf(1.0f - r2, l->falloff);
        if (l->type != PK_LIGHT_POINT) {
            float c = -(dir[0] * l->dir[0] + dir[1] * l->dir[1] + dir[2] * l->dir[2]);
            if (l->type == PK_LIGHT_RECT) a *= c > 0.0f ? c : 0.0f;
            else {
                float t = (c - l->cos_out) / (l->cos_in - l->cos_out);
                t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
                a *= t * t;
            }
        }
    }
    float nl = n[0] * dir[0] + n[1] * dir[1] + n[2] * dir[2];
    if (nl <= 0.0f || a <= 0.0f) return 0;
    for (int k = 0; k < 3; k++) out[k] = l->rgb[k] * a * nl / 3.14159265f;
    return 1;
}

uint32_t pk_light_hash(const char *s)
{
    uint32_t h = 2166136261u;
    while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}

float pk_light_mesh_edge(const PkScene *sc, const char *mesh)
{
    float best = 0.0f;
    for (int i = 0; i < sc->nmeshes; i++) {
        const PkSceneMesh *m = &sc->meshes[i];
        if (strcmp(m->mesh, mesh)) continue;
        for (int c = 0; c < 3; c++) {
            float l = sqrtf(m->m[c * 4] * m->m[c * 4] + m->m[c * 4 + 1] * m->m[c * 4 + 1] + m->m[c * 4 + 2] * m->m[c * 4 + 2]);
            if (l > best) best = l;
        }
    }
    best = floorf(best * 16.0f + 0.5f) / 16.0f;   /* o mesmo valor nas duas maquinas */
    return best > 0.0f ? PK_LIGHT_EDGE / best : PK_LIGHT_EDGE;
}

uint32_t pk_bake_mesh_size(const PkBakeMesh *e)
{
    return e->nmats * 160u + e->nsections * (uint32_t)sizeof(PkMeshSection) + e->nverts * 24u + ((e->nindices * (e->is32 ? 4u : 2u) + 3u) & ~3u);
}

int pk_bake_mesh_read(const PkBakeMesh *e, const uint8_t *b, PkMeshData *o)
{
    memset(o, 0, sizeof(*o));
    if (!e->nverts || e->nmats > PK_SMESH_MAX_MATS) return -1;
    size_t ns = e->nsections * sizeof(PkMeshSection), ni = (size_t)e->nindices * (e->is32 ? 4u : 2u);
    o->nverts = e->nverts; o->nindices = e->nindices; o->is32 = (int)e->is32;
    o->nsections = (int)e->nsections; o->nmats = (int)e->nmats;
    memcpy(o->bounds, e->bounds, sizeof(o->bounds));
    memcpy(o->mats, b, e->nmats * 160u); b += e->nmats * 160u;
    o->sections = malloc(ns + 1); o->pos = malloc((size_t)e->nverts * 12); o->normal = malloc((size_t)e->nverts * 4);
    o->uv = malloc((size_t)e->nverts * 8); o->indices = malloc(ni + 1);
    if (!o->sections || !o->pos || !o->normal || !o->uv || !o->indices) { pk_smesh_free(o); return -2; }
    memcpy(o->sections, b, ns); b += ns;
    memcpy(o->pos, b, (size_t)e->nverts * 12); b += (size_t)e->nverts * 12;
    memcpy(o->normal, b, (size_t)e->nverts * 4); b += (size_t)e->nverts * 4;
    memcpy(o->uv, b, (size_t)e->nverts * 8); b += (size_t)e->nverts * 8;
    memcpy(o->indices, b, ni);
    return 0;
}

/* ---- subdivisao ---- */
typedef struct { uint32_t a, b, mid; } Edge;
typedef struct {
    PkMeshData *m;
    uint32_t    capv;
    Edge       *tab;
    uint32_t    ntab, used;
    int         fail;
} Ref;

static int edge_long(const PkMeshData *m, uint32_t a, uint32_t b, float lim2)
{
    double s = 0.0;   /* as mesmas posicoes dao o mesmo resultado nos dois lados da costura */
    for (int k = 0; k < 3; k++) {
        double d = (double)m->pos[a * 3 + (uint32_t)k] - (double)m->pos[b * 3 + (uint32_t)k];
        s += d * d;
    }
    return s > (double)lim2;
}

static uint32_t midpoint(Ref *r, uint32_t a, uint32_t b)
{
    if (a > b) { uint32_t t = a; a = b; b = t; }
    uint32_t h = (a * 73856093u ^ b * 19349663u) & (r->ntab - 1);
    while (r->tab[h].b) {
        if (r->tab[h].a == a && r->tab[h].b == b) return r->tab[h].mid;
        h = (h + 1) & (r->ntab - 1);
    }
    PkMeshData *m = r->m;
    if (m->nverts == r->capv || r->used * 2 >= r->ntab) { r->fail = 1; return a; }
    uint32_t v = m->nverts++;
    for (uint32_t k = 0; k < 3; k++) m->pos[v * 3 + k] = (m->pos[a * 3 + k] + m->pos[b * 3 + k]) * 0.5f;
    for (uint32_t k = 0; k < 2; k++) m->uv[v * 2 + k] = (m->uv[a * 2 + k] + m->uv[b * 2 + k]) * 0.5f;
    float n[3], l = 0.0f;
    for (uint32_t k = 0; k < 3; k++) { n[k] = (float)m->normal[a * 4 + k] + (float)m->normal[b * 4 + k]; l += n[k] * n[k]; }
    l = l > 0.0f ? 127.0f / sqrtf(l) : 0.0f;
    for (uint32_t k = 0; k < 3; k++) m->normal[v * 4 + k] = (int8_t)lrintf(n[k] * l);
    m->normal[v * 4 + 3] = m->normal[a * 4 + 3];
    r->tab[h] = (Edge){ a, b, v };
    r->used++;
    return v;
}

static int grow_verts(PkMeshData *m, uint32_t cap)
{
    void *p = realloc(m->pos, (size_t)cap * 12);
    if (!p) return -1;
    m->pos = p;
    if (!(p = realloc(m->uv, (size_t)cap * 8))) return -1;
    m->uv = p;
    if (!(p = realloc(m->normal, (size_t)cap * 4))) return -1;
    m->normal = p;
    return 0;
}

int pk_mesh_refine(PkMeshData *m, float max_edge)
{
    float lim2 = max_edge * max_edge;
    for (int pass = 0; pass < 8; pass++) {
        uint32_t nt = m->nindices / 3, nlong = 0;
        const uint16_t *i16 = m->indices;
        const uint32_t *i32 = m->indices;
#define IDX(i) (m->is32 ? i32[i] : i16[i])
        for (uint32_t t = 0; t < nt; t++)
            for (uint32_t k = 0; k < 3; k++) nlong += (uint32_t)edge_long(m, IDX(t * 3 + k), IDX(t * 3 + (k + 1) % 3), lim2);
        if (!nlong) return 0;
        Ref r = { m, m->nverts + nlong, NULL, 64, 0, 0 };
        while (r.ntab < nlong * 4) r.ntab *= 2;
        r.tab = calloc(r.ntab, sizeof(Edge));
        uint32_t *out = malloc((size_t)(nt + nlong) * 12), no = 0;
        if (!r.tab || !out || grow_verts(m, r.capv) != 0) { free(r.tab); free(out); return -1; }
        for (int s = 0; s < m->nsections; s++) {
            PkMeshSection *sec = &m->sections[s];
            uint32_t first = (uint32_t)sec->first_index, start = no;
            for (uint32_t t = 0; t < (uint32_t)sec->num_tris && first + t * 3 + 2 < m->nindices; t++) {
                uint32_t v[3], e[3];
                int l[3], c = 0;
                for (uint32_t k = 0; k < 3; k++) v[k] = IDX(first + t * 3 + k);
                for (int k = 0; k < 3; k++) c += l[k] = edge_long(m, v[k], v[(k + 1) % 3], lim2);
                if (!c) { memcpy(out + no, v, 12); no += 3; continue; }
                /* gira: com 1 aresta longa ela e a 0; com 2, a curta e a 2 */
                int rot = 0;
                while (!(c == 3 || (c == 1 && l[rot]) || (c == 2 && !l[(rot + 2) % 3]))) rot++;
                uint32_t w[3];
                for (int k = 0; k < 3; k++) w[k] = v[(k + rot) % 3];
                for (int k = 0; k < c; k++) e[k] = midpoint(&r, w[k], w[(k + 1) % 3]);
                uint32_t tri[4][3];
                int n;
                if (c == 1) {
                    n = 2;
                    memcpy(tri, (uint32_t[2][3]){ { w[0], e[0], w[2] }, { e[0], w[1], w[2] } }, 24);
                } else if (c == 2) {
                    n = 3;
                    memcpy(tri, (uint32_t[3][3]){ { e[0], w[1], e[1] }, { w[0], e[0], e[1] }, { w[0], e[1], w[2] } }, 36);
                } else {
                    n = 4;
                    memcpy(tri, (uint32_t[4][3]){ { w[0], e[0], e[2] }, { e[0], w[1], e[1] }, { e[2], e[1], w[2] }, { e[0], e[1], e[2] } }, 48);
                }
                memcpy(out + no, tri, (size_t)n * 12);
                no += (uint32_t)n * 3;
            }
            sec->first_index = (int32_t)start;
            sec->num_tris = (int32_t)((no - start) / 3);
        }
#undef IDX
        free(r.tab);
        free(m->indices);
        m->indices = out;
        m->is32 = 1;
        m->nindices = no;
        if (r.fail) return -2;
    }
    return 0;
}

/* Curva de tom completa (FilmToneMap da UE 5.6: AP1, ExpandGamut 1, BlueCorrection 0,6, glow e red modifier, curva filmica
 * padrao), para cores emissivas constantes. Matrizes geradas por tools/tonemap_ue.py. Devolve sRGB. */
static const float k_s_ap1[9] = { 0.6130974f, 0.3395231f, 0.0473795f, 0.0701937f, 0.9163539f, 0.0134524f, 0.0206156f, 0.1095698f, 0.8698146f };
static const float k_expand[9] = { 1.3704124f, -0.3292922f, -0.0636831f, -0.0834335f, 1.0970927f, -0.0108614f, -0.0257933f, -0.0986258f, 1.2036950f };
static const float k_blue[9] = { 0.9642624f, -0.0109841f, 0.0467218f, 0.0050272f, 0.8971960f, 0.0977768f, 0.0003283f, -0.0005300f, 1.0002017f };
static const float k_ap1_ap0[9] = { 0.6954522f, 0.1406787f, 0.1638691f, 0.0447946f, 0.8596711f, 0.0955343f, -0.0055259f, 0.0040252f, 1.0015007f };
static const float k_ap0_ap1[9] = { 1.4514393f, -0.2365107f, -0.2149286f, -0.0765538f, 1.1762297f, -0.0996759f, 0.0083161f, -0.0060324f, 0.9977163f };
static const float k_unblue[9] = { 1.0379062f, 0.0140373f, -0.0519436f, -0.0063802f, 1.1237944f, -0.1174142f, -0.0003545f, 0.0006315f, 0.9997230f };
static const float k_ap1_s[9] = { 1.7050510f, -0.6217921f, -0.0832589f, -0.1302564f, 1.1408047f, -0.0105483f, -0.0240034f, -0.1289690f, 1.1529723f };

static void mul3(const float m[9], const float *v, float o[3])
{
    float r[3];
    for (int i = 0; i < 3; i++) r[i] = m[i * 3] * v[0] + m[i * 3 + 1] * v[1] + m[i * 3 + 2] * v[2];
    memcpy(o, r, sizeof(r));
}

static float luma1(const float *c) { return c[0] * 0.2722287f + c[1] * 0.6740818f + c[2] * 0.0536895f; }

/* Slope 0,88, Toe 0,55, Shoulder 0,26, BlackClip 0, WhiteClip 0,04 */
static float film(float x)
{
    const float S = 0.88f, ts = 0.45f, ss = 0.78f;
    float lc = log10f(x > 1e-10f ? x : 1e-10f), q = 0.18f / ts;
    float tm = log10f(0.18f) - 0.5f * logf(q / (2.0f - q)) * (ts / S), sm = ts / S - tm, shm = 0.26f / S - sm;
    float st = S * (lc + sm);
    float toe = lc < tm ? 2.0f * ts / (1.0f + expf(-2.0f * S / ts * (lc - tm))) : st;
    float sho = lc > shm ? 1.04f - 2.0f * ss / (1.0f + expf(2.0f * S / ss * (lc - shm))) : st;
    float t = (lc - tm) / (shm - tm);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    if (shm < tm) t = 1.0f - t;
    return toe + (sho - toe) * (3.0f - 2.0f * t) * t * t;
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

void pk_light_tonemap(const float rgb[3], float out[3])
{
    float c[3], e[3], l, d = 0.0f;
    mul3(k_s_ap1, rgb, c);
    l = luma1(c);
    if (l <= 0.0f) { out[0] = out[1] = out[2] = 0.0f; return; }
    for (int i = 0; i < 3; i++) d += (c[i] / l - 1.0f) * (c[i] / l - 1.0f);
    float ex = (1.0f - exp2f(-4.0f * d)) * (1.0f - exp2f(-4.0f * l * l));
    mul3(k_expand, c, e);
    for (int i = 0; i < 3; i++) c[i] += (e[i] - c[i]) * ex;
    mul3(k_blue, c, c);
    mul3(k_ap1_ap0, c, c);
    float r = c[0], g = c[1], b = c[2];
    float mx = fmaxf(fmaxf(r, g), fmaxf(b, 1e-10f)), mn = fmaxf(fminf(r, fminf(g, b)), 1e-10f), sat = (mx - mn) / fmaxf(mx, 0.01f);
    float ycc = (r + g + b + 1.75f * sqrtf(fmaxf(b * (b - g) + g * (g - r) + r * (r - b), 0.0f))) / 3.0f;
    float x = (sat - 0.4f) / 0.2f, t = fmaxf(1.0f - fabsf(x * 0.5f), 0.0f);
    float gl = 0.025f * (1.0f + (x < 0.0f ? -1.0f : x > 0.0f ? 1.0f : 0.0f) * (1.0f - t * t));
    gl = ycc <= 0.16f / 3.0f ? gl : ycc >= 0.16f ? 0.0f : gl * (0.08f / ycc - 0.5f);
    for (int i = 0; i < 3; i++) c[i] *= 1.0f + gl;
    float hue = atan2f(1.7320508f * (c[1] - c[2]), 2.0f * c[0] - c[1] - c[2]) * 57.29578f;
    float hw = clamp01(1.0f - fabsf(2.0f * hue / 135.0f));
    hw = hw * hw * (3.0f - 2.0f * hw);
    c[0] += hw * hw * sat * (0.03f - c[0]) * 0.18f;
    mul3(k_ap0_ap1, c, c);
    for (int i = 0; i < 3; i++) c[i] = fmaxf(c[i], 0.0f);
    l = luma1(c);
    for (int i = 0; i < 3; i++) c[i] = film(l + (c[i] - l) * 0.96f);
    l = luma1(c);
    for (int i = 0; i < 3; i++) c[i] = l + (c[i] - l) * 0.93f;
    mul3(k_unblue, c, c);
    mul3(k_ap1_s, c, c);
    for (int i = 0; i < 3; i++) {
        float v = clamp01(c[i]);
        out[i] = v <= 0.0031308f ? 12.92f * v : 1.055f * powf(v, 1.0f / 2.4f) - 0.055f;
    }
}
