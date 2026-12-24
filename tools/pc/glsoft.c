/* GL por software para conferir a interface no PC com o codigo de verdade (pk_ui.c, pk_uiw.c, pk_texture.c): rasteriza em 960x544 e
 * conta, por programa, desenhos, quads e pixels sombreados. Nao imita a GPU bit a bit: serve para comparar antes x depois. */
#define GLSOFT_IMPL
#include <vitaGL.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "glsoft.h"
#include "pk_dxt.h"
#include "pk_texpack.h"

#define MAXT 4096
typedef struct {
    SceGxmTexture g;
    int w, h, n, used, near_, mipf, srcfmt;
    uint8_t *px[16];
    const uint8_t *live;   /* atlas: memoria escrita pela CPU */
    void *data;
} Tex;
static Tex g_t[MAXT];
static unsigned g_bound[2], g_unit;
static char g_shname[256][32];
static int g_nsh, g_np, g_prog, g_blend;
static int g_psh[64];
static float g_m[16];
static struct { int n, on, norm, st; GLenum t; const uint8_t *p; } g_a[8];
uint8_t *glsoft_fb;
GlsStat glsoft_stat[GLS_MODES];
static int g_quiet = 1;

void pk_logf(const char *f, ...) { if (g_quiet) return; va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); }
void glsoft_verbose(int v) { g_quiet = !v; }
uint64_t sceKernelGetProcessTimeWide(void) { static uint64_t t; return t += 16667; }
uint64_t pk_hitch_now(void) { return 0; }
void pk_shader_compile(unsigned s, int v, const char *src) { (void)s; (void)v; (void)src; }
void pk_shlab_note(unsigned s, const char *name) { snprintf(g_shname[s], 32, "%s", name); }
int pk_post_on(void) { return 0; }
void pk_post_set_screen(unsigned a, int w, int h) { (void)a; (void)w; (void)h; }
FILE *uigl_fopen(const char *p, const char *m)
{
    char b[600];
    const char *k = "ux0:data/pukey/conv/";
    if (!strncmp(p, k, strlen(k))) { snprintf(b, sizeof(b), "%s/%s", getenv("PK_CONV") ? getenv("PK_CONV") : "data_out", p + strlen(k)); return fopen(b, m); }
    return fopen(p, m);
}

static Tex *cur(void) { return &g_t[g_bound[g_unit]]; }
static void drop(Tex *t) { for (int i = 0; i < 16; i++) { free(t->px[i]); t->px[i] = NULL; } t->n = 0; t->live = NULL; }
void glGenTextures(GLsizei n, GLuint *o)
{
    for (int k = 0; k < n; k++)
        for (unsigned i = 1; i < MAXT; i++) if (!g_t[i].used) { memset(&g_t[i], 0, sizeof(Tex)); g_t[i].used = 1; g_t[i].g.id = i; o[k] = i; break; }
}
void glDeleteTextures(GLsizei n, const GLuint *o) { for (int k = 0; k < n; k++) { drop(&g_t[o[k]]); free(g_t[o[k]].data); g_t[o[k]].data = NULL; g_t[o[k]].used = 0; } }
void glBindTexture(GLenum t, GLuint i) { (void)t; g_bound[g_unit] = i; }
void glActiveTexture(GLenum u) { g_unit = u - GL_TEXTURE0; }
void glTexParameteri(GLenum t, GLenum p, GLint v) { (void)t; if (p == GL_TEXTURE_MAG_FILTER) cur()->near_ = v == GL_NEAREST; }
static uint8_t *decode(const uint8_t *s, int w, int h, int dxt1)
{
    uint8_t *o = malloc((size_t)w * (size_t)h * 4);
    int bw = (w + 3) / 4, bs = dxt1 ? 8 : 16;
    for (int by = 0; by < (h + 3) / 4; by++)
        for (int bx = 0; bx < bw; bx++) {
            uint8_t q[16][4];
            pk_dxt_decode_block(s + (size_t)(by * bw + bx) * (size_t)bs, dxt1, q);
            for (int k = 0; k < 16; k++) {
                int x = bx * 4 + k % 4, y = by * 4 + k / 4;
                if (x >= w || y >= h) continue;
                uint8_t *d = o + ((size_t)y * (size_t)w + (size_t)x) * 4;
                memcpy(d, q[k], 4);
                if (dxt1) d[3] = 255;   /* sobe como RGB */
            }
        }
    return o;
}
void glTexImage2D(GLenum tt, GLint lv, GLint ifmt, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void *d)
{
    (void)tt; (void)ifmt; (void)b; (void)ty;
    Tex *t = cur();
    if (!lv) { drop(t); t->w = w; t->h = h; t->n = 1; }
    t->px[lv] = calloc((size_t)w * (size_t)h, 4);
    if (d) glTexSubImage2D(tt, lv, 0, 0, w, h, f, ty, d);
}
void glTexSubImage2D(GLenum tt, GLint lv, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void *d)
{
    (void)tt; (void)x; (void)y; (void)ty;
    const uint8_t *s = d;
    uint8_t *o = cur()->px[lv];
    if (f == GL_RGBA) memcpy(o, s, (size_t)w * (size_t)h * 4);
    else for (int i = 0; i < w * h; i++) { o[4 * i] = o[4 * i + 1] = o[4 * i + 2] = s[i]; o[4 * i + 3] = 255; }
}
void glCompressedTexImage2D(GLenum tt, GLint lv, GLenum f, GLsizei w, GLsizei h, GLint b, GLsizei sz, const void *d)
{
    (void)tt; (void)b; (void)sz; (void)lv;
    Tex *t = cur();
    drop(t);
    t->w = w; t->h = h; t->n = 1; t->srcfmt = f == GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
    t->px[0] = decode(d, w, h, t->srcfmt);
}
SceGxmTexture *vglGetGxmTexture(GLenum t) { (void)t; return &cur()->g; }
void *vglGetTexDataPointer(GLenum t) { (void)t; return cur()->data; }
void vglOverloadTexDataPointer(GLenum t, void *d) { (void)t; cur()->data = d; }
void *vglMemalign(uint32_t a, uint32_t n) { (void)a; return calloc(1, n + 64); }
void vglFree(void *p) { free(p); }
SceGxmTextureFormat sceGxmTextureGetFormat(const SceGxmTexture *g) { return g_t[g->id].srcfmt ? 11 : 15; }
int sceGxmTextureInitLinear(SceGxmTexture *g, const void *d, SceGxmTextureFormat f, unsigned w, unsigned h, unsigned m)
{
    (void)f; (void)m;
    Tex *t = &g_t[g->id];
    drop(t);
    t->w = (int)w; t->h = (int)h; t->n = 1; t->live = d;
    return 0;
}
int sceGxmTextureInitSwizzled(SceGxmTexture *g, const void *d, SceGxmTextureFormat f, unsigned w, unsigned h, unsigned m)
{
    Tex *t = &g_t[g->id];
    int dxt1 = f == 11, bs = dxt1 ? 8 : 16;
    const uint8_t *s = d;
    drop(t);
    t->w = (int)w; t->h = (int)h; t->n = (int)m;
    for (unsigned l = 0; l < m; l++) {
        unsigned lw = w >> l ? w >> l : 1, lh = h >> l ? h >> l : 1, bw = (lw + 3) / 4, bh = (lh + 3) / 4, n = bw * bh;
        uint64_t *id = malloc(n * 8), *sw = malloc(n * 8);
        uint8_t *lin = malloc((size_t)n * (size_t)bs);
        for (unsigned i = 0; i < n; i++) id[i] = i;
        pk_swizzle_blocks((uint8_t *)sw, (uint8_t *)id, bw, bh, 8, 1);   /* sw[pos] = bloco linear */
        for (unsigned i = 0; i < n; i++) memcpy(lin + sw[i] * (size_t)bs, s + (size_t)i * (size_t)bs, (size_t)bs);
        t->px[l] = decode(lin, (int)lw, (int)lh, dxt1);
        s += (size_t)n * (size_t)bs;
        free(id); free(sw); free(lin);
    }
    return 0;
}

GLuint glCreateShader(GLenum ty) { (void)ty; return (GLuint)++g_nsh; }
void glGetShaderiv(GLuint s, GLenum p, GLint *v) { (void)s; (void)p; *v = 1; }
void glGetShaderInfoLog(GLuint s, GLsizei n, GLsizei *l, char *o) { (void)s; (void)n; (void)l; (void)o; }
GLuint glCreateProgram(void) { return (GLuint)++g_np; }
void glAttachShader(GLuint p, GLuint s) { if (g_shname[s][0]) g_psh[p] = (int)s; }
void glBindAttribLocation(GLuint p, GLuint i, const char *n) { (void)p; (void)i; (void)n; }
void glLinkProgram(GLuint p) { (void)p; }
void glUseProgram(GLuint p) { g_prog = (int)p; }
GLint glGetUniformLocation(GLuint p, const char *n) { (void)n; return (GLint)p; }
void glUniformMatrix4fv(GLint l, GLsizei n, GLboolean t, const GLfloat *m) { (void)l; (void)n; (void)t; memcpy(g_m, m, sizeof(g_m)); }
void glEnable(GLenum c) { if (c == GL_BLEND) g_blend = 1; }
void glDisable(GLenum c) { if (c == GL_BLEND) g_blend = 0; }
void glBlendFunc(GLenum a, GLenum b) { (void)a; (void)b; }
void glBindBuffer(GLenum t, GLuint b) { (void)t; (void)b; }
void glEnableVertexAttribArray(GLuint i) { g_a[i].on = 1; }
void glDisableVertexAttribArray(GLuint i) { g_a[i].on = 0; }
void glVertexAttribPointer(GLuint i, GLint n, GLenum t, GLboolean norm, GLsizei st, const void *p)
{ g_a[i].n = n; g_a[i].t = t; g_a[i].norm = norm; g_a[i].st = st; g_a[i].p = p; }
void glFinish(void) {}
void glClear(GLbitfield b) { (void)b; }
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h) { (void)x; (void)y; (void)w; (void)h; }
void glGenFramebuffers(GLsizei n, GLuint *f) { (void)n; *f = 1; }
void glBindFramebuffer(GLenum t, GLuint f) { (void)t; (void)f; }
void glFramebufferTexture2D(GLenum t, GLenum a, GLenum tt, GLuint x, GLint lv) { (void)t; (void)a; (void)tt; (void)x; (void)lv; }
GLenum glCheckFramebufferStatus(GLenum t) { (void)t; return 0x8CD5; }

const uint8_t *glsoft_level(unsigned id, int lv, int *w, int *h)
{
    const Tex *t = &g_t[id];
    if (lv >= t->n) return NULL;
    *w = t->w >> lv > 0 ? t->w >> lv : 1;
    *h = t->h >> lv > 0 ? t->h >> lv : 1;
    return t->px[lv];
}
int glsoft_nearest(unsigned id) { return g_t[id].near_; }

static void texel(const Tex *t, int l, int x, int y, float o[4])
{
    int w = t->w >> l > 0 ? t->w >> l : 1, h = t->h >> l > 0 ? t->h >> l : 1;
    x = x < 0 ? 0 : x >= w ? w - 1 : x;
    y = y < 0 ? 0 : y >= h ? h - 1 : y;
    if (t->live) { o[0] = t->live[y * t->w + x] / 255.0f; o[1] = o[2] = o[0]; o[3] = 1; return; }
    const uint8_t *p = t->px[l] + ((size_t)y * (size_t)w + (size_t)x) * 4;
    for (int k = 0; k < 4; k++) o[k] = p[k] / 255.0f;
}
static void sample(const Tex *t, int l, double u, double v, float o[4])
{
    int w = t->w >> l > 0 ? t->w >> l : 1, h = t->h >> l > 0 ? t->h >> l : 1;
    if (t->near_) { texel(t, l, (int)floor(u * w), (int)floor(v * h), o); return; }
    /* peso de 8 bits, como na GPU (e menos sensivel ao arredondamento da interpolacao) */
    double x = floor((u * w - 0.5) * 256.0 + 0.5) / 256.0, y = floor((v * h - 0.5) * 256.0 + 0.5) / 256.0;
    int xi = (int)floor(x), yi = (int)floor(y);
    float fx = (float)(x - xi), fy = (float)(y - yi), a[4][4];
    for (int k = 0; k < 4; k++) texel(t, l, xi + (k & 1), yi + (k >> 1), a[k]);
    for (int k = 0; k < 4; k++) o[k] = (a[0][k] * (1 - fx) + a[1][k] * fx) * (1 - fy) + (a[2][k] * (1 - fx) + a[3][k] * fx) * fy;
}
static float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

/* PK_GLHALF=1: arredonda como o shader em half (binary16) */
static int g_half = -1;
static float hr(float x) { return g_half ? (float)(_Float16)x : x; }

typedef struct { double x, y, w, a[6]; } V;   /* pixels, w do clip, u v r g b a (divididos por w) */
static void fetch(int i, V *o)
{
    float f[4][4] = { { 0 } };
    for (int k = 0; k < 4; k++) {
        f[k][3] = 1.0f;
        if (!g_a[k].on) { f[k][0] = 1.0f; continue; }
        const uint8_t *p = g_a[k].p + (size_t)i * (size_t)g_a[k].st;
        for (int c = 0; c < g_a[k].n; c++) f[k][c] = g_a[k].t == GL_FLOAT ? ((const float *)p)[c] : p[c] / 255.0f;
    }
    float in[4] = { f[0][0], f[0][1], 0, f[3][0] }, c[4];
    if (g_a[0].n >= 3) in[3] = f[0][2];
    for (int k = 0; k < 4; k++) c[k] = in[0] * g_m[k] + in[1] * g_m[4 + k] + in[3] * g_m[12 + k];
    double w = c[3];
    o->w = w;
    o->x = (c[0] / w * 0.5 + 0.5) * 960.0;
    o->y = (0.5 - c[1] / w * 0.5) * 544.0;
    for (int k = 0; k < 2; k++) o->a[k] = f[1][k] / w;
    for (int k = 0; k < 4; k++) o->a[2 + k] = f[2][k] / w;
}
static int64_t fx8(double v) { return (int64_t)floor(v * 256.0 + 0.5); }

static void tri(const V *A, const V *B, const V *C, int mode, GlsStat *st)
{
    if (A->w <= 0 || B->w <= 0 || C->w <= 0) return;
    int64_t x[3] = { fx8(A->x), fx8(B->x), fx8(C->x) }, y[3] = { fx8(A->y), fx8(B->y), fx8(C->y) };
    int64_t ar = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (!ar) return;
    const V *p[3] = { A, B, C };
    if (ar < 0) { const V *q = p[1]; p[1] = p[2]; p[2] = q; int64_t s = x[1]; x[1] = x[2]; x[2] = s; s = y[1]; y[1] = y[2]; y[2] = s; ar = -ar; }
    const Tex *t = &g_t[g_bound[0]], *pat = &g_t[g_bound[1]];
    double dA = (double)ar, gx[6], gy[6], g0[6], iwx, iwy, iw0;
#define PLANE(v0, v1, v2, X, Y, Z) do { double k1 = (v1) - (v0), k2 = (v2) - (v0); \
        X = 256.0 * (k1 * (double)(y[2] - y[0]) - k2 * (double)(y[1] - y[0])) / dA; Y = 256.0 * (k2 * (double)(x[1] - x[0]) - k1 * (double)(x[2] - x[0])) / dA; \
        Z = (v0) - X * (double)x[0] / 256.0 - Y * (double)y[0] / 256.0; } while (0)
    for (int k = 0; k < 6; k++) PLANE(p[0]->a[k], p[1]->a[k], p[2]->a[k], gx[k], gy[k], g0[k]);
    PLANE(1 / p[0]->w, 1 / p[1]->w, 1 / p[2]->w, iwx, iwy, iw0);
    int lv = 0;
    if (t->n > 1) {   /* nivel mais proximo */
        double s = hypot(gx[0] * p[0]->w * t->w, gx[1] * p[0]->w * t->h), q = hypot(gy[0] * p[0]->w * t->w, gy[1] * p[0]->w * t->h);
        lv = (int)floor(log2(fmax(fmax(s, q), 1e-6)) + 0.5 + 1e-4);
        lv = lv < 0 ? 0 : lv >= t->n ? t->n - 1 : lv;
    }
    int64_t mnx = x[0], mxx = x[0], mny = y[0], mxy = y[0];
    for (int k = 1; k < 3; k++) { if (x[k] < mnx) mnx = x[k]; if (x[k] > mxx) mxx = x[k]; if (y[k] < mny) mny = y[k]; if (y[k] > mxy) mxy = y[k]; }
    int x0 = (int)(mnx >> 8), x1 = (int)(mxx >> 8) + 1, y0 = (int)(mny >> 8), y1 = (int)(mxy >> 8) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > 960) x1 = 960;
    if (y1 > 544) y1 = 544;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            int64_t X = (int64_t)i * 256 + 128, Y = (int64_t)j * 256 + 128;
            int in = 1;
            for (int k = 0; k < 3 && in; k++) {
                int a = k, b = (k + 1) % 3;
                int64_t ex = x[b] - x[a], ey = y[b] - y[a], e = ex * (Y - y[a]) - ey * (X - x[a]);
                int tl = ey < 0 || (ey == 0 && ex > 0);   /* y para baixo, sentido horario na tela */
                in = e > 0 || (e == 0 && tl);
            }
            if (!in) continue;
            double w = 1.0 / (iw0 + iwx * (i + 0.5) + iwy * (j + 0.5)), at[6];
            for (int k = 0; k < 6; k++) at[k] = (g0[k] + gx[k] * (i + 0.5) + gy[k] * (j + 0.5)) * w;
            float c[4], o[4], vc[4] = { (float)at[2], (float)at[3], (float)at[4], (float)at[5] };
            sample(t, lv, at[0], at[1], c);
            for (int q = 0; q < 4; q++) { if (mode != GLS_VIDEO) c[q] = hr(c[q]); vc[q] = hr(vc[q]); }
            st->px++;
            if (mode == GLS_TEXT) { memcpy(o, vc, sizeof(o)); o[3] = hr(vc[3] * c[0]); }
            else if (mode == GLS_VIDEO) {
                float m = c[0] > c[2] ? c[0] : c[2], k = c[1] - m;
                if (k > 0.25f) { st->zero++; continue; }
                c[1] = fminf(c[1], m + k * 0.2f);
                c[3] = 1;
                for (int q = 0; q < 4; q++) o[q] = hr(vc[q] * hr(c[q]));   /* o verde em float, como no shader */
            } else if (mode == GLS_BURN) {
                float pp[4], b3[4];
                sample(pat, 0, vc[2] > 1 ? 1 - at[0] : at[0], at[1], pp);
                memcpy(b3, c, sizeof(b3));
                pk_cardburn_shade(b3, pp, (float)at[0], (float)at[1], vc[0], vc[1], vc[2]);
                memcpy(o, b3, sizeof(o));
                o[3] *= vc[3];
            } else for (int q = 0; q < 4; q++) o[q] = hr(vc[q] * c[q]);
            for (int q = 0; q < 4; q++) o[q] = sat(o[q]);
            uint8_t *d = glsoft_fb + ((size_t)j * 960 + (size_t)i) * 3;
            if (g_blend && o[3] < 0.5f / 255.0f) st->zero++;
            if (o[3] > 254.5f / 255.0f) st->opaque++;
            for (int q = 0; q < 3; q++) {
                float r = g_blend ? o[q] * o[3] + d[q] / 255.0f * (1 - o[3]) : o[q];
                d[q] = (uint8_t)(sat(r) * 255.0f + 0.5f);
            }
        }
}
static void draw(const uint16_t *idx, int n)
{
    const char *nm = g_shname[g_psh[g_prog]];
    int mode = !strncmp(nm, "ui texto", 8) ? GLS_TEXT : !strncmp(nm, "ui imagem", 9) ? GLS_IMAGE : !strncmp(nm, "ui video", 8) ? GLS_VIDEO : GLS_BURN;
    if (g_half < 0) g_half = getenv("PK_GLHALF") != NULL;
    GlsStat *st = &glsoft_stat[mode == GLS_IMAGE && !g_blend ? GLS_OPAQUE : mode];
    st->draws++;
    st->verts += idx ? n / 6 * 4 : n;
    st->quads += n / 6;
    long b = st->px, z = st->zero;
    for (int i = 0; i + 2 < n; i += 3) {
        V v[3];
        for (int k = 0; k < 3; k++) fetch(idx ? idx[i + k] : i + k, &v[k]);
        tri(&v[0], &v[1], &v[2], mode, st);
    }
    if (getenv("PK_GLV") && st->px - b > 8000) fprintf(stderr, "  %-14s tex %4u %4dx%-4d quads %4d px %7ld zero %7ld%s\n", nm, g_bound[0], g_t[g_bound[0]].w, g_t[g_bound[0]].h, n / 6,
                                  st->px - b, st->zero - z, g_blend ? "" : " opaco");
}
void glDrawArrays(GLenum m, GLint first, GLsizei n) { (void)m; (void)first; draw(NULL, n); }
void glDrawElements(GLenum m, GLsizei n, GLenum t, const void *idx) { (void)m; (void)t; draw(idx, n); }

void glsoft_report(const char *what)
{
    static const char *const nm[GLS_MODES] = { "texto", "imagem", "video", "queima", "opaco" };
    /* instrucoes por pixel lidas no jogo (shlab_note); antes do half: 5, 5, 12. PK_GLOLD=1 usa as antigas */
    static const float now[GLS_MODES] = { 2, 2, 10, 60, 2 }, old[GLS_MODES] = { 5, 5, 12, 60, 5 };
    const float *ins = getenv("PK_GLOLD") ? old : now;
    float ms = 0;
    long px = 0, z = 0;
    int dr = 0, qd = 0;
    char b[400] = "";
    for (int i = 0; i < GLS_MODES; i++) {
        const GlsStat *s = &glsoft_stat[i];
        if (!s->draws) continue;
        ms += (float)s->px * ins[i] / 2.8e6f;
        px += s->px; z += s->zero; dr += s->draws; qd += s->quads;
        snprintf(b + strlen(b), sizeof(b) - strlen(b), " %s %dd %dq %ldk(%ldk nulos)", nm[i], s->draws, s->quads, s->px / 1000, s->zero / 1000);
    }
    fprintf(stderr, "[GLS] %s: %d desenhos, %d quads, %ld k pixels (%.2f telas), %ld k nulos, ~%.2f ms |%s\n", what, dr, qd, px / 1000, (double)px / 522240.0, z / 1000, (double)ms, b);
}
