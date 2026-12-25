/* Boca da Fam: regras e enderecos no pk_fammouth.h */
#include "pk_fammouth.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_zen.h"
#if defined(__vita__)
#include "pk_log.h"
#define MO_LOG(...) pk_logf(__VA_ARGS__)
#else
#define MO_LOG(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)
#endif

#define TABLE "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Art/Character/Fam/Mouth/DA_FamMouthTable.uasset"
#define SMALL_OPEN  0.15f
#define SMALL_CLOSE 0.10f
#define LARGE_OPEN  0.50f
#define LARGE_CLOSE 0.40f
#define MIN_HOLD    0.08333334f

/* 1o export da classe: bloco de propriedades */
static int read_export(const PkSchema *s, const PkZenPackage *z, const uint8_t *b, const char *cls, PkPropVal *v, int max)
{
    int t = pk_schema_find(s, cls, 0), n = 0;
    const char *err = NULL;
    for (uint32_t e = 0; t >= 0 && e < z->export_count; e++) {
        const PkZenExport *x = &z->exports[e];
        const char *c = pk_schema_script_name(s, x->class_index);
        const uint8_t *p = b + z->header_size + x->serial_offset;
        if (!c || strcmp(c, cls)) continue;
        return pk_uprops_read(s, t, p, p + x->serial_size, v, max, &n, &err) ? n : -1;
    }
    return -1;
}

static int sub(const PkSchema *s, const PkPropVal *x, PkPropVal *v, int max)
{
    int n = 0;
    const char *err = NULL;
    if (!x || x->zero || !pk_uprops_read(s, x->p->stype, x->data, x->data + x->size, v, max, &n, &err)) return 0;
    return n;
}

static void point(const PkPropVal *x, int o[2])   /* IntPoint: 2 x i32 */
{
    o[0] = o[1] = 0;
    if (x && !x->zero && x->size >= 8) memcpy(o, x->data, 8);
}

static void tex_path(const PkZenPackage *z, const uint8_t *d, char *out, size_t cap)
{
    int32_t i;
    uint64_t h;
    memcpy(&i, d, 4);
    out[0] = 0;
    if (i < 0 && (uint32_t)(-i - 1) < z->import_count) pk_zen_resolve_object(z, z->imports[-i - 1], out, cap, &h);
}

static void shape(const PkSchema *s, const PkZenPackage *z, const PkPropVal *x, PkMouthShape *o)
{
    PkPropVal v[16];
    const uint8_t *el[PK_MOUTH_FRAMES];
    int n = sub(s, x, v, 16), p[2], k;
    const PkPropVal *t = pk_uprops_find(v, n, "Texture");
    if (t && !t->zero) tex_path(z, t->data, o->tex[0], sizeof(o->tex[0]));
    o->ntex = o->tex[0][0] != 0;
    t = pk_uprops_find(v, n, "ExtraTextures");
    k = t && !t->zero ? pk_prop_array(s, t, el, PK_MOUTH_TEX - 1) : 0;
    for (int i = 0; o->ntex && i < k && i < PK_MOUTH_TEX - 1; i++) tex_path(z, el[i], o->tex[o->ntex++], sizeof(o->tex[0]));
    point(pk_uprops_find(v, n, "ImagePosition"), p);
    o->img_y = p[1];
    point(pk_uprops_find(v, n, "TexturePosition"), p);
    o->x = p[0]; o->y = p[1];
    point(pk_uprops_find(v, n, "TextureSize"), p);
    o->w = p[0]; o->h = p[1];
    t = pk_uprops_find(v, n, "FrameOffsetY");
    k = t && !t->zero ? pk_prop_array(s, t, el, PK_MOUTH_FRAMES) : 0;
    o->n = k < 0 ? 0 : k > PK_MOUTH_FRAMES ? PK_MOUTH_FRAMES : k;
    for (int i = 0; i < o->n; i++) {
        int32_t y;
        memcpy(&y, el[i], 4);
        o->off[i] = (short)y;
    }
    t = pk_uprops_find(v, n, "FrameVariants");
    k = t && !t->zero ? pk_prop_array(s, t, el, PK_MOUTH_FRAMES) : 0;
    for (int i = 0; i < k && i < o->n; i++) o->var[i] = el[i][0];
}

int pk_mouth_init(PkMouth *m, const PkSchema *s, PkIoStore *ios)
{
    uint8_t *b = NULL;
    size_t len = 0;
    int idx = pk_ios_find(ios, TABLE), rc = -1;
    memset(m, 0, sizeof(*m));
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &len) != 0) return -1;
    PkZenPackage z;
    if (pk_zen_parse(&z, b, len) == 0) {
        PkPropVal v[8];
        const uint8_t *el[PK_MOUTH_CLIPS];
        int n = read_export(s, &z, b, "BCS_FamMouthDataAsset", v, 8);
        const PkPropVal *a = n > 0 ? pk_uprops_find(v, n, "Clips") : NULL;
        int k = a && !a->zero ? pk_prop_array(s, a, el, PK_MOUTH_CLIPS) : 0;
        if (k > PK_MOUTH_CLIPS) { MO_LOG("[BOCA] %d clipes, so %d lidos", k, PK_MOUTH_CLIPS); k = PK_MOUTH_CLIPS; }
        m->clip = k > 0 ? (PkMouthClip *)calloc((size_t)k, sizeof(PkMouthClip)) : NULL;
        for (int i = 0; m->clip && i < k; i++) {
            PkMouthClip *c = &m->clip[i];
            PkPropVal w[16];
            const char *err = NULL;
            int cn = 0, p[2];
            if (!pk_uprops_read(s, a->p->kids[0].stype, el[i], a->data + a->size, w, 16, &cn, &err)) { MO_LOG("[BOCA] clipe %d: %s", i, err ? err : "?"); break; }
            const PkPropVal *f = pk_uprops_find(w, cn, "MediaSourcePath");
            int32_t sl = 0;
            if (f && !f->zero && f->size > 4) memcpy(&sl, f->data, 4);
            if (sl > 1 && (uint32_t)sl + 4 <= f->size) {
                const char *str = (const char *)f->data + 4, *sh = strrchr(str, '/');
                snprintf(c->movie, sizeof(c->movie), "%s", sh ? sh + 1 : str);
                char *dot = strchr(c->movie, '.');
                if (dot) *dot = 0;
            }
            point(pk_uprops_find(w, cn, "SourceImageSize"), p);
            c->w = p[0]; c->h = p[1];
            f = pk_uprops_find(w, cn, "FrameCount");
            c->frames = f ? pk_prop_i32(f) : 0;
            shape(s, &z, pk_uprops_find(w, cn, "SmallOpen"), &c->s[0]);
            shape(s, &z, pk_uprops_find(w, cn, "LargeOpen"), &c->s[1]);
            m->nclip = i + 1;
        }
        rc = m->nclip;
        pk_zen_free(&z);
    }
    free(b);
    return rc;
}

void pk_mouth_free(PkMouth *m)
{
    free(m->clip);
    free(m->env);
    memset(m, 0, sizeof(*m));
}

int pk_mouth_voice(PkMouth *m, const PkSchema *s, PkIoStore *ios, const char *uasset)
{
    free(m->env);
    m->env = NULL;
    m->nenv = 0;
    m->peak = 0.0f;
    if (!uasset) return 0;
    uint8_t *b = NULL;
    size_t len = 0;
    int idx = pk_ios_find(ios, uasset);
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &len) != 0) return -1;
    PkZenPackage z;
    if (pk_zen_parse(&z, b, len) == 0) {
        PkPropVal v[48];
        int n = read_export(s, &z, b, "SoundWave", v, 48);
        const PkPropVal *a = n > 0 ? pk_uprops_find(v, n, "CookedEnvelopeTimeData") : NULL;
        int k = a && !a->zero ? pk_prop_array(s, a, NULL, 0) : 0;
        const uint8_t **el = k > 0 ? (const uint8_t **)malloc((size_t)k * sizeof(*el)) : NULL;
        m->env = el ? (float *)malloc((size_t)k * 2 * sizeof(float)) : NULL;
        if (m->env && pk_prop_array(s, a, el, k) == k)
            for (int i = 0; i < k; i++) {
                PkPropVal w[4];
                const char *err = NULL;
                int c = 0;
                if (!pk_uprops_read(s, a->p->kids[0].stype, el[i], a->data + a->size, w, 4, &c, &err)) break;
                const PkPropVal *am = pk_uprops_find(w, c, "Amplitude"), *ti = pk_uprops_find(w, c, "TimeSec");
                m->env[i * 2] = ti ? pk_prop_f32(ti) : 0.0f;
                m->env[i * 2 + 1] = am ? pk_prop_f32(am) : 0.0f;
                if (m->env[i * 2 + 1] > m->peak) m->peak = m->env[i * 2 + 1];
                m->nenv = i + 1;
            }
        free(el);
        pk_zen_free(&z);
    }
    free(b);
    return m->nenv;
}

float pk_mouth_level(const PkMouth *m, float t)
{
    if (m->nenv <= 0 || m->peak <= 0.0f || t < 0.0f) return 0.0f;
    int lo = 0, hi = m->nenv - 1;
    while (lo < hi) {   /* 1o ponto com tempo > t */
        int mid = (lo + hi) / 2;
        if (m->env[mid * 2] > t) hi = mid; else lo = mid + 1;
    }
    const float *q = &m->env[lo * 2], *p = lo > 0 ? q - 2 : q;
    float a = q[1];
    if (q[0] > t && q[0] > p[0]) a = p[1] + (q[1] - p[1]) * (t > p[0] ? (t - p[0]) / (q[0] - p[0]) : 0.0f);
    a /= m->peak;
    return a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
}

int pk_mouth_tick(PkMouth *m, float dt, float t)
{
    float v = t >= 0.0f ? pk_mouth_level(m, t) : 0.0f;
    int n = m->state;
    m->held += dt;
    if (m->held < MIN_HOLD) return m->state;
    if (m->state == 0) n = v >= LARGE_OPEN ? 2 : v >= SMALL_OPEN;
    else if (m->state == 1) n = v >= LARGE_OPEN ? 2 : v >= SMALL_CLOSE;
    else n = v < SMALL_CLOSE ? 0 : v >= LARGE_CLOSE ? 2 : 1;
    if (n != m->state) { m->state = n; m->held = 0.0f; }
    return m->state;
}

const PkMouthClip *pk_mouth_clip(const PkMouth *m, const char *movie)
{
    const char *b = movie ? strrchr(movie, '/') : NULL;
    b = b ? b + 1 : movie;
    if (!b || !b[0]) return NULL;
    size_t n = strcspn(b, ".");
    for (int i = 0; i < m->nclip; i++)
        if (strlen(m->clip[i].movie) == n && !strncmp(m->clip[i].movie, b, n)) return &m->clip[i];
    return NULL;
}

int pk_mouth_rect(const PkMouthClip *c, int state, int frame, const char **tex, float uv[4])
{
    if (!c || state < 1 || state > 2 || c->w <= 0 || c->h <= 0) return 0;
    const PkMouthShape *s = &c->s[state - 1];
    if (c->frames == 1) frame = 0;
    if (frame < 0 || frame >= s->n || s->w <= 0 || s->h <= 0 || s->var[frame] >= s->ntex) return 0;
    float y = (float)(s->off[frame] - s->img_y + s->y);
    *tex = s->tex[s->var[frame]];
    uv[0] = (float)s->x / (float)c->w;
    uv[1] = y / (float)c->h;
    uv[2] = (float)(s->x + s->w) / (float)c->w;
    uv[3] = (y + (float)s->h) / (float)c->h;
    return (*tex)[0] != 0;
}
