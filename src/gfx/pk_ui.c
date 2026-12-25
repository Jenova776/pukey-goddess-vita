#include "pk_ui.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <psp2/gxm.h>
#include <psp2/kernel/processmgr.h>
#include <vitaGL.h>

#include "pk_glyph.h"
#include "pk_shcache.h"
#include "pk_shlab.h"
#include "pk_log.h"

#define ATLAS     PK_GLYPH_ATLAS
#define MAX_QUADS 2048
#define LAYOUT_W  1920.0f     /* a UI da UE e desenhada em 1920x1080 (escala por DPI) */
#define LAYOUT_H  1080.0f

static int      g_sw, g_sh, g_inited;
static PkGlyphCache *g_gc;               /* os pixels do atlas sao a propria memoria da textura */
static uint64_t g_now;
#define NPROG 5
static GLuint   g_tex, g_prog[NPROG], g_pat;   /* g_pat = padrao da queima */
static GLint    g_uproj[NPROG];
static GLuint   g_batch_tex;              /* 0 = atlas de glifos (alfa do canal R); senao textura RGBA */
static int      g_batch_mode;             /* 0 atlas, 1 RGBA, 2 video com chroma key verde, 3 queima, 4 RGBA opaca (sem mistura) */
static float    g_vtx[MAX_QUADS * 6][9];   /* x y u v r g b a w */
static int      g_nvtx;

static const char *k_vs =
    "void main(float2 aPos, float2 aUV, float4 aCol, float aW, uniform float4x4 uProj,\n"
    "  float4 out gl_Position : POSITION, float2 out vUV : TEXCOORD0, float4 out vCol : COLOR) {\n"
    "  gl_Position = mul(float4(aPos, 0.0, aW), uProj);\n"
    "  vUV = aUV;\n"
    "  vCol = aCol;\n"
    "}\n";
/* um programa por modo: com o modo num uniform, texto e imagem pagavam as contas do video e o 'discard' (que na GPU do Vita
 * desliga o descarte antecipado). Texto e imagem em half (a textura e a tela tem 8 bits): 2 instrucoes (eram 5; pk_shlab,
 * 2026-12-23). No video o recorte sai como alfa 0 em vez de 'discard': com a mistura ligada da no mesmo. A conta do verde fica em
 * float: em half 1 ou 2 pixels de borda por tela mudam de lado no limiar 0,25 (ui_test com PK_GLHALF=1). */
#define FS_IN "half4 main(float2 vUV : TEXCOORD0, half4 vCol : COLOR, uniform sampler2D uTex : TEXUNIT0) : COLOR {\n"
static const char *k_fs[3] = {
    FS_IN "  return half4(vCol.rgb, vCol.a * (half)tex2D(uTex, vUV).r);\n}\n",   /* 0 texto / cor chapada (atlas G8) */
    FS_IN "  return vCol * (half4)tex2D(uTex, vUV);\n}\n",                          /* 1 imagem */
    FS_IN                                                                   /* 2 video com fundo verde */
    "  float4 t = tex2D(uTex, vUV);\n"
    "  float m = max(t.r, t.b);\n"
    "  float k = t.g - m;\n"
    "  t.g = min(t.g, m + k * 0.2);\n"
    "  return vCol * half4(t.rgb, k <= 0.25);\n"
    "}\n",
};

/* 3: carta queimando (contas do M_SkillCardBurn, ver pk_cardburn.c); vCol = Dissolve, Preheat, fase, alfa */
static const char *k_fs_burn =
    "half ss(half x) { return x * x * (3.0 - 2.0 * x); }\n"
    "float4 main(float2 vUV : TEXCOORD0, float4 vCol : COLOR, uniform sampler2D uTex : TEXUNIT0,\n"
    "            uniform sampler2D uPat : TEXUNIT1) : COLOR {\n"
    "  half4 t = tex2D(uTex, vUV);\n"
    "  float2 pu = float2(vCol.b > 1.0 ? 1.0 - vUV.x : vUV.x, vUV.y);\n"
    "  half3 p = tex2D(uPat, pu).rgb;\n"
    "  half dis = vCol.r;\n"
    "  half cut = 0.14 - dis * 1.12;\n"
    "  half d = (min(p.g * 1.5 - 0.25, 0.98) + cut) * (1.0 + 5.0 * p.b);\n"
    "  half w = (1.0 - 0.55 * dis) * 0.075;\n"
    "  half ch = saturate((d - w) * 20.0);\n"
    "  half he = (1.0 - ss(saturate((d - w - 0.05) * 20.0))) * 0.35;\n"
    "  half q = saturate(d / w);\n"
    "  half e = ss(saturate((q - 0.02) * 2.32558));\n"
    "  half gl = (1.0 - q) * (1.0 - ss(saturate((dis - 0.92) * 12.5))) * 0.4\n"
    "          * (0.9 + 0.1 * sin((vCol.b + vUV.x * 1.3 + vUV.y * 2.1) * 6.28318));\n"
    "  half3 b = t.rgb * t.rgb;\n"
    "  half3 hot = half3(0.28, 0.065, 0.012);\n"
    "  half3 x = lerp(half3(0.02, 0.008, 0.004), lerp(b, hot, he), ch);\n"
    "  x = lerp(x, half3(0.45, 0.09, 0.02), (half)vCol.g);\n"
    "  half3 fire = lerp(half3(0.95, 0.45, 0.12), half3(0.9, 0.16, 0.015), e);\n"
    "  x = lerp(x, fire, gl);\n"
    "  half a = saturate((min(p.r * 1.5 - 0.25, 0.98) + cut) * 60.0);\n"
    "  return float4(sqrt(x), t.a * vCol.a * a);\n"
    "}\n";

static GLuint compile(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type);
    pk_shader_compile(s, type == GL_CG_VERTEX_SHADER_EXT, src);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = "";
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        pk_logf("[UI] shader nao compilou: %s", log);
    }
    return s;
}

/* Textura G8 linear cuja memoria e escrita direto pela CPU (1 glifo = poucas linhas; antes cada letra nova reenviava
 * 1 MB). So areas ainda nao usadas sao escritas, entao nao ha corrida com o quadro que a GPU esta desenhando; a
 * limpeza do atlas espera a GPU (atlas_restart). */
static int atlas_texture(void)
{
    g_gc = (PkGlyphCache *)calloc(1, sizeof(*g_gc));
    uint8_t *pix = (uint8_t *)vglMemalign(256, ATLAS * ATLAS);
    if (!g_gc || !pix) return -1;
    glGenTextures(1, &g_tex);
    glBindTexture(GL_TEXTURE_2D, g_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    SceGxmTexture *t = vglGetGxmTexture(GL_TEXTURE_2D);
    if (!t) return -2;
    vglFree(vglGetTexDataPointer(GL_TEXTURE_2D));
    if (sceGxmTextureInitLinear(t, pix, SCE_GXM_TEXTURE_FORMAT_U8_1RRR, ATLAS, ATLAS, 0) < 0) return -3;
    sceGxmTextureSetMinFilter(t, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(t, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP);
    vglOverloadTexDataPointer(GL_TEXTURE_2D, pix);
    g_gc->pix = pix;
    pk_glyph_reset(g_gc);
    return 0;
}

static void atlas_restart(void)
{
    pk_ui_end();
    glFinish();
    pk_glyph_clear(g_gc);
}

void pk_ui_fonts_changed(void)
{
    if (!g_inited) return;
    glFinish();
    pk_glyph_reset(g_gc);
}

static void make_prog(int i, const char *fs, const char *name)
{
    GLuint v = compile(GL_CG_VERTEX_SHADER_EXT, k_vs), f = compile(GL_CG_FRAGMENT_SHADER_EXT, fs);
    pk_shlab_note(f, name);
    g_prog[i] = glCreateProgram();
    glAttachShader(g_prog[i], v);   /* vitaGL: attach antes do bind dos atributos */
    glAttachShader(g_prog[i], f);
    glBindAttribLocation(g_prog[i], 0, "aPos");
    glBindAttribLocation(g_prog[i], 1, "aUV");
    glBindAttribLocation(g_prog[i], 2, "aCol");
    glBindAttribLocation(g_prog[i], 3, "aW");
    glLinkProgram(g_prog[i]);
    g_uproj[i] = glGetUniformLocation(g_prog[i], "uProj");
}

int pk_ui_init(int screen_w, int screen_h)
{
    if (g_inited) return 0;
    g_sw = screen_w;
    g_sh = screen_h;
    int at = atlas_texture();
    if (at != 0) { pk_logf("[UI] sem memoria para o atlas (%d)", at); return -1; }
    for (int i = 0; i < 3; i++) make_prog(i, k_fs[i], i == 0 ? "ui texto" : i == 1 ? "ui imagem" : "ui video");
    make_prog(4, k_fs[1], "ui imagem opaca");   /* programa proprio: trocar a mistura do mesmo programa refaz o remendo da GPU */
    g_inited = 1;
    pk_logf("[UI] pronto: atlas %dx%d, tela %dx%d, escala do layout %.4f", ATLAS, ATLAS, g_sw, g_sh,
            (double)pk_ui_layout_scale());
    return 0;
}

void pk_ui_shutdown(void)
{
    if (!g_inited) return;
    glDeleteTextures(1, &g_tex);
    free(g_gc);
    g_gc = NULL;
    g_inited = 0;
}

float pk_ui_layout_scale(void)
{
    float sx = (float)g_sw / LAYOUT_W, sy = (float)g_sh / LAYOUT_H;
    return sx < sy ? sx : sy;
}

float pk_ui_points_to_px(float points) { return points * (96.0f / 72.0f) * pk_ui_layout_scale(); }

static const PkGlyphSlot *get_glyph(const PkFont *face, uint32_t gi, int px4)
{
    const PkGlyphSlot *g = pk_glyph_get(g_gc, face, gi, px4);
    if (g) return g;
    /* cheio (atlas ou tabela): descarrega o que ja foi enfileirado com o atlas atual e recomeca */
    atlas_restart();
    g_gc->rebuilds++;
    pk_logf("[UI] atlas de glifos cheio: reconstruindo (%d)", g_gc->rebuilds);
    return pk_glyph_get(g_gc, face, gi, px4);
}

static void use_tex_mode(GLuint tex, int mode)
{
    if (g_batch_tex == tex && g_batch_mode == mode) return;
    pk_ui_end();
    g_batch_tex = tex;
    g_batch_mode = mode;
}

static void use_tex(GLuint tex) { use_tex_mode(tex, tex ? 1 : 0); }

static int   g_has_rot;
static float g_rot[6];

void pk_ui_set_rotation(const float rot[4])
{
    if (!rot) { g_has_rot = 0; return; }
    const float m[6] = { rot[0], rot[1], rot[2], rot[3], -rot[1], rot[0] };
    pk_ui_set_affine(m);
}

void pk_ui_set_affine(const float m[6])
{
    g_has_rot = m != NULL;
    if (m) memcpy(g_rot, m, sizeof(g_rot));
}

static int   g_has_persp;
static float g_lens;
static float g_persp[9];

void pk_ui_set_persp(const float h[9])
{
    g_has_persp = h != NULL;
    if (h) memcpy(g_persp, h, sizeof(g_persp));
}

void pk_ui_set_lens(float k) { g_lens = k; }

/* a lente do pos-processo le a cena em q = p (1 + k |p|2) (uv a partir do centro): um ponto que estava em q aparece no p que resolve a conta */
static void lens_point(float *x, float *y, float w)
{
    float qx = *x / (w * 960.0f) - 0.5f, qy = *y / (w * 544.0f) - 0.5f;
    float q = sqrtf(qx * qx + qy * qy), p = q;
    if (q < 1e-4f) return;
    for (int i = 0; i < 4; i++) p -= (p + g_lens * p * p * p - q) / (1.0f + 3.0f * g_lens * p * p);
    *x = (qx * p / q + 0.5f) * w * 960.0f;
    *y = (qy * p / q + 0.5f) * w * 544.0f;
}

static void push_quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t rgba)
{
    if (g_nvtx + 6 > MAX_QUADS * 6) { GLuint t = g_batch_tex; int m = g_batch_mode; pk_ui_end(); g_batch_tex = t; g_batch_mode = m; }
    float r = (float)(rgba >> 24) / 255.0f, gg = (float)((rgba >> 16) & 255) / 255.0f;
    float b = (float)((rgba >> 8) & 255) / 255.0f, a = (float)(rgba & 255) / 255.0f;
    const float q[6][4] = { { x0, y0, u0, v0 }, { x1, y0, u1, v0 }, { x1, y1, u1, v1 },
                            { x0, y0, u0, v0 }, { x1, y1, u1, v1 }, { x0, y1, u0, v1 } };
    for (int i = 0; i < 6; i++) {
        float *v = g_vtx[g_nvtx++];
        v[0] = q[i][0]; v[1] = q[i][1]; v[2] = q[i][2]; v[3] = q[i][3];
        if (g_has_rot) {
            v[0] = g_rot[0] * q[i][0] + g_rot[4] * q[i][1] + g_rot[2];
            v[1] = g_rot[1] * q[i][0] + g_rot[5] * q[i][1] + g_rot[3];
        }
        v[4] = r; v[5] = gg; v[6] = b; v[7] = a;
        v[8] = 1.0f;
        if (g_has_persp) {   /* x, y e w: a GPU divide e recorta o que passa atras da camera */
            float x = v[0], y = v[1];
            v[0] = g_persp[0] * x + g_persp[3] * y + g_persp[6];
            v[1] = g_persp[1] * x + g_persp[4] * y + g_persp[7];
            v[8] = g_persp[2] * x + g_persp[5] * y + g_persp[8];
            if (g_lens > 0.0f && v[8] > 1.0f) lens_point(&v[0], &v[1], v[8]);
        }
    }
}

void pk_ui_begin(void)
{
    g_nvtx = 0;
    g_batch_tex = 0;
    g_batch_mode = 0;
    g_now = sceKernelGetProcessTimeWide();
}

void pk_ui_rect(float x, float y, float w, float h, uint32_t rgba)
{
    const float c = 2.0f / ATLAS;   /* centro do bloco branco */
    /* cheio e grande (fundo preto dos quadrinhos, fade fechado): sem mistura; o atlas lido como imagem da (r, r, r, 1) */
    use_tex_mode(0, (rgba & 255) == 255 && w * h >= 15000.0f ? 4 : 0);
    push_quad(x, y, x + w, y + h, c, c, c, c, rgba);
}

void pk_ui_image(unsigned int tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                 uint32_t rgba)
{
    if (!tex) return;
    use_tex(tex);
    push_quad(x, y, x + w, y + h, u0, v0, u1, v1, rgba);
}

void pk_ui_image_opaque(unsigned int tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1)
{
    if (!tex) return;
    use_tex_mode(tex, 4);
    push_quad(x, y, x + w, y + h, u0, v0, u1, v1, 0xFFFFFFFFu);
}

void pk_ui_image_chroma(unsigned int tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                        uint32_t rgba)
{
    if (!tex) return;
    use_tex_mode(tex, 2);
    push_quad(x, y, x + w, y + h, u0, v0, u1, v1, rgba);
}

/* largura do texto; com draw desenha a partir da linha de base (x, y) */
void pk_ui_burn_warm(void)
{
    if (!g_inited || g_prog[3]) return;
    pk_ui_end();
    make_prog(3, k_fs_burn, "ui queima");
}

void pk_ui_burn_prepare(unsigned int pattern)
{
    g_pat = pattern;
    pk_ui_burn_warm();
}

void pk_ui_image_burn(unsigned int tex, float x, float y, float w, float h, const float burn[3], float alpha)
{
    if (!tex || !g_prog[3]) return;
    use_tex_mode(tex, 3);
    push_quad(x, y, x + w, y + h, 0, 0, 1, 1, 0xffffffffu);
    for (int i = g_nvtx - 6; i < g_nvtx; i++) {
        memcpy(&g_vtx[i][4], burn, 3 * sizeof(float));
        g_vtx[i][7] = alpha;
    }
}

static float g_ls;
void pk_ui_set_letter(float px) { g_ls = px; }

static float run_text(const PkUiFamily *fam, float px, float x, float y, uint32_t rgba, const char *s, int draw, int native)
{
    float x0 = x, pt = px * 72.0f / 96.0f, fsc = 0.0f;
    uint32_t prev = 0;
    const PkFont *face = NULL;
    int px4 = draw ? pk_glyph_raster_size(g_gc, px, native, g_now) : 0;
    /* no tamanho exato o glifo cai em pixels inteiros (nitido); escalado ou girado fica na posicao fracionaria */
    int snap = draw && !g_has_rot && !g_has_persp && px4 == (int)(px * 4.0f + 0.5f);
    float k = draw && !snap ? px * 4.0f / (float)px4 : 1.0f;
    PkThai th = { 0, 0, 0 };
    while (*s) {
        uint32_t cp = pk_thai_shape(&th, pk_utf8_next(&s), s);
        if (cp == '\n' || cp == '\r') break;
        const PkGlyphMetr *m = pk_glyph_metric(g_gc, fam, cp);
        if (!m->face) {
            static uint32_t s_warned[64];   /* avisa uma vez por codepoint (o texto e redesenhado a cada quadro) */
            static int s_nw;
            int seen = 0;
            for (int i = 0; i < s_nw; i++) seen |= s_warned[i] == cp;
            if (!seen && s_nw < 64) {
                s_warned[s_nw++] = cp;
                pk_logf("[UNIMPLEMENTED] glifo U+%04X sem face carregada (sub-fonte da UE)", cp);
            }
            prev = 0;
            continue;
        }
        if (m->face != face) {
            face = m->face;
            fsc = pk_font_scale_for_points(face, pt);
            prev = 0;
        }
        if (prev) x += pk_glyph_kern(g_gc, face, prev, m->gi) * fsc;
        const PkGlyphSlot *g = draw ? get_glyph(face, m->gi, px4) : NULL;
        if (g && g->ok) {
            use_tex(0);
            float gx, gy;
            if (snap) { gx = floorf(x + 0.5f) + g->xoff; gy = floorf(y + 0.5f) + g->yoff; }
            else { gx = x + g->xoff * k; gy = y + g->yoff * k; }
            const float inv = 1.0f / ATLAS;
            push_quad(gx, gy, gx + g->w * k, gy + g->h * k, g->x * inv, g->y * inv, (g->x + g->w) * inv, (g->y + g->h) * inv, rgba);
        }
        x += m->adv * fsc + (draw ? g_ls : 0.0f);
        prev = m->gi;
    }
    return x - x0;
}

float pk_ui_text_ex(const PkUiFamily *fam, float px, float x, float y, uint32_t rgba, const char *utf8, int native)
{
    return run_text(fam, px, x, y, rgba, utf8, 1, native);
}

float pk_ui_text(const PkUiFamily *fam, float px, float x, float y, uint32_t rgba, const char *utf8)
{
    return run_text(fam, px, x, y, rgba, utf8, 1, 1);
}

float pk_ui_text_width(const PkUiFamily *fam, float px, const char *utf8)
{
    return run_text(fam, px, 0, 0, 0, utf8, 0, 1);
}

void pk_ui_metrics(const PkUiFamily *fam, float px, float *ascent, float *descent)
{
    const PkFont *f = fam->faces[fam->metric];
    float sc = f ? pk_font_scale_for_points(f, px * 72.0f / 96.0f) : 0.0f;
    if (ascent) *ascent = f ? f->ascent * sc : 0.0f;
    if (descent) *descent = f ? f->descent * sc : 0.0f;
}

void pk_ui_end(void)
{
    if (!g_inited || g_nvtx == 0) return;
    /* projecao ortografica (coluna-maior, sem transpor: no CG fica mul(v, M)) */
    float m[16] = { 0 };
    m[0] = 2.0f / (float)g_sw;
    m[5] = -2.0f / (float)g_sh;
    m[10] = -1.0f;
    m[12] = -1.0f;
    m[13] = 1.0f;
    m[15] = 1.0f;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    int pi = g_batch_mode < 0 || g_batch_mode >= NPROG ? 0 : (int)g_batch_mode;
    if (pi == 4) glDisable(GL_BLEND);
    else {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    if (pi == 3) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, g_pat);
    }
    glUseProgram(g_prog[pi]);
    glUniformMatrix4fv(g_uproj[pi], 1, GL_FALSE, m);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_batch_tex ? g_batch_tex : g_tex);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(g_vtx[0]), &g_vtx[0][0]);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(g_vtx[0]), &g_vtx[0][2]);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(g_vtx[0]), &g_vtx[0][4]);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(g_vtx[0]), &g_vtx[0][8]);
    glDrawArrays(GL_TRIANGLES, 0, g_nvtx);
    glDisableVertexAttribArray(3);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    g_nvtx = 0;
}

void pk_ui_stats(int *glyphs, int *rebuilds)
{
    if (glyphs) *glyphs = g_gc ? g_gc->nglyphs : 0;
    if (rebuilds) *rebuilds = g_gc ? g_gc->rebuilds : 0;
}
