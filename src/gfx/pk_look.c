#include "pk_post.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitaGL.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>

#include "pk_iostore.h"
#include "pk_lookdata.h"
#include "pk_texlz.h"
#include "pk_shcache.h"
#include "pk_log.h"
#include "pk_shlab.h"
#include "pk_texture.h"
#include "pk_world.h"

/* Visual por nivel: M_PP_LevelLook com MI_PP_LevelLook_L2..L4 (partida) e _L2..L4_Search (busca), BlendablePriority 5, depois
 * da curva de tom. Formulas: shaders compilados dobrados com os parametros de cada instancia (tools/dxbc_fold.py), na ordem:
 *   SatCopy (L2) -> ScreenPink (L3) -> Pool (L3) -> velas -> LUT 64^3 (fundo e Fam) -> PoolTint -> fumaca -> bordas ->
 *   grao (L2); saida = lerp(cena, resultado, Strength). L4: ganho 1,1, Blobs, curva em 14 niveis, LUT, Fam com a cor
 *   original x FamOriginalGrade, mosaico de 20 px (de 1920) fora de uma elipse, copos a 50 %.
 * Mascara da Fam e dos copos = codigos no alfa da cena (PK_POST_A_*). O shader original usa a profundidade; aqui ela vem do
 * fator de foco no alfa (z = foco / (1 - k)). Na frente do foco (k = 0) so existem o balcao (topo em z = 120) e o que esta nele:
 * posicao = raio contra esse plano, ou o ponto do raio mais perto da chama, o que vier antes (APROXIMACAO).
 * UNIMPL: EyeKey/EyeFill (nao mudam nada com PartStrength.g = 1), correcao dos
 * pixels de borda da Fam. FamTrickDimGain (L3) e do cut-in da regra da Fam (0x144e3ff10), nao deste shader. */
#define TEXDIR "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Art/PostProcess/LevelLook/Textures/T_LevelLook_"

static const char *k_vs =
    "void main(float2 aPos, float4 out gl_Position : POSITION, float2 out vUV : TEXCOORD0) {\n"
    "  gl_Position = float4(aPos, 0.0, 1.0); vUV = aPos * 0.5 + 0.5; }\n";

/* Tres programas por nivel: 0 = passe final na resolucao da cena; 1 e 2 = partes suaves em 240x136 (posicao no mundo, velas,
 * cone, fumaca, bordas, copia saturada), lidas com filtro linear (APROXIMACAO: nao seguem as silhuetas ao pixel).
 * uA = Strength, tempo, foco, 1 partida / 0 busca; uB = camera, mosaico; uC/uD/uE = frente, direita, cima (raio com z = 1);
 * uS = fumaca: fase 1, fase 2, peso */
static const char *k_head =   /* passes 1 com posicao no mundo */
    "float sm(float x) { return x * x * (3.0 - 2.0 * x); }\n"
    "float smoke(sampler2D S, float2 u, float t, float4 q) {\n"
    "  float2 s = float2(sin(0.35 * t + 6.2831853 * u.y), sin(6.2831853 * u.x - 0.25 * t)) * 0.07;\n"
    "  float a = tex2D(S, saturate(u + s * q.x)).r - 0.0880933, b = tex2D(S, saturate(u + s * q.y)).r - 0.0880933;\n"
    "  return saturate((q.z * a + (1.0 - q.z) * b) * q.w + 0.0880933); }\n"
    "float flame(float3 P, float3 F) { return saturate(1.0 - length(P - F) * 0.04); }\n"
    "float4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform sampler2D uT1 : TEXUNIT1,\n"
    "  uniform sampler2D uT2 : TEXUNIT2, uniform sampler2D uT3 : TEXUNIT3, uniform sampler2D uT4 : TEXUNIT4,\n"
    "  uniform sampler2D uT5 : TEXUNIT5, uniform float4 uA, uniform float4 uB, uniform float4 uC, uniform float4 uD,\n"
    "  uniform float4 uE, uniform float4 uS) : COLOR {\n"
    "  float2 u = float2(vUV.x, 1.0 - vUV.y);\n"
    "  float k = tex2D(uT1, vUV).a; k -= step(0.5, k) * 0.50196;\n"
    "  float fam = step(0.0059, k) * step(k, 0.0098), glass = step(0.0137, k) * step(k, 0.0176);\n"
    "  float fr = step(0.0196, k), bg = 1.0 - fam;\n"
    "  float3 D = uC.xyz + uD.xyz * (vUV.x * 2.0 - 1.0) + uE.xyz * (vUV.y * 2.0 - 1.0);\n"
    "  float zt = lerp(uA.z, min(uA.z, D.z < -0.001 ? (120.0 - uB.z) / D.z : uA.z), uA.w);\n"
    "  float z = fr > 0.5 ? uA.z / max(1.0 - k * 2.00787, 0.004) : zt;\n";
/* velas: CandleA e CandleB, raio 25 cm, expoente 1,5 */
#define FS_CANDLE \
    "  float3 fA = float3(68.5, -128.5, 127.0), fB = float3(-102.5, -149.0, 127.0); float dd = 1.0 / dot(D, D);\n" \
    "  float zA = fr > 0.5 ? z : min(z, dot(fA - uB.xyz, D) * dd), zB = fr > 0.5 ? z : min(z, dot(fB - uB.xyz, D) * dd);\n" \
    "  float cd = max(flame(uB.xyz + D * zA, fA), flame(uB.xyz + D * zB, fB)); cd = cd * sqrt(cd) * bg;\n"
/* Passe final: M = 1 partida, 0 busca. Tudo que depende so da cor do pixel esta na LUT (load_lut): peso da mistura, dessaturacao
 * da SatCopy, ganhos, curva em 14 niveis e a cor da Fam no L4. LUT 4096x256: 128 fatias de azul em 2 linhas de 64 (a leitura
 * usa a fatia mais proxima e o x da a volta: GL_REPEAT), fundo embaixo e Fam em cima. s.a = codigo da mascara (pk_post.c).
 * Overlay(c, b) - c = (2 b - 1) min(c, 1 - c); ganho g: c / lerp(1 / g, 1, c). Desvio medio contra a conta anterior em imagens do
 * jogo: L2 0,3/255, L3 0,4/255, L4 0,1/255 (maximo 5 a 7) */
static const char *k_main =
    "half3 lut(sampler2D T, half3 ci, half fam) { float3 x = saturate(ci); float z = floor(x.b * 127.0 + 0.5);\n"
    "  return tex2D(T, float2(z * 0.015625 + x.r * 0.015380859 + 0.00012207,\n"
    "    x.g * 0.24609375 + fam * 0.5 + step(63.5, z) * 0.25 + 0.001953125)).rgb; }\n"
    "half4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform sampler2D uT2 : TEXUNIT2,\n"
    "  uniform sampler2D uT3 : TEXUNIT3, uniform sampler2D uT4 : TEXUNIT4, uniform sampler2D uT5 : TEXUNIT5, uniform half4 uA) : COLOR {\n"
    "  half4 s = tex2D(uTex, vUV); half3 c = s.rgb; half fam = step((half)0.0059, s.a) * step(s.a, (half)0.0098), bg = 1.0 - fam;\n"
    "  half4 x1 = tex2D(uT3, vUV);\n";

static const char *k_fs[3][3] = {
    {   /* L2. uT3 = parte 1 (1 / ganho das velas, fumaca), uT4 = parte 2 (matiz da copia saturada), uT5 = grao. Busca: sem SatCopy.
         * 0,17512 = 0,14902 / (1 - 0,14902): a LUT ja dessatura */
    "#if M\n"
    "  half3 d = tex2D(uT4, vUV).rgb * 0.35024 - 0.17512; c += d * (max(max(c.r, c.g), c.b) - min(min(c.r, c.g), c.b));\n"
    "#endif\n"
    "  half r = max(x1.r, fam); c = lut(uT2, c / lerp((half3)r, (half3)1.0, c), fam) + x1.b * half3(0.392954, 0.0222196, 0.0932983);\n"
    "  c += (tex2D(uT5, vUV * float2(1.875, 1.0546875)).rgb * 0.478432 - 0.239216) * min(c, 1.0 - c);\n"
    "  return half4(lerp(s.rgb, c, uA.x), 1.0); }\n",
        FS_CANDLE
    "  float s = smoke(uT3, u, uA.y, uS);\n"
    "  return float4(1.0 / (1.0 + 0.8 * cd), 0.0, s, 1.0); }\n",
        /* copia saturada: borrao [1 2 1]^2 de passo 4 px (de 1920), uv x 0,97166; Color blend 0,149 no passe final. Sai o matiz sem
         * luminancia x 0,5 + 0,5 */
    "float4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0) : COLOR {\n"
    "  float2 q = (vUV - 0.5) * 0.97166 + 0.5, d = float2(0.0014731, 0.0025996);\n"
    "  half3 b = (tex2D(uTex, q + d).rgb + tex2D(uTex, q - d).rgb + tex2D(uTex, q + float2(d.x, -d.y)).rgb +\n"
    "              tex2D(uTex, q + float2(-d.x, d.y)).rgb) * 0.25;\n"
    "  b = saturate(b * half3(1.13797, 0.521942, 0.732028) + half3(0.0863909, -0.0535523, -0.0529753));\n"
    "  half mn = min(min(b.r, b.g), b.b), mx = max(max(b.r, b.g), b.b);\n"
    "  b = mx - mn > 0.002 ? (b - mn) / (mx - mn) : half3(0.0);\n"
    "  b -= dot(b, half3(0.3, 0.59, 0.11)); return half4(b * 0.5 + 0.5, 1.0); }\n" },
    {   /* L3. parte 1 = cone de luz (0, -185, 393) para baixo, velas, fumaca x mascara, Screen_L3 (uT5); parte 2 = bordas
         * (fumaca que corre ao longo da borda mais proxima), cor ja multiplicada + transmissao no alfa. PoolTint = Screen de
         * (1, 0,45, 0,62) a 3 %: (1 - c) trocado por 0,7 (APROXIMACAO, ate 2/255) */
    "  half4 x2 = tex2D(uT4, vUV);\n"
    "  c += (x1.b * half3(0.287799, -0.227959, -0.110868)) * min(c, 1.0 - c);\n"
    "  half r = max(x1.a, fam); c = lerp(s.rgb, lut(uT2, c / lerp((half3)r, (half3)1.0, c), fam), uA.x);\n"
    "#if M\n"
    "  c += bg * (x1.r * half3(0.78591, 0.0444386, 0.186597) + x1.g * half3(0.021, 0.00945, 0.01302));\n"
    "#else\n"
    "  c += x1.r * half3(0.338824, 0.0409412, 0.224471) + (bg * x1.g) * half3(0.021, 0.00945, 0.01302);\n"
    "#endif\n"
    "  return half4(saturate(c) * x2.a + x2.rgb, 1.0); }\n",
        FS_CANDLE
    "  float3 P = uB.xyz + D * z; float3 v = P - float3(0.0, -185.0, 393.0); float L = length(v);\n"
    "  float pool = (1.0 - sm(saturate((P.z - 135.0) * 0.1))) * sm(saturate((-v.z / L - 0.93358) * 19.5208)) *\n"
    "               (1.0 - sm(saturate((L - 364.0) * 0.00641026))) * (1.0 - fr);\n"
    "  float s = smoke(uT3, u, uA.y, uS);\n"
    "  float2 e = (u - float2(0.497, 0.47)) * float2(2.38095, 1.6129);\n"
    "  float m = (1.0 - sm(saturate((uB.y + D.y * z + 260.0) * 0.05))) * (1.0 - sm(saturate((length(e) - 0.35) * 1.53846)));\n"
    "  return float4(s * lerp(1.0, m, uA.w) * uA.x, pool * uA.x, tex2D(uT5, u).r,\n"
    "    1.0 / ((1.0 + pool * (1.0 + 2.0 * uA.w)) * (1.0 + 3.0 * cd))); }\n",
    "float sm(float x) { return x * x * (3.0 - 2.0 * x); }\n"
    "float4 main(float2 vUV : TEXCOORD0, uniform sampler2D uT4 : TEXUNIT4, uniform float4 uA) : COLOR {\n"
    "  float2 u = float2(vUV.x, 1.0 - vUV.y);\n"
    "  float t = uA.y; float br = 1.0 + 0.2 * sin(t * 0.42), h = 0.5 - 0.5 * cos(t * 0.476);\n"
    "  float hn = 1.0 / sqrt(h * h + (1.0 - h) * (1.0 - h));\n"
    "  float a = sm(saturate((min(1.0 - u.x, u.x) - min(1.0 - u.y, u.y) + 0.08) * 6.25)), ia = 1.0 - a;\n"
    "  float al = u.x * a + u.y * ia, p1 = al * 6.28318 - t * 0.112, p2 = t * 0.168 + al * 12.5664, dr = sin(t * 0.28) * 4.0;\n"
    "  float w1 = sin(p2) + dr, w2 = dr + 3.0 + sin(p2 + 1.4), n1 = 0.4 * sin(p1), n2 = 0.4 * sin(p1 + 1.7);\n"
    "  float3 g1 = tex2D(uT4, saturate(u + float2(ia * n1 + a * w1, a * n1 + ia * w1) * 0.018)).rgb;\n"
    "  float3 g2 = tex2D(uT4, saturate(u + float2(ia * n2 + a * w2, a * n2 + ia * w2) * 0.018)).rgb; float3 g = lerp(g1, g2, h);\n"
    "  float o1 = saturate(br * saturate(hn * g.r) * lerp(0.03132, 0.14902, uA.w) * uA.x);\n"
    "  float o2 = saturate(br * saturate(hn * g.g) * lerp(0.042, 0.2, uA.w) * uA.x);\n"
    "  float3 pk = float3(1.68, 0.203, 1.113);\n"
    "  float3 c1 = lerp(pk, float3(0.858824, 0.858824, 0.858824), uA.w);\n"
    "  float3 c2 = lerp(pk, g.b * float3(0.0228785, -0.39475, -0.264569) + float3(0.838636, 0.499773, 0.837066), uA.w);\n"
    "  return float4(saturate(c1 * (o1 * (1.0 - o2)) + c2 * o2), (1.0 - o1) * (1.0 - o2)); }\n" },
    {   /* L4. uT4 = Blobs_L4 ja como (2 b - 1) a; parte 1 = mosaico (fora da elipse e da caixa do placar: x 37..103, z 137..213
         * no plano y = -170) ou fumaca (busca); uT5 = cena em 96x54 sem filtro (celulas de 10 px de 960): ler 1 px para cada lado so
         * difere na borda da celula e da o realce do material. Copos: metade da forca */
    "  half3 b = (tex2D(uT4, vUV).rgb * 2.0 - 1.0) * bg; c = lut(uT2, c + b * min(c, 0.909091 - c), fam);\n"
    "#if M == 2\n"   /* partida sem o mosaico (brinde, resultado, "Ver status"): peso 0 em tudo, 53 -> 36 instrucoes */
    "  half str = uA.x * (1.0 - 0.5 * step((half)0.0137, s.a) * step(s.a, (half)0.0176));\n"
    "  return half4(lerp(s.rgb, c, str), 1.0); }\n"
    "#elif M\n"
    "  half str = uA.x * (1.0 - 0.5 * step((half)0.0137, s.a) * step(s.a, (half)0.0176)); float2 e = float2(0.0010417, 0.0018519);\n"
    "  half3 m = tex2D(uT5, vUV).rgb, v = m * 2.0 - tex2D(uT5, vUV + e).rgb - tex2D(uT5, vUV - e).rgb;\n"
    "  c = lerp(c, saturate(m * 1.1 + clamp(v * 1.54, (half3)-0.165, (half3)0.165) - v * 0.2475), x1.r);\n"
    "  return half4(lerp(s.rgb, c, str), 1.0); }\n"
    "#else\n"
    "  return half4(lerp(s.rgb, c + x1.b * half3(0.621177, 0.0988235, 0.536471), uA.x), 1.0); }\n"
    "#endif\n",
    "  if (uA.w < 0.5) return float4(0.0, 0.0, smoke(uT3, u, uA.y, uS), 1.0);\n"
    "  float2 e = (u - float2(0.515625, 0.511111)) * float2(3.09677, 2.25);\n"
    "  float3 K = uB.xyz + D * ((-170.0 - uB.y) / min(D.y, -0.001));\n"
    "  float keep = (1.0 - fr) * bg * step(abs(K.x - 70.0), 33.0) * step(abs(K.z - 175.0), 38.0);\n"
    "  return float4(sm(saturate(length(e) - 0.5)) * uB.w * (1.0 - keep), 0.0, 0.0, 1.0); }\n",
        NULL },
};

static int    g_level, g_mode;   /* nivel e modo carregados */
static int    g_bad;             /* nivel que falhou: tenta de novo so depois de LOOK_RETRY */
static uint64_t g_bad_t;
#define LOOK_RETRY 5000000u       /* us */
#define SLOTS 5
static GLuint g_prog[SLOTS], g_lut, g_grain;
static GLint  g_u[SLOTS][6];
int pk_look_all;                 /* diagnostico: nao usa o programa sem mosaico */
static uint8_t *g_strip[2];      /* LUT da partida e da busca (4 MB cada): a troca de modo so reenvia */
static uint8_t *g_pool[2];       /* pk_look_reserve: g_strip aponta para ca */
#define STRIP_SIZE (4096u * 256u * 4u)
static PkTexture g_tex[2];

/* Com o conjunto de trofeus do sistema, a memoria das janelas (0x8C6000) fica fora do vitaGL (pk_trophy_np_check) e so e usada na abertura:
 * depois dela as duas tabelas ficam ali, e nao no heap. Mapeada no GXM como o vitaGL faz com o heap (vgl_mem_init). Sem trofeus o bloco
 * ja e do vitaGL e NAO se pode nem pedir: no Vita real o aparelho inteiro travava aqui (issue 1 do GitHub, v1.1.0 sem o NoTrpDrm). Vale o heap */
static int g_dialog_free;
void pk_look_dialog_free(int on) { g_dialog_free = on; }

static void pool_from_dialog(void)
{
    void *p = NULL;
    SceUID uid = sceKernelAllocMemBlock("pk_look", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_CDIALOG_RW, 2 * STRIP_SIZE, NULL);
    int r = uid < 0 ? uid : sceKernelGetMemBlockBase(uid, &p);
    if (r >= 0) r = sceGxmMapMemory(p, 2 * STRIP_SIZE, SCE_GXM_MEMORY_ATTRIB_RW);
    if (r < 0) {
        if (uid >= 0) sceKernelFreeMemBlock(uid);
        pk_logf("[LOOK] tabelas de cor no heap (memoria das janelas: 0x%08X)", (unsigned)r);
        return;
    }
    g_pool[0] = p;
    g_pool[1] = g_pool[0] + STRIP_SIZE;
    pk_logf("[LOOK] tabelas de cor na memoria das janelas do sistema (8 MB)");
}

void pk_look_reserve(void)
{
    static int s_tried;
    if (!s_tried) {
        s_tried = 1;
        if (g_dialog_free) pool_from_dialog();
        else pk_logf("[LOOK] tabelas de cor no heap (a memoria das janelas e do vitaGL)");
    }
    for (int i = 0; i < 2; i++) if (!g_pool[i]) g_pool[i] = malloc(STRIP_SIZE);
    if (!g_pool[0] || !g_pool[1]) pk_logf("[LOOK] sem memoria para reservar as tabelas de cor");
}

int pk_look_level(void) { return g_level; }

void pk_look_free(void)
{
    for (int i = 0; i < SLOTS; i++) if (g_prog[i]) glDeleteProgram(g_prog[i]);
    for (int i = 0; i < 2; i++) g_strip[i] = NULL;
    if (g_lut) glDeleteTextures(1, &g_lut);
    if (g_grain) glDeleteTextures(1, &g_grain);
    for (int i = 0; i < 2; i++) if (g_tex[i].gl_id) pk_texture_free(&g_tex[i]);
    memset(g_tex, 0, sizeof(g_tex));
    memset(g_prog, 0, sizeof(g_prog));
    g_lut = g_grain = 0;
    g_level = 0;
}

static GLuint upload(const uint8_t *px, int w, int h, GLint wrap)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return t;
}

static void set_lut(int level, int mode)
{
    if (g_lut) glDeleteTextures(1, &g_lut);
    g_lut = upload(g_strip[level != 4 && mode != 1], 4096, 256, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static uint8_t *data(PkIoStore *ios, int id, int *w, int *h, uint8_t *dst)
{
    static int warned;
    uint8_t *d = pk_texlz_look(id, w, h, dst, STRIP_SIZE);
    if (d) return d;
    d = pk_lookdata_load(PK_DATA_DIR "/conv/look.bin", id, w, h);
    if (d) return d;
    if (!warned) pk_logf("[LOOK] sem conv/look.bin (ou de outra versao): tabelas montadas aqui, mais lento");
    warned = 1;
    return pk_lookdata_make(ios, id, w, h);
}

static int load_aux(PkIoStore *ios, int id, GLint wrap)   /* g_grain = grao (L2), Screen (L3) ou Blobs (L4) */
{
    int w, h;
    uint8_t *d = data(ios, id, &w, &h, NULL);
    if (d) g_grain = upload(d, w, h, wrap);
    free(d);
    return g_grain != 0;
}

static int load_tex(PkIoStore *ios, int slot, const char *name)
{
    char p[200];
    snprintf(p, sizeof(p), TEXDIR "%s.uasset", name);
    if (pk_texture_load(ios, p, 1024, &g_tex[slot]) != 0 || !g_tex[slot].gl_id) return 0;
    glBindTexture(GL_TEXTURE_2D, g_tex[slot].gl_id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return 1;
}

/* slot: 0 passe final da partida, 1 e 2 partes suaves, 3 passe final da busca, 4 o da partida sem mosaico (so L4) */
static int compile(int level, int slot)
{
    int n2 = slot >= 3 ? 0 : slot, mode = slot == 4 ? 2 : slot != 3;
    if (slot == 4 && level != 4) return 1;
    const char *fs[2] = { n2 == 0 ? k_main : n2 == 1 ? k_head : "", k_fs[level - 2][n2] };
    if (!fs[1]) return 1;
    size_t n = strlen(fs[0]) + strlen(fs[1]) + 16;
    char *src = malloc(n);
    if (!src) return 0;
    snprintf(src, n, "#define M %d\n%s%s", mode, fs[0], fs[1]);
    GLuint s[2] = { glCreateShader(GL_CG_VERTEX_SHADER_EXT), glCreateShader(GL_CG_FRAGMENT_SHADER_EXT) };
    const char *code[2] = { k_vs, src };
    GLint ok = 1;
    for (int i = 0; i < 2 && ok; i++) {
        pk_shader_compile(s[i], i == 0, code[i]);
        glGetShaderiv(s[i], GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512] = "";
            glGetShaderInfoLog(s[i], sizeof(log), NULL, log);
            pk_logf("[LOOK] shader do nivel %d nao compilou: %s", level, log);
        } else if (i) {
            char nm[24];
            snprintf(nm, sizeof(nm), "look%d.%d%s", level, n2, slot == 3 ? "b" : slot == 4 ? "c" : "");
            pk_shlab_note(s[i], nm);
        }
    }
    free(src);
    if (!ok) return 0;
    g_prog[slot] = glCreateProgram();
    glAttachShader(g_prog[slot], s[0]);
    glAttachShader(g_prog[slot], s[1]);
    glBindAttribLocation(g_prog[slot], 0, "aPos");
    glLinkProgram(g_prog[slot]);
    static const char *const nu[6] = { "uA", "uB", "uC", "uD", "uE", "uS" }, *const nt[6] = { "uTex", "uT1", "uT2", "uT3", "uT4", "uT5" };
    for (int i = 0; i < 6; i++) g_u[slot][i] = glGetUniformLocation(g_prog[slot], nu[i]);
    glUseProgram(g_prog[slot]);
    for (int i = 0; i < 6; i++) {
        GLint l = glGetUniformLocation(g_prog[slot], nt[i]);
        if (l >= 0) glUniform1i(l, i);
    }
    glUseProgram(0);
    return 1;
}

int pk_look_load(PkIoStore *ios, int level, int mode)
{
    if (level < 2 || level > 4 || !ios) return 0;
    if (level == g_bad && sceKernelGetProcessTimeWide() - g_bad_t < LOOK_RETRY) return 0;
    pk_look_reserve();
    if (level == g_level && mode == g_mode) return 1;
    glActiveTexture(GL_TEXTURE0);
    uint64_t t0 = sceKernelGetProcessTimeWide();
    int ok = 1;
    uint64_t tc = 0, td = 0;   /* tempo so dos shaders e so das LUTs */
    if (level == g_level) {   /* partida <-> busca: outro passe final (ja compilado) e outra LUT (no L4 e a mesma) */
        if (level != 4) set_lut(level, mode);
    } else {
        pk_look_free();
        for (int i = 0; i < SLOTS && ok; i++) ok = compile(level, i);
        tc = sceKernelGetProcessTimeWide() - t0;
        for (int i = 0; i < (level == 4 ? 1 : 2) && ok; i++) {
            int w, h;
            uint8_t *d = g_pool[i] ? data(ios, (level - 2) * 2 + i, &w, &h, g_pool[i]) : NULL;
            ok = d && w == 4096 && h == 256;
            if (ok && d != g_pool[i]) memcpy(g_pool[i], d, STRIP_SIZE);
            if (d != g_pool[i]) free(d);
            if (ok) g_strip[i] = g_pool[i];
        }
        td = sceKernelGetProcessTimeWide() - t0 - tc;
        if (ok) set_lut(level, mode);
        ok = ok && load_tex(ios, 0, "Smoke_L2");
        if (level == 2) ok = ok && load_aux(ios, PK_LD_GRAIN, GL_REPEAT);
        if (level == 3) ok = ok && load_tex(ios, 1, "Smoke_L3") && load_aux(ios, PK_LD_SCREEN, GL_CLAMP_TO_EDGE);
        if (level == 4) ok = ok && load_aux(ios, PK_LD_BLOBS, GL_CLAMP_TO_EDGE);
    }
    if (!ok) {
        pk_logf("[LOOK] nivel %d: texturas ou shader faltando (ou sem memoria), efeito desligado; nova tentativa em 5 s", level);
        pk_look_free();
        g_bad = level;
        g_bad_t = sceKernelGetProcessTimeWide();
        return 0;
    }
    g_level = level;
    g_mode = mode;
    g_bad = 0;
    pk_logf("[LOOK] nivel %d pronto (%s) em %u ms (shaders %u, LUTs %u)", level, mode == 1 ? "partida" : "busca",
            (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000), (unsigned)(tc / 1000), (unsigned)(td / 1000));
    int hit, miss;
    pk_shcache_stats(&hit, &miss);
    pk_logf("[SHCACHE] %d lidos do cache, %d compilados", hit, miss);
    return 1;
}

/* L4 na partida com o mosaico desligado: a parte 1 (so ele) nao e lida */
int pk_look_has(const PkPostParams *p, int n)
{
    return g_prog[n] && !(g_level == 2 && n == 2 && p->look_mode != 1) && !(g_level == 4 && p->look_mode == 1 && !p->mosaic);
}

/* aux = partes 1 e 2 e, no L4, a cena em 96x54 */
void pk_look_draw(const PkPostParams *p, int n, unsigned src, unsigned scene, const unsigned aux[3])
{
    static const float tri[6] = { -1, -1, 3, -1, -1, 3 };
    int l4 = g_level == 4;   /* g_grain = grao (L2), Screen (L3) ou Blobs (L4) */
    GLuint t[6] = { src, scene, g_lut, n ? g_tex[0].gl_id : aux[0], n ? g_tex[1].gl_id : l4 ? g_grain : aux[1], !n && l4 ? aux[2] : g_grain };
    for (int i = 5; i >= 0; i--) {
        if (!t[i]) continue;
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, t[i]);
    }
    float f0 = fmodf(p->time * 0.5f, 1.0f), f1 = fmodf(p->time * 0.5f + 0.5f, 1.0f), w = 1.0f - fabsf(2.0f * f0 - 1.0f);
    float a[4] = { p->look_a, p->time, p->focal, p->look_mode == 1 ? 1.0f : 0.0f };
    float b[4] = { p->cam[0], p->cam[1], p->cam[2], p->mosaic ? 1.0f : 0.0f };
    float s[4] = { f0, f1, w, 1.0f / sqrtf(w * w + (1.0f - w) * (1.0f - w)) };
    float c[3][4] = { { p->fwd[0], p->fwd[1], p->fwd[2], 0 }, { p->right[0], p->right[1], p->right[2], 0 }, { p->up[0], p->up[1], p->up[2], 0 } };
    int pg = n == 0 && p->look_mode != 1 ? 3 : n == 0 && g_level == 4 && !p->mosaic && !pk_look_all ? 4 : n;
    glUseProgram(g_prog[pg]);
    if (g_u[pg][0] >= 0) glUniform4fv(g_u[pg][0], 1, a);
    if (g_u[pg][1] >= 0) glUniform4fv(g_u[pg][1], 1, b);
    for (int i = 0; i < 3; i++) if (g_u[pg][2 + i] >= 0) glUniform4fv(g_u[pg][2 + i], 1, c[i]);
    if (g_u[pg][5] >= 0) glUniform4fv(g_u[pg][5], 1, s);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

int pk_look_focus_glow(const PkWorldQuad *g, PkWorldQuad *o, float strength)
{
    static const float dir[8][2] = { { 1, 0 }, { 0.7071f, 0.7071f }, { 0, 1 }, { -0.7071f, 0.7071f }, { -1, 0 }, { -0.7071f, -0.7071f },
                                     { 0, -1 }, { 0.7071f, -0.7071f } };
    for (int i = 0; i < 8; i++) {
        o[i] = *g;
        o[i].translucent = 1;
        o[i].stencil = 0;
        for (int v = 0; v < 6; v++) {
            o[i].xyz[v][0] += 3.0f * dir[i][0];
            o[i].xyz[v][1] -= 0.3f;   /* atras do copo: por dentro o proprio copo tampa */
            o[i].xyz[v][2] += 3.0f * dir[i][1];
        }
        /* cor x textura satura em 1: sai quase chapado; 1 - (1 - a)^5 na borda do copo = 0,6 x smoothstep(0,3, 0,8, 5/8) */
        o[i].color[0] = 1.6f;
        o[i].color[1] = 0.0f;
        o[i].color[2] = 0.5f;
        o[i].color[3] = 0.1f * strength;
    }
    return 8;
}
