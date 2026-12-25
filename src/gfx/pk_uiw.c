#include "pk_uiw.h"
#include "pk_hitch.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vitaGL.h>

#include "pk_cardburn.h"
#include "pk_font.h"
#include "pk_log.h"
#include "pk_post.h"
#include "pk_smesh.h"     /* pk_game_path_to_ios */
#include "pk_texture.h"
#include "pk_uimask.h"

#define TEX_CACHE 96      /* cheio: sai a textura sem uso ha mais tempo (TEX_IDLE quadros no minimo) */
#define TEX_IDLE  120

typedef struct {
    const char *res;      /* ponteiro interno do PkWidgetSys (comparado por string) */
    char        path[160];
    PkTexture   tex;
    int         ok;
    const PkUiMask *mask; /* retangulos visiveis (pk_uimask.h) ou NULL */
    uint32_t    used;     /* ultimo quadro em que foi desenhada */
} TexEnt;

/* Texture2DArray dos widgets WB_PlayerAnimation (maos do WB_Choise): recurso "<pacote>#<fatia>" */
#define ARR_CACHE  8
#define ARR_SLICES 16   /* maior do jogo: T2DArray_Player_Drink = 12 fatias (~260 KB cada a 960x540) */
typedef struct {
    char      path[160];
    PkTexture sl[ARR_SLICES];
    const PkUiMask *mask[ARR_SLICES];
    int       n;              /* fatias carregadas; <0 = falhou */
} ArrEnt;
static ArrEnt g_arr[ARR_CACHE];
static int    g_narr;

static PkIoStore        *g_ios;
static const PkUiFamily *g_main, *g_head, *g_glyph;
static TexEnt            g_tex[TEX_CACHE];
static int               g_ntex;

int pk_uiw_init(PkIoStore *ios, const PkUiFamily *fam_main, const PkUiFamily *fam_heading)
{
    g_ios = ios;
    g_main = fam_main;
    g_head = fam_heading && fam_heading->nfaces ? fam_heading : fam_main;
    return 0;
}

void pk_uiw_set_glyph_family(const PkUiFamily *fam) { g_glyph = fam && fam->nfaces ? fam : NULL; }

void pk_uiw_shutdown(void)
{
    for (int i = 0; i < g_ntex; i++)
        if (g_tex[i].ok) pk_texture_free(&g_tex[i].tex);
    g_ntex = 0;
    for (int i = 0; i < g_narr; i++)
        for (int k = 0; k < g_arr[i].n; k++) pk_texture_free(&g_arr[i].sl[k]);
    g_narr = 0;
}

static const PkUiFamily *family(const char *font_pkg)
{
    if (font_pkg && strstr(font_pkg, "Font_Heading")) return g_head;
    if (g_glyph && font_pkg && strstr(font_pkg, "promptfont")) return g_glyph;
    return g_main;   /* Font_Main (Oswald) e padrao */
}

static void measure(void *user, const char *font, float size_pt, const char *s, float *w, float *lh, float *bl)
{
    (void)user;
    const PkUiFamily *fam = family(font);
    float sc = pk_ui_layout_scale();
    float px = pk_ui_points_to_px(size_pt);   /* ja na escala da tela */
    *w = pk_ui_text_width(fam, px, s) / sc;
    const PkFont *f = fam->faces[fam->metric];
    if (!f) { *lh = px / sc; *bl = *lh * 0.8f; return; }
    float fsc = pk_font_scale_for_points(f, size_pt);   /* layout 1080p */
    *lh = (float)(f->ascent - f->descent + f->line_gap) * fsc;
    *bl = *lh + (float)f->descent * fsc;
}

PkWHost pk_uiw_host(void)
{
    PkWHost h = { NULL, measure };
    return h;
}

static uint32_t g_frame;
void pk_uiw_tick(void) { g_frame++; }

int pk_uiw_trim(uint32_t idle)
{
    int n = 0;
    for (int i = 0; i < g_ntex; i++) {
        const TexEnt *e = &g_tex[i];
        if (g_frame - e->used <= idle || (!strstr(e->path, "/EventScript/") && !strstr(e->path, "/Art/Character/Fam/"))) continue;
        if (e->ok) { pk_texture_free(&g_tex[i].tex); n++; }
        g_tex[i--] = g_tex[--g_ntex];
    }
    return n;
}

static const TexEnt *get_tex(const char *res)
{
    /* so por string: o endereco de 'res' pode ser reusado por outro PkWidgetSys */
    for (int i = 0; i < g_ntex; i++)
        if (!strcmp(g_tex[i].path, res)) { g_tex[i].used = g_frame; return g_tex[i].ok ? &g_tex[i] : NULL; }
    TexEnt *e = NULL;
    if (g_ntex < TEX_CACHE) e = &g_tex[g_ntex++];
    else {
        for (int i = 0; i < g_ntex; i++)
            if (g_frame - g_tex[i].used > TEX_IDLE && (!e || g_tex[i].used < e->used)) e = &g_tex[i];
        if (!e) {
            static int s_n;
            if (s_n++ < 5) pk_logf("[UIW] cache de texturas cheio (%d em uso): %s nao desenhada", g_ntex, res);
            return NULL;
        }
        if (e->ok) pk_texture_free(&e->tex);
    }
    memset(e, 0, sizeof(*e));
    e->used = g_frame;
    e->res = res;
    snprintf(e->path, sizeof(e->path), "%s", res);
    char ip[320];
    pk_game_path_to_ios(res, ip, sizeof(ip));
    uint64_t t0 = pk_hitch_now();
    e->ok = pk_texture_load_ex(g_ios, ip, 1024, 1, &e->tex) == 0 && e->tex.gl_id;
    uint32_t us = (uint32_t)(pk_hitch_now() - t0);
    if (us > 4000) pk_logf("[UIW] textura em %u us: %s", (unsigned)us, res);
    if (!e->ok) pk_logf("[UIW] textura da UI falhou: %s", res);
    e->mask = pk_uimask_find(res);
    return e->ok ? e : NULL;
}

static const PkTexture *get_arr_slice(const char *res, const PkUiMask **mask);
void pk_uiw_preload(const char *const *res, int n)
{
    uint64_t t0 = pk_hitch_now();
    for (int i = 0; i < n; i++) {
        const PkUiMask *m;
        char r[180];
        snprintf(r, sizeof(r), "%s#0", res[i]);
        if (strstr(res[i], "/T2DArray_")) get_arr_slice(r, &m);
        else get_tex(res[i]);
    }
    pk_logf("[UIW] %d texturas adiantadas em %u ms", n, (unsigned)((pk_hitch_now() - t0) / 1000));
}

static const PkTexture *get_arr_slice(const char *res, const PkUiMask **mask)
{
    const char *h = strrchr(res, '#');
    if (!h) return NULL;
    int len = (int)(h - res), sl = atoi(h + 1);
    ArrEnt *e = NULL;
    for (int i = 0; i < g_narr && !e; i++)
        if ((int)strlen(g_arr[i].path) == len && !strncmp(g_arr[i].path, res, (size_t)len)) e = &g_arr[i];
    if (!e) {
        if (g_narr >= ARR_CACHE) return NULL;
        e = &g_arr[g_narr++];
        memset(e, 0, sizeof(*e));
        snprintf(e->path, sizeof(e->path), "%.*s", len, res);
        char ip[320];
        pk_game_path_to_ios(e->path, ip, sizeof(ip));
        /* 1920x1080 -> 960x540 (amostragem de blocos): ~260 KB de DXT1 por fatia */
        e->n = pk_texture_load_array(g_ios, ip, 960, e->sl, ARR_SLICES);
        if (e->n <= 0) pk_logf("[UIW] Texture2DArray da UI falhou: %s", e->path);
        for (int i = 0; i < e->n; i++) {
            char r[180];
            snprintf(r, sizeof(r), "%s#%d", e->path, i);
            e->mask[i] = pk_uimask_find(r);
        }
    }
    if (sl < 0 || sl >= e->n) return NULL;
    *mask = e->mask[sl];
    return &e->sl[sl];
}

static int g_bl_on;   /* capturando para o BackgroundBlur */

/* borda interna de um recorte -> inteiro da tela com o mesmo conjunto de pixels (centro i + 0,5 >= x): o vertice nao cai em fracao de
 * pixel, que a GPU arredondaria sem corrigir o UV. Bordas do quad original e o alvo de 480x272 ficam como estao. */
static float snap_edge(float x, float a, float b)
{
    float r = ceilf(x - 0.5f);
    return g_bl_on || x == a || x == b || r <= fminf(a, b) || r >= fmaxf(a, b) ? x : r;
}

/* Imagem so nas partes visiveis (pk_uimask.h). whole = girada ou em perspectiva: uma caixa so (retangulos vizinhos girados podem
 * deixar fresta). Pequena, muito reduzida (a tabela vale ate o mip 2) ou com pouco a ganhar: quad inteiro. */
#define TRIM_MIN 1500.0f   /* pixels */
static void draw_trim(const PkTexture *t, const PkUiMask *m, int chroma, int whole, float x, float y, float w, float h, const float uv[4], uint32_t col)
{
    float ar = fabsf(w * h), du = uv[2] - uv[0], dv = uv[3] - uv[1];
    PkUiRect box;
    if (m && pk_uimask_on() && ar >= TRIM_MIN && du != 0.0f && dv != 0.0f && fabsf(du) * (float)t->w <= 5.0f * fabsf(w) && fabsf(dv) * (float)t->h <= 5.0f * fabsf(h)) {
        const PkUiRect *r = pk_uimask_rects(m);
        int n = m->n;
        if (whole && n > 1) {
            box = r[0];
            for (int i = 1; i < n; i++) {
                if (r[i].u0 < box.u0) box.u0 = r[i].u0;
                if (r[i].v0 < box.v0) box.v0 = r[i].v0;
                if (r[i].u1 > box.u1) box.u1 = r[i].u1;
                if (r[i].v1 > box.v1) box.v1 = r[i].v1;
            }
            r = &box;
            n = 1;
        }
        float q[PK_UIMASK_MAX][4], sum = 0.0f, opq = 0.0f;
        uint8_t op[PK_UIMASK_MAX];
        int k = 0;
        float ua = fminf(uv[0], uv[2]), ub = fmaxf(uv[0], uv[2]), va = fminf(uv[1], uv[3]), vb = fmaxf(uv[1], uv[3]);
        for (int i = 0; i < n; i++) {
            float a = fmaxf(ua, r[i].u0 / PK_UIMASK_ONE), b = fmaxf(va, r[i].v0 / PK_UIMASK_ONE);
            float c = fminf(ub, r[i].u1 / PK_UIMASK_ONE), d = fminf(vb, r[i].v1 / PK_UIMASK_ONE);
            if (a >= c || b >= d) continue;
            q[k][0] = a; q[k][1] = b; q[k][2] = c; q[k][3] = d;
            float s = (c - a) * (d - b) / fabsf(du * dv) * ar;
            sum += s;
            op[k] = !whole && !chroma && r[i].opaque && col == 0xFFFFFFFFu;
            if (op[k++]) opq += s;
        }
        int split = opq >= 10.0f * TRIM_MIN;   /* os opacos valem um lote a parte */
        if (ar - sum >= TRIM_MIN || split || !k) {
            for (int pass = split ? 0 : 1; pass < 2; pass++)
                for (int i = 0; i < k; i++) {
                    if (split && op[i] == pass) continue;
                    float x0 = x + (q[i][0] - uv[0]) / du * w, x1 = x + (q[i][2] - uv[0]) / du * w;
                    float y0 = y + (q[i][1] - uv[1]) / dv * h, y1 = y + (q[i][3] - uv[1]) / dv * h;
                    if (!whole) {
                        x0 = snap_edge(x0, x, x + w); x1 = snap_edge(x1, x, x + w);
                        y0 = snap_edge(y0, y, y + h); y1 = snap_edge(y1, y, y + h);
                        if (x0 == x1 || y0 == y1) continue;
                        q[i][0] = uv[0] + (x0 - x) / w * du; q[i][2] = uv[0] + (x1 - x) / w * du;
                        q[i][1] = uv[1] + (y0 - y) / h * dv; q[i][3] = uv[1] + (y1 - y) / h * dv;
                    }
                    if (!pass) pk_ui_image_opaque(t->gl_id, x0, y0, x1 - x0, y1 - y0, q[i][0], q[i][1], q[i][2], q[i][3]);
                    else if (chroma) pk_ui_image_chroma(t->gl_id, x0, y0, x1 - x0, y1 - y0, q[i][0], q[i][1], q[i][2], q[i][3], col);
                    else pk_ui_image(t->gl_id, x0, y0, x1 - x0, y1 - y0, q[i][0], q[i][1], q[i][2], q[i][3], col);
                }
            return;
        }
    }
    if (chroma) pk_ui_image_chroma(t->gl_id, x, y, w, h, uv[0], uv[1], uv[2], uv[3], col);
    else pk_ui_image(t->gl_id, x, y, w, h, uv[0], uv[1], uv[2], uv[3], col);
}

static uint32_t pack(const uint8_t c[4])
{
    return (uint32_t)c[0] << 24 | (uint32_t)c[1] << 16 | (uint32_t)c[2] << 8 | c[3];
}

/* Box (1) / Border (2): 9 fatias; margem = fracao da imagem, tamanho em pixels = margem * ImageSize */
static void nine_slice(const TexEnt *t, int whole, const PkWDraw *d, float sc, uint32_t col)
{
    float x[4], y[4], u[4], v[4];
    float ml = d->margin[0] * d->img[0] * sc, mr = d->margin[2] * d->img[0] * sc;
    float mt = d->margin[1] * d->img[1] * sc, mb = d->margin[3] * d->img[1] * sc;
    x[0] = d->x * sc; x[3] = (d->x + d->w) * sc; x[1] = x[0] + ml; x[2] = x[3] - mr;
    y[0] = d->y * sc; y[3] = (d->y + d->h) * sc; y[1] = y[0] + mt; y[2] = y[3] - mb;
    u[0] = 0; u[1] = d->margin[0]; u[2] = 1 - d->margin[2]; u[3] = 1;
    v[0] = 0; v[1] = d->margin[1]; v[2] = 1 - d->margin[3]; v[3] = 1;
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            if (i == 1 && j == 1 && d->draw_as == 2) continue;   /* Border: sem o centro */
            if (x[i + 1] <= x[i] || y[j + 1] <= y[j]) continue;
            const float uv[4] = { u[i], v[j], u[i + 1], v[j + 1] };
            draw_trim(&t->tex, t->mask, 0, whole, x[i], y[j], x[i + 1] - x[i], y[j + 1] - y[j], uv, col);
        }
}

/* imagens geradas pela CPU: 0 = ruido L8 (2 texturas alternadas: a GPU ainda pode ler a do quadro anterior), 1 = queima RGBA */
static GLuint px_texture(int kind, const PkWDraw *d)
{
    static GLuint s_t[3];
    static uint32_t s_gen[2];
    static int s_cur, s_has[2];
    if (s_has[kind] && s_gen[kind] == d->px_gen) return s_t[kind ? 2 : s_cur];
    if (!kind) s_cur ^= 1;
    int i = kind ? 2 : s_cur, novo = !s_t[i];
    if (novo) glGenTextures(1, &s_t[i]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s_t[i]);
    GLenum f = kind ? GL_RGBA : GL_LUMINANCE;
    if (novo) {
        GLint flt = kind ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, flt);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, flt);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, f, d->px_w, d->px_h, 0, f, GL_UNSIGNED_BYTE, d->px);
    } else glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, d->px_w, d->px_h, f, GL_UNSIGNED_BYTE, d->px);
    s_has[kind] = 1;
    s_gen[kind] = d->px_gen;
    return s_t[i];
}

/* ---- BackgroundBlur (ver pk_uiw.h) ---- */
#define BLUR_W 480
#define BLUR_H 272
static GLuint g_bl_tex, g_bl_fbo;
static int    g_bl_seen, g_bl_prev;   /* widgets com desfoque neste quadro e no anterior */

static void blur_flush(void)
{
    if (!g_bl_on) return;
    g_bl_on = 0;
    pk_post_set_screen(0, 0, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, 960, 544);
    pk_ui_begin();
    /* opaca: o alfa que vem do pos-processo sao marcas (foco, emissivo, Fam e copos), nao transparencia; misturado, a Fam e os copos ficavam pretos */
    pk_ui_image_opaque(g_bl_tex, 0, 0, 960, 544, 0, 1, 1, 0);
    pk_ui_end();
}

void pk_uiw_frame_begin(void)
{
    g_bl_prev = g_bl_seen;
    g_bl_seen = 0;
    if (!g_bl_prev || !pk_post_on()) return;
    if (!g_bl_fbo) {
        glGenTextures(1, &g_bl_tex);
        glBindTexture(GL_TEXTURE_2D, g_bl_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, BLUR_W, BLUR_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glGenFramebuffers(1, &g_bl_fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g_bl_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_bl_tex, 0);
        GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        pk_logf("[UIW] BackgroundBlur: textura %dx%d (0x%x)", BLUR_W, BLUR_H, (unsigned)st);
    }
    g_bl_on = 1;
    pk_post_set_screen(g_bl_fbo, BLUR_W, BLUR_H);
    glBindFramebuffer(GL_FRAMEBUFFER, g_bl_fbo);
    glViewport(0, 0, BLUR_W, BLUR_H);
    glClear(GL_COLOR_BUFFER_BIT);
}

void pk_uiw_frame_end(void) { blur_flush(); }

/* persp != NULL: matriz do espaco 1920x1080 para (X, Y, W) (ver pk_ui_set_persp), depois da rotacao do widget */
static void uiw_draw_impl(const PkWidgetSys *ws, unsigned int video_tex, float video_u1, float video_v1,
                          float ox, float oy, float extra_sc, const float *persp)
{
    static const char *s_warned[16];
    static int s_nwarned;
    float base = pk_ui_layout_scale();
    float sc = base * extra_sc;
    float oxp = ox * base, oyp = oy * base;
    if (ws->blur >= 1.0f && ws->ndraws && ++g_bl_seen >= g_bl_prev) blur_flush();   /* so o de cima desfoca (e tudo o que ha abaixo) */
    pk_ui_begin();
    if (persp) {   /* os quads saem em q = p * sc; a tela, em pixels */
        float h[9];
        for (int k = 0; k < 9; k++) h[k] = persp[k] * (k < 6 ? 1.0f / sc : 1.0f) * (k % 3 < 2 ? base : 1.0f);
        pk_ui_set_persp(h);
    }
    for (int i = 0; i < ws->ndraws; i++) {
        const PkWDraw *d = &ws->draws[i];
        uint32_t col = pack(d->rgba);
        if (!d->rgba[3] && (d->kind != 1 || !d->shadow_rgba[3])) continue;   /* alfa 0 depois de arredondar */
        float dx = oxp + d->x * sc, dy = oyp + d->y * sc, dw = d->w * sc, dh = d->h * sc;
        if (d->has_rot) {
            /* layout p -> A p + T; aqui os quads ja saem em pixels q = p*sc + o -> A q + (T*sc + o - A o) */
            float r[6];
            memcpy(r, d->rot, sizeof(r));
            if (d->has_rot == 1) { r[4] = -r[1]; r[5] = r[0]; }
            r[2] = r[2] * sc + oxp - (r[0] * oxp + r[4] * oyp);
            r[3] = r[3] * sc + oyp - (r[1] * oxp + r[5] * oyp);
            pk_ui_set_affine(r);
        } else pk_ui_set_affine(NULL);
        if (d->kind == 1) {
            const PkUiFamily *fam = family(d->font);
            float px = pk_ui_points_to_px(d->size_pt * extra_sc);
            float bx = dx, by = oyp + (d->y + d->baseline) * sc;
            int native = d->native && extra_sc == 1.0f;
            pk_ui_set_letter(d->ls * sc);
            if (d->glow > 0.0f && d->glow_rgba[3]) {
                /* 8 copias a meia largura com alfa 0,35: perto da letra somam ~0,8 e somem para fora */
                static const float k_dir[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 0.7f, 0.7f }, { -0.7f, 0.7f }, { 0.7f, -0.7f }, { -0.7f, -0.7f } };
                uint8_t gc[4] = { d->glow_rgba[0], d->glow_rgba[1], d->glow_rgba[2], (uint8_t)(d->glow_rgba[3] * 0.35f) };
                for (int k = 0; k < 8; k++)
                    pk_ui_text_ex(fam, px, bx + k_dir[k][0] * d->glow * 0.5f * sc, by + k_dir[k][1] * d->glow * 0.5f * sc, pack(gc), d->text, native);
            }
            if (d->shadow_rgba[3])
                pk_ui_text_ex(fam, px, bx + d->shadow[0] * sc, by + d->shadow[1] * sc, pack(d->shadow_rgba), d->text, native);
            pk_ui_text_ex(fam, px, bx, by, col, d->text, native);
            pk_ui_set_letter(0.0f);
            continue;
        }
        if (d->px && !d->burn_on) {
            pk_ui_image(px_texture(0, d), dx, dy, dw, dh, d->uv[0], d->uv[1], d->uv[2], d->uv[3], col);
            continue;
        }
        if (d->res_kind == PKW_RES_NONE) {
            pk_ui_rect(dx, dy, dw, dh, col);
            continue;
        }
        if (d->res_kind != PKW_RES_TEXTURE) {
            /* material/MediaTexture de video: usa o video atual (ChromaKey = fundo verde recortado) */
            if (d->res && strstr(d->res, "/T2DArray_") && strchr(d->res, '#')) {
                /* BaseM_T2DArrayAnimation com UseChromaKey (WB_PlayerAnimation) */
                static const float k_all[4] = { 0, 0, 1, 1 };
                const PkUiMask *am = NULL;
                const PkTexture *t = get_arr_slice(d->res, &am);
                if (t) draw_trim(t, am, 1, d->has_rot || persp, dx, dy, dw, dh, k_all, col);
            } else if (video_tex && d->res && strstr(d->res, "ChromaKey")) {
                pk_ui_image_chroma(video_tex, dx, dy, dw, dh, 0, 0, video_u1, video_v1, col);
            } else if (video_tex && d->res && (strstr(d->res, "/Movie/") || strstr(d->res, "MT_Comic_Movie"))) {
                pk_ui_image(video_tex, dx, dy, dw, dh, 0, 0, video_u1, video_v1, col);
            } else if (d->res && (strstr(d->res, "/Movie/") || strstr(d->res, "MT_Comic_Movie") || strstr(d->res, "ChromaKey"))) {
                /* video ainda sem quadro: nada a desenhar */
            } else {
                int seen = 0;
                for (int k = 0; k < s_nwarned; k++) seen |= s_warned[k] == d->res;
                if (seen) continue;
                if (s_nwarned < 16) s_warned[s_nwarned++] = d->res;
                pk_logf("[UNIMPLEMENTED] UI: brush com recurso nao textura: %s", d->res ? d->res : "?");
            }
            continue;
        }
        const TexEnt *te = get_tex(d->res);
        if (!te) continue;
        const PkTexture *t = &te->tex;
        if (d->burn_on) {
            pk_ui_burn_prepare(px_texture(1, d));
            if (d->burn[0] > 0.0f || d->burn[1] > 0.0f) {
                pk_ui_image_burn(t->gl_id, dx, dy, dw, dh, d->burn, (float)d->rgba[3] / 255.0f);
                for (int e = 0; e < PK_BURN_EMBERS; e++) {
                    float ex, ey, es, ec[4];
                    uint8_t c8[4];
                    if (!pk_cardburn_ember(e, d->burn[0], d->burn[2] >= 1.0f, &ex, &ey, &es, ec)) continue;
                    es *= dh / 400.0f;
                    for (int q = 0; q < 4; q++) c8[q] = (uint8_t)(ec[q] * 255.0f);
                    pk_ui_rect(dx + ex * dw - es * 0.5f, dy + ey * dh - es * 0.5f, es, es, pack(c8));
                }
                continue;
            }
        }
        if (d->draw_as == 1 || d->draw_as == 2) {
            PkWDraw dd = *d;
            dd.x = (ox + d->x * extra_sc) / extra_sc;
            dd.y = (oy + d->y * extra_sc) / extra_sc;
            nine_slice(te, d->has_rot || persp, &dd, sc, col);
        } else draw_trim(t, te->mask, 0, d->has_rot || persp, dx, dy, dw, dh, d->uv, col);
    }
    pk_ui_set_affine(NULL);
    pk_ui_end();
    pk_ui_set_persp(NULL);
}

void pk_uiw_draw(const PkWidgetSys *ws, unsigned int video_tex, float video_u1, float video_v1)
{
    uiw_draw_impl(ws, video_tex, video_u1, video_v1, 0.0f, 0.0f, 1.0f, NULL);
}

void pk_uiw_draw_at(const PkWidgetSys *ws, float ox, float oy, float extra_sc)
{
    uiw_draw_impl(ws, 0, 0.0f, 0.0f, ox, oy, extra_sc, NULL);
}

void pk_uiw_draw_persp(const PkWidgetSys *ws, const float h[9], float text_sc)
{
    uiw_draw_impl(ws, 0, 0.0f, 0.0f, 0.0f, 0.0f, text_sc, h);
}

int pk_uiw_covered_rows(const PkWidgetSys *ws)
{
    float rows = 0.0f;
    for (int i = 0; ws && i < ws->ndraws; i++) {
        const PkWDraw *d = &ws->draws[i];
        if (d->kind || d->has_rot || d->px || d->rgba[3] != 255 || d->x > 0.0f || d->y > 0.0f || d->x + d->w < PK_W_LAYOUT_W) continue;
        if (d->res_kind == PKW_RES_TEXTURE && d->draw_as != 1 && d->draw_as != 2) {
            const PkUiMask *m = d->res ? pk_uimask_find(d->res) : NULL;
            const PkUiRect *r = m && m->n == 1 ? pk_uimask_rects(m) : NULL;
            if (!r || !r->opaque || r->u0 || r->v0 || r->u1 < 16384 || r->v1 < 16384) continue;
        } else if (d->res_kind != PKW_RES_NONE) continue;
        rows = fmaxf(rows, (d->y + d->h) * pk_ui_layout_scale());
    }
    return rows > 544.0f ? 544 : (int)rows;
}
