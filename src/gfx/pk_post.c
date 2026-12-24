#include "pk_post.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitaGL.h>

#include "pk_bench.h"
#include "pk_shcache.h"
#include "pk_log.h"
#include "pk_shlab.h"

/* Cena em textura RGBA8 -> metade (linear) -> desfoque -> composicao na tela.
 * Alfa da cena (escrito pelos shaders do pk_world): 0..127 = saturate(1 - foco/z) * 127; +128 = superficie emissiva.
 * Na UE o bloom e a vinheta entram em linear, antes da curva de tom. So o Event000 faz isso de verdade (P_COMP_EV inverte a
 * curva por canal). APROXIMACAO nos outros: a composicao trabalha na cor de tela, sem inverter a curva T (desvio medido
 * contra T(c + b) e T(c w), c de 0 a 5,2): bloom y + T(b) - y T(b), medio 1,7/255, maximo 19; vinheta y q / (1 - y (1 - q)) com
 * q = w^1,2, medio 0,7/255, maximo 15. */
#define SW 960   /* tela */
#define SH 544
static int g_low;   /* cena 3D e efeitos em 720x408, ampliados no ultimo passe */
#define RW k_size[T_SCENE][0]
#define RH k_size[T_SCENE][1]
#define LMAX "5.2"   /* linear guardado como sqrt(c / LMAX); 5,2 = inversa de 0,985 */

enum { T_SCENE = 0, T_OUT, T_OUT2, T_HALF, T_DOF, T_BL0, T_BL1, T_BS0, T_BS1, T_BW0, T_BW1, T_GLOW, T_WAVE, T_LK0, T_LK1, T_MOS, T_COUNT };
static short k_size[T_COUNT][2] = { { SW, SH }, { SW, SH }, { SW, SH }, { 480, 272 }, { 480, 272 }, { 240, 136 }, { 240, 136 },
                                          { 64, 32 }, { 64, 32 }, { 64, 32 }, { 64, 32 }, { 240, 136 }, { 240, 136 },
                                          { 240, 136 }, { 240, 136 }, { 96, 54 } };
enum { P_HALF = 0, P_DOF, P_MASK, P_FINE, P_SHRINK, P_GAUSS, P_COMP, P_DRUNK, P_RADIAL, P_NEGA, P_COMP_EV, P_COPY, P_GLOW, P_WAVE, P_COMPW, P_DOF12, P_SKILL, P_STATIC, P_COUNT };
static GLuint g_tex[T_COUNT], g_fbo[T_COUNT], g_depth, g_prog[P_COUNT];
static GLint  g_u[P_COUNT][3];   /* uA, uB, uC */
static int    g_look_key, g_look_odd;
static int    g_state;           /* 0 nao criado, 1 ok, -1 desligado */

static const char *k_vs =
    "void main(float2 aPos, float4 out gl_Position : POSITION, float2 out vUV : TEXCOORD0) {\n"
    "  gl_Position = float4(aPos, 0.0, 1.0); vUV = aPos * 0.5 + 0.5; }\n";
/* inversa de y = c (74,868569 c + 2,683206) / (c (73,18917 c + 15,67437) + 1) (tools/tonemap_fit2.py) */
#define INV /* em float: com half a raiz perde os escuros (fundo azulado) */ \
    "half3 inv(float3 y) { y = min(y, 0.985); float3 A = 74.868569 - 73.18917 * y, B = 15.67437 * y - 2.683206;\n" \
    "  return (sqrt(B * B + 4.0 * A * y) + B) / (2.0 * A); }\n"
#define TONE "half3 tone(half3 c) { return saturate(c * (c * 74.868569 + 2.683206) / (c * (c * 73.18917 + 15.67437) + 1.0)); }\n"
/* s = cena, h = desfocada (alfa = fator x 2), g = brilho e vinheta. Na borda dos emissivos o alfa filtrado mistura o bit de
 * marca e o fator sairia baixo: vale o da textura desfocada */
/* core.a = codigo da mascara (Fam, copos) para o pk_look.c. Sem saturate: a conta ja fica em 0..1 e ele custava 3 instrucoes */
#define CORE "half4 core(half4 s, half4 h, half4 g, half K) { half e = step((half)0.5, s.a), k = max(s.a - e * 0.50196, e * h.a * 0.498);\n" \
    "  half3 c = lerp(s.rgb, h.rgb, saturate(k * K - 0.5)); c += g.rgb - c * g.rgb; c = c * g.a / (1.0 - c * (1.0 - g.a)); return half4(c, k); }\n"
static const char *k_fs[P_COUNT] = {
    /* metade da resolucao: media dos 4 texels, guardada como raiz do linear; alfa = fator do circulo de confusao */
    [P_HALF] = INV
    "half4 main(float2 u0 : TEXCOORD0, float2 u1 : TEXCOORD1, float2 u2 : TEXCOORD2, float2 u3 : TEXCOORD3, uniform sampler2D uTex : TEXUNIT0) : COLOR {\n"
    "  half4 a = tex2D(uTex, u0), b = tex2D(uTex, u1), c = tex2D(uTex, u2), d = tex2D(uTex, u3);\n"
    "  half4 k = half4(a.a, b.a, c.a, d.a); k -= step(half4(0.5), k) * 0.50196; k *= step(half4(0.0216), k);\n"
    "  half3 l = inv((a.rgb + b.rgb + c.rgb + d.rgb) * 0.25);\n"
    "  return half4(sqrt(l * 0.1923077), dot(k, half4(0.50196))); }\n",
    [P_DOF] = NULL,   /* montado em dof_source */
    /* fonte do bloom: cobertura das superficies emissivas em 1/4 (8 dos 16 texels) */
    [P_MASK] =
    "float4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform float4 uA) : COLOR {\n"
    "  float2 a = uA.xy, b = uA.xy * 3.0; float4 m, n;\n"
    "  m.x = tex2D(uTex, vUV + float2(-b.x, -a.y)).a; m.y = tex2D(uTex, vUV + float2(-a.x, b.y)).a;\n"
    "  m.z = tex2D(uTex, vUV + float2(a.x, -b.y)).a; m.w = tex2D(uTex, vUV + float2(b.x, a.y)).a;\n"
    "  n.x = tex2D(uTex, vUV + float2(-a.x, -a.y)).a; n.y = tex2D(uTex, vUV + float2(a.x, a.y)).a;\n"
    "  n.z = tex2D(uTex, vUV + float2(b.x, -b.y)).a; n.w = tex2D(uTex, vUV + float2(-b.x, b.y)).a;\n"
    "  float c = dot(step(0.5, m) + step(0.5, n), 0.125); return float4(c, c, c, 1.0); }\n",
    /* gaussianas 1-3 da UE (0,3/1/2 % x 4, tints 0,3465/0,138/0,1176) somadas numa grade 3x3 de passo 1,5 px */
    [P_FINE] =
    "float4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform float4 uA) : COLOR {\n"
    "  float2 d = uA.xy; float c = tex2D(uTex, vUV).r * 0.68819;\n"
    "  c += (tex2D(uTex, vUV + float2(d.x, 0)).r + tex2D(uTex, vUV - float2(d.x, 0)).r +\n"
    "        tex2D(uTex, vUV + float2(0, d.y)).r + tex2D(uTex, vUV - float2(0, d.y)).r) * 0.04955;\n"
    "  c += (tex2D(uTex, vUV + d).r + tex2D(uTex, vUV - d).r + tex2D(uTex, vUV + float2(d.x, -d.y)).r +\n"
    "        tex2D(uTex, vUV + float2(-d.x, d.y)).r) * 0.02840;\n"
    "  return float4(c, c, c, 1.0); }\n",
    [P_SHRINK] =
    "float4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform float4 uA) : COLOR {\n"
    "  float c = 0.0;\n"
    "  for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++)\n"
    "    c += tex2D(uTex, vUV + (float2(x, y) * 2.0 - 1.0) * uA.xy).r;\n"
    "  c *= 0.25; return float4(c, c, c, 1.0); }\n",
    /* gaussiana separavel: uA.xy = passo, 9 amostras ate 2 sigma */
    [P_GAUSS] =
    "float4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform float4 uA) : COLOR {\n"
    "  float c = 0.0, t = 0.0;\n"
    "  for (int i = -4; i <= 4; i++) { float w = exp(-0.125 * float(i * i)); c += tex2D(uTex, vUV + uA.xy * float(i)).r * w; t += w; }\n"
    "  c /= t; return float4(c, c, c, 1.0); }\n",
    /* bloom ja na cor de tela + vinheta no alfa, em 240x136. uTex/uT1/uT2 = T_BL1, T_BW0, T_BW1; uA.xy = escala da vinheta;
     * uB.rgb = emissivo * 0,2/6. Tints das finas 0,6021; 4a 0,066; 5a + 6a 0,127. ComputeVignetteMask: (1 / (1 + |p|^2))^2,
     * cantos em |p|^2 = 2 I^2 */
    [P_GLOW] = TONE
    "half4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform sampler2D uT1 : TEXUNIT1,\n"
    "  uniform sampler2D uT2 : TEXUNIT2, uniform float4 uA, uniform half4 uB) : COLOR {\n"
    "  half3 b = uB.rgb * (tex2D(uTex, vUV).r * 0.6021 + tex2D(uT1, vUV).r * 0.066 + tex2D(uT2, vUV).r * 0.127);\n"
    "  float2 p = (vUV * 2.0 - 1.0) * uA.xy; float w = 1.0 / (1.0 + dot(p, p)); return half4(tone(b), pow(w, 2.4)); }\n",
    /* uT1 = T_DOF, uT2 = T_GLOW, uB.w = circulo maximo em px */
    [P_COMP] = CORE
    "half4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform sampler2D uT1 : TEXUNIT1,\n"
    "  uniform sampler2D uT2 : TEXUNIT2, uniform half4 uB) : COLOR {\n"
    "  return core(tex2D(uTex, vUV), tex2D(uT1, vUV), tex2D(uT2, vUV), uB.w); }\n",
    /* P_COMP + P_DRUNK num passe so; uT3 = T_WAVE */
    [P_COMPW] = CORE
    "half4 main(float2 vUV : TEXCOORD0, float2 vW : TEXCOORD1, uniform sampler2D uTex : TEXUNIT0, uniform sampler2D uT1 : TEXUNIT1,\n"
    "  uniform sampler2D uT2 : TEXUNIT2, uniform sampler2D uT3 : TEXUNIT3, uniform float4 uA, uniform half4 uB) : COLOR {\n"
    "  half4 w = tex2D(uT3, vUV); float2 v = vW + w.rg * uA.x;\n"   /* vW = vUV - 0,50196 uA.x */
    "  half4 c = core(tex2D(uTex, v), tex2D(uT1, v), tex2D(uT2, vUV), uB.w);\n"
    "  return half4(saturate(c.rgb * (w.b * 1.5)), c.a); }\n",
    /* Event000: contraste 1,1 em torno de 0,18; ganho 0,75 nas sombras (ShadowsMax 0,09) */
    [P_COMP_EV] = INV TONE
    "half4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform sampler2D uT1 : TEXUNIT1,\n"
    "  uniform sampler2D uT2 : TEXUNIT2, uniform sampler2D uT3 : TEXUNIT3, uniform sampler2D uT4 : TEXUNIT4,\n"
    "  uniform float4 uA, uniform half4 uB) : COLOR {\n"
    "  half4 s = tex2D(uTex, vUV);\n"
    "  half k = s.a - step(0.5, s.a) * 0.50196; k *= step(0.0216, k);\n"
    "  half3 c = inv(lerp(s.rgb, tex2D(uT1, vUV).rgb, (half)saturate(k * (half)uA.z - 0.5)));\n"
    "  c += uB.rgb * (tex2D(uT2, vUV).r * 0.6021 + tex2D(uT3, vUV).r * 0.066 + tex2D(uT4, vUV).r * 0.127);\n"
    "  half2 p = (vUV * 2.0 - 1.0) * uA.xy; half v = 1.0 / (1.0 + dot(p, p)); c *= v * v;\n"
    "  half l = dot(c, half3(0.272229, 0.674082, 0.053690));\n"
    "  c = (half3)pow(max((float3)c, 0.00001) / 0.18, 1.1) * (half)(0.18 * lerp(0.75, 1.0, smoothstep(0.0, 0.09, l)));\n"
    "  return half4(tone(c), 1.0); }\n",
    /* M_PostProcess_Drunk (v da UE para baixo: 1 - v). uA = onda uv, WaveIntensity, FullScreenAmount, BrightScale;
     * uB.x = VignetteColor.a (rgb = 0 em todas as instancias); uTex = T_WaterNormal (128x128), uT1 = mascara (cinza); escuridao (Dark Enable):
     * uB.y = 1 + DarkAdd + pulso (2 = desligada), uB.z = ruido medio, uT2 = mascara dela.
     * Tudo isso varia devagar: P_WAVE calcula em 240x136 (rg = deslocamento / WaveIntensity, b = ganho / 1,5) e quem compoe so le.
     * APROXIMACAO: a mascara escala o deslocamento da onda (o original mistura a imagem deslocada com a parada) */
    [P_WAVE] =
    "half4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform sampler2D uT1 : TEXUNIT1,\n"
    "  uniform sampler2D uT2 : TEXUNIT2, uniform float4 uA, uniform half4 uB) : COLOR {\n"
    "  float2 u = float2(vUV.x, 1.0 - vUV.y); half2 n = tex2D(uTex, u + uA.x).rg * 2.0 - 1.0; half m = tex2D(uT1, u).r;\n"
    "  half2 d = half2(n.x, -n.y) * lerp(m, (half)1.0, (half)uA.z);\n"
    "  half g = saturate(uB.y - tex2D(uT2, u).a) * (half)uA.w * uB.z * (1.0 - m * uB.x);\n"
    "  return half4(d * 0.5 + 0.50196, g * 0.666667, 1.0); }\n",
    [P_DRUNK] =   /* so depois do P_COMP_EV; uA.x = 2 WaveIntensity */
    "half4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform sampler2D uT1 : TEXUNIT1, uniform float4 uA) : COLOR {\n"
    "  half4 w = tex2D(uT1, vUV); return half4(saturate(tex2D(uTex, vUV + (w.rg - 0.50196) * uA.x).rgb * (w.b * 1.5)), 1.0); }\n",
    /* M_PP_RadialBlur: uA.xy = centro, uA.z = forca x 0,25 / 15 */
    [P_RADIAL] =
    "float4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform float4 uA) : COLOR {\n"
    "  float3 c = 0.0; float2 d = (vUV - uA.xy) * uA.z;\n"
    "  for (int i = 0; i < 16; i++) c += tex2D(uTex, vUV - d * float(i)).rgb;\n"
    "  return float4(c * 0.0625, tex2D(uTex, vUV).a); }\n",
    /* M_PP_NegaPulse: uA = nega, zoom, cor; DarkColor, LightColor e Contrast do DA_NegaPulse */
    [P_NEGA] =
    "float4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform float4 uA) : COLOR {\n"
    "  float2 d = (vUV - 0.5) / (1.0 + max(uA.y, 0.0)), s = d * (4.0 * uA.z); float3 c;\n"
    "  c.r = tex2D(uTex, saturate(0.5 + d + s)).r; c.g = tex2D(uTex, 0.5 + d).g; c.b = tex2D(uTex, saturate(0.5 + d - s)).b;\n"
    "  float t = pow(max(1.0 - dot(c, float3(0.299, 0.587, 0.114)), 0.00001), 0.677);\n"
    "  float3 n = lerp(float3(0.85, 0.02, 0.22), float3(0.67568, 0.62089, 0.64144), t);\n"
    "  return float4(lerp(c, n, saturate(uA.x)), 1.0); }\n",
    /* PP_RunSkill: uv' = 0,5 + 0,5 p (1 + k |p|2), borda repetida */
    [P_SKILL] =
    "half4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform float4 uA) : COLOR {\n"
    "  float2 p = vUV - 0.5; return tex2D(uTex, 0.5 + p * (1.0 + uA.x * dot(p, p))); }\n",
    /* cena fixa guardada (pk_post_static_*): cor e profundidade exatas, copiadas para a cena do quadro */
    [P_STATIC] =
    "void main(float2 vUV : TEXCOORD0, float2 vD : TEXCOORD1, uniform sampler2D uTex : TEXUNIT0, uniform sampler2D uT1 : TEXUNIT1,\n"
    "  half4 out oC : COLOR, float out oZ : DEPTH) { oC = tex2D(uTex, vUV); oZ = tex2D(uT1, vD).r; }\n",
    [P_COPY] =
    "half4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0) : COLOR { return tex2D(uTex, vUV); }\n",
};

/* M_PP_ChobiDofBlur (shader compilado): espiral de Vogel (2,399963 rad), r = sqrt((i+0,5)/n), peso
 * (1 - 0,6 r^2) * saturate(coc_amostra - r coc + 1). uA.xy = raio maximo em uv, uA.z em px (de 960). Posicoes ja calculadas
 * no texto; quem tem raio < 0,5 px sai antes (a composicao nao usa). APROXIMACAO: 8 amostras, 12 com circulo > 9,5 px (original
 * 12/16/32).
 * Sai com a curva de tom aplicada. */
static char *dof_source(int DOF_N)   /* pesos de 4 em 4 amostras num vetor so: 149 -> 113 instrucoes com 8, 205 -> 151 com 12 */
{
    static char b[4096];
    int n = snprintf(b, sizeof(b), TONE
        "half4 main(float2 vUV : TEXCOORD0, uniform sampler2D uTex : TEXUNIT0, uniform float4 uA) : COLOR {\n"
        "  half4 o = tex2D(uTex, vUV); if (o.a * uA.z < 0.5) return half4(tone(o.rgb * o.rgb * 5.2), o.a);\n"
        "  float2 R = uA.xy * o.a; half K = uA.z, Q = uA.z * o.a; half3 sum = o.rgb * o.rgb; half wt = 1.0; half4 a, b, c, d, w;\n");
    for (int g = 0; g < DOF_N && n < (int)sizeof(b); g += 4) {
        float r[4], k[4];
        for (int j = 0; j < 4; j++) {
            float q = ((float)(g + j) + 0.5f) / (float)DOF_N, t = (float)(g + j) * 2.399963f;
            r[j] = sqrtf(q);
            k[j] = 1.0f - 0.6f * q;
            n += snprintf(b + n, sizeof(b) - (size_t)n, "  %c = tex2D(uTex, vUV + R * float2(%.5f, %.5f));\n", 'a' + j, (double)(cosf(t) * r[j]),
                          (double)(sinf(t) * r[j]));
        }
        n += snprintf(b + n, sizeof(b) - (size_t)n,
                      "  w = saturate(half4(a.a, b.a, c.a, d.a) * K + (1.0 - Q * half4(%.5f, %.5f, %.5f, %.5f))) * half4(%.5f, %.5f, %.5f, %.5f);\n"
                      "  sum += a.rgb * a.rgb * w.x + b.rgb * b.rgb * w.y + c.rgb * c.rgb * w.z + d.rgb * d.rgb * w.w; wt += dot(w, half4(1.0));\n",
                      (double)r[0], (double)r[1], (double)r[2], (double)r[3], (double)k[0], (double)k[1], (double)k[2], (double)k[3]);
    }
    snprintf(b + n, sizeof(b) - (size_t)n, "  return half4(tone(sum * (5.2 / wt)), o.a); }\n");
    return b;
}
static const char *k_vs4 =
    "void main(float2 aPos, uniform float4 uA, float4 out gl_Position : POSITION, float2 out u0 : TEXCOORD0,\n"
    "  float2 out u1 : TEXCOORD1, float2 out u2 : TEXCOORD2, float2 out u3 : TEXCOORD3) {\n"
    "  gl_Position = float4(aPos, 0.0, 1.0); float2 u = aPos * 0.5 + 0.5;\n"
    "  u0 = u - uA.xy; u1 = u + uA.xy; u2 = u + uA.xy * float2(1, -1); u3 = u + uA.xy * float2(-1, 1); }\n";

static const char *k_vs_wave =
    "void main(float2 aPos, uniform float4 uA, float4 out gl_Position : POSITION, float2 out vUV : TEXCOORD0, float2 out vW : TEXCOORD1) {\n"
    "  gl_Position = float4(aPos, 0.0, 1.0); vUV = aPos * 0.5 + 0.5; vW = vUV - 0.50196 * uA.x; }\n";

/* vD: a superficie de profundidade tem a largura arredondada para 32 */
static const char *k_vs_static =
    "void main(float2 aPos, uniform float4 uA, float4 out gl_Position : POSITION, float2 out vUV : TEXCOORD0, float2 out vD : TEXCOORD1) {\n"
    "  gl_Position = float4(aPos, 0.0, 1.0); vUV = aPos * 0.5 + 0.5; vD = float2(vUV.x * uA.x, vUV.y); }\n";

static GLuint shader(GLenum type, const char *src, int id)
{
    GLuint s = glCreateShader(type);
    pk_shader_compile(s, type == GL_CG_VERTEX_SHADER_EXT, src);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = "";
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        pk_logf("[POST] shader %d nao compilou: %s", id, log);
        g_state = -1;
    } else {
        char nm[24];
        snprintf(nm, sizeof(nm), "post%c%d", type == GL_CG_VERTEX_SHADER_EXT ? 'v' : 'f', id);
        pk_shlab_note(s, nm);
    }
    return s;
}

static void make_targets(void);

static int init(void)
{
    if (g_state) return g_state > 0;
    g_state = 1;
    FILE *f = fopen("ux0:data/pukey/post_off", "rb");
    if (f) { fclose(f); g_state = -1; pk_logf("[POST] desligado (post_off)"); return 0; }
    for (int i = 0; i < P_COUNT && g_state > 0; i++) {
        g_prog[i] = glCreateProgram();
        glAttachShader(g_prog[i], shader(GL_CG_VERTEX_SHADER_EXT, i == P_HALF ? k_vs4 : i == P_STATIC ? k_vs_static : i == P_COMPW ? k_vs_wave : k_vs, i));
        glAttachShader(g_prog[i], shader(GL_CG_FRAGMENT_SHADER_EXT, i == P_DOF ? dof_source(8) : i == P_DOF12 ? dof_source(12) : k_fs[i], i));
        glBindAttribLocation(g_prog[i], 0, "aPos");
        glLinkProgram(g_prog[i]);
        g_u[i][0] = glGetUniformLocation(g_prog[i], "uA");
        g_u[i][1] = glGetUniformLocation(g_prog[i], "uB");
        glUseProgram(g_prog[i]);
        static const char *const names[5] = { "uTex", "uT1", "uT2", "uT3", "uT4" };
        for (int k = 0; k < 5; k++) {
            GLint l = glGetUniformLocation(g_prog[i], names[k]);
            if (l >= 0) glUniform1i(l, k);
        }
    }
    glUseProgram(0);
    if (g_state < 0) return 0;
    make_targets();
    pk_logf(g_state > 0 ? "[POST] pronto" : "[POST] desligado");
    return g_state > 0;
}

static GLuint g_scr_fbo;            /* destino do ultimo passe (0 = tela), ver pk_uiw_frame_begin */
static int    g_scr_w = SW, g_scr_h = SH;

static void make_targets(void)
{
    glGenTextures(T_COUNT, g_tex);
    glGenFramebuffers(T_COUNT, g_fbo);
    for (int i = 0; i < T_COUNT; i++) {
        glBindTexture(GL_TEXTURE_2D, g_tex[i]);
        GLint fl = i == T_SCENE || i == T_MOS ? GL_NEAREST : GL_LINEAR;   /* o alfa da cena tem um bit de marca: nunca filtrar */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fl);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fl);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, k_size[i][0], k_size[i][1], 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_tex[i], 0);
        if (i == T_SCENE) {
            glGenRenderbuffers(1, &g_depth);
            glBindRenderbuffer(GL_RENDERBUFFER, g_depth);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, RW, RH);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_depth);
        }
        GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (st != GL_FRAMEBUFFER_COMPLETE) { pk_logf("[POST] framebuffer %d: 0x%x", i, (unsigned)st); g_state = -1; }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void static_free(void);
void pk_post_set_low(int low)
{
    low = low != 0;
    if (low == g_low) return;
    g_low = low;
    if (g_state > 0) {
        glFinish();
        static_free();
        glDeleteFramebuffers(T_COUNT, g_fbo);
        glDeleteRenderbuffers(1, &g_depth);
        glDeleteTextures(T_COUNT, g_tex);
    }
    for (int i = T_SCENE; i <= T_DOF; i++) {
        int d = i <= T_OUT2 ? 1 : 2;
        k_size[i][0] = (short)((low ? 720 : SW) / d);
        k_size[i][1] = (short)((low ? 408 : SH) / d);
    }
    g_look_key = 0;
    if (g_state > 0) make_targets();
    pk_logf("[POST] cena 3D em %dx%d", RW, RH);
}

void pk_post_disable(void) { g_state = -1; }

void pk_post_set_screen(unsigned fbo, int w, int h)
{
    g_scr_fbo = fbo;
    g_scr_w = w > 0 ? w : SW;
    g_scr_h = h > 0 ? h : SH;
}

int pk_post_on(void) { return g_state >= 0; }

void pk_post_skipped(void) { g_look_key = 0; }

int pk_post_begin(void)
{
    if (!init()) return 0;
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[T_SCENE]);
    glViewport(0, 0, RW, RH);
    glClearColor(0.05f, 0.03f, 0.06f, 0.498f);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    return 1;
}

/* ---- cena fixa guardada ----
 * Com a camera e as malhas paradas so o que se mexe (Fam em video, copos, liquido, translucidos) precisa ser desenhado de novo:
 * as malhas opacas ficam numa textura de cor mais a propria superficie de profundidade dela (DF32M, sem conversao). Quem decide
 * se vale e o pk_world.c; aqui so os alvos. */
static GLuint g_st_tex, g_st_fbo, g_st_z;
static int    g_st_gen;   /* muda quando os alvos sao refeitos (o conteudo se perdeu) */

static void static_free(void)
{
    g_st_gen++;
    if (!g_st_tex) return;
    glDeleteFramebuffers(1, &g_st_fbo);
    glDeleteTextures(1, &g_st_tex);
    g_st_tex = g_st_fbo = 0;   /* g_st_z fica: a memoria dela e da superficie de profundidade, nunca apagar */
}

int pk_post_static_gen(void) { return g_st_gen; }
void pk_post_size(int *w, int *h) { *w = RW; *h = RH; }

int pk_post_static_begin(void)
{
    if (!init()) return 0;
    if (!g_st_tex) {
        glGenTextures(1, &g_st_tex);
        glBindTexture(GL_TEXTURE_2D, g_st_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, RW, RH, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glGenFramebuffers(1, &g_st_fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g_st_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_st_tex, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);   /* o vitaGL so cria a profundidade no 1o desenho */
        if (!g_st_z) glGenTextures(1, &g_st_z);
        glBindTexture(GL_TEXTURE_2D, g_st_z);
        vglTexImageDepthBuffer(GL_TEXTURE_2D);   /* tambem passa a gravar a profundidade na memoria no fim da cena */
        SceGxmTexture *t = vglGetGxmTexture(GL_TEXTURE_2D);
        void *z = t ? sceGxmTextureGetData(t) : NULL;
        if (!z || sceGxmTextureInitLinear(t, z, SCE_GXM_TEXTURE_FORMAT_DF32M, (unsigned)(RW + 31) & ~31u, (unsigned)RH, 0) < 0) {
            pk_logf("[POST] cena fixa: sem a profundidade como textura, desligada");
            static_free();
            return 0;
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        pk_logf("[POST] cena fixa: %dx%d, vram livre %u KB", RW, RH, (unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10));
    }
    glBindFramebuffer(GL_FRAMEBUFFER, g_st_fbo);
    glViewport(0, 0, RW, RH);
    glClearColor(0.05f, 0.03f, 0.06f, 0.498f);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    return 1;
}

static void bind(int unit, GLuint t);

/* passes so numa parte do alvo: retangulos (pixels da cena / div, com folga) no lugar do triangulo de tela inteira */
static float g_rv[PK_DIRTY_MAX * 12];
static int   g_rn;   /* vertices; 0 = tela inteira */
static void set_rects(const PkRect *r, int n, int t, int div, int grow)
{
    g_rn = 0;
    for (int i = 0; i < n && i < PK_DIRTY_MAX; i++) {
        float v[4] = { (float)(r[i].x0 / div - grow), (float)(r[i].y0 / div - grow), (float)(r[i].x1 / div + grow), (float)(r[i].y1 / div + grow) };
        for (int k = 0; k < 4; k++) {
            float s = (float)k_size[t][k & 1];
            v[k] = (v[k] < 0.0f ? 0.0f : v[k] > s ? s : v[k]) / s * 2.0f - 1.0f;
        }
        const float q[12] = { v[0], v[1], v[2], v[1], v[2], v[3], v[0], v[1], v[2], v[3], v[0], v[3] };
        memcpy(g_rv + g_rn * 2, q, sizeof(q));
        g_rn += 6;
    }
}

/* comeca a cena do quadro (no lugar do pk_post_begin) com a copia da cena fixa. So retangulos: a cor do quadro anterior fica fora
 * deles, e a profundidade 0 (plano proximo) la faz todo desenho seguinte ser recusado antes do shader */
void pk_post_static_use(const PkRect *r, int n)
{
    static const float tri[6] = { -1, -1, 3, -1, -1, 3 };
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[T_SCENE]);
    glViewport(0, 0, RW, RH);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    if (n > 0) {
        glClearDepthf(0.0f);
        glClear(GL_DEPTH_BUFFER_BIT);
        glClearDepthf(1.0f);
        set_rects(r, n, T_SCENE, 1, 0);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    glUseProgram(g_prog[P_STATIC]);
    bind(1, g_st_z);
    glBindTexture(GL_TEXTURE_2D, g_st_tex);
    glUniform4fv(g_u[P_STATIC][0], 1, (float[4]){ (float)RW / (float)((RW + 31) & ~31), 0, 0, 0 });
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, n > 0 ? g_rv : tri);
    glDrawArrays(GL_TRIANGLES, 0, n > 0 ? g_rn : 3);
    g_rn = 0;
}

void pk_post_warm(void) { init(); }

/* linhas espalhadas da cena do quadro, para conferir a cena guardada contra a desenhada inteira */
static int read_rows(int t, unsigned char *px, int rows, int y0, int y1)
{
    int w = k_size[t][0], h = k_size[t][1];
    y0 = y0 < 0 ? 0 : y0;
    y1 = y1 > h || y1 <= y0 ? h : y1;
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[t]);
    glFinish();
    for (int i = 0; i < rows; i++)
        glReadPixels(0, y0 + (2 * i + 1) * (y1 - y0) / (2 * rows), w, 1, GL_RGBA, GL_UNSIGNED_BYTE, px + i * w * 4);
    return w * rows * 4;
}

int pk_post_read_scene(unsigned char *px, int rows, const PkRect *in)
{
    return read_rows(T_SCENE, px, rows, in ? in->y0 : 0, in ? in->y1 : RH);
}

int pk_post_diff(const unsigned char *a, const unsigned char *b, int n, int tol, int *max)
{
    int d = 0;
    *max = 0;
    for (int i = 0; i < n; i++) {
        int e = a[i] > b[i] ? a[i] - b[i] : b[i] - a[i];
        if (e > *max) *max = e;
        d += e > tol;
    }
    return d;
}

static void bind(int unit, GLuint t)
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, t);
    glActiveTexture(GL_TEXTURE0);
}

static void scene_filter(GLint f)
{
    glBindTexture(GL_TEXTURE_2D, g_tex[T_SCENE]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
}

/* desenha o programa em dst (-1 = tela) lendo a textura */
static void pass_tex(int prog, GLuint tex, int dst, const float a[4], const float b[4])
{
    static const float tri[6] = { -1, -1, 3, -1, -1, 3 };
    glBindFramebuffer(GL_FRAMEBUFFER, dst < 0 ? g_scr_fbo : g_fbo[dst]);
    if (dst < 0) glViewport(0, 0, g_scr_w, g_scr_h);
    else glViewport(0, 0, k_size[dst][0], k_size[dst][1]);
    glUseProgram(g_prog[prog]);
    glBindTexture(GL_TEXTURE_2D, tex);
    if (g_u[prog][0] >= 0) glUniform4fv(g_u[prog][0], 1, a);
    if (b && g_u[prog][1] >= 0) glUniform4fv(g_u[prog][1], 1, b);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, g_rn ? g_rv : tri);
    glDrawArrays(GL_TRIANGLES, 0, g_rn ? g_rn : 3);
    pk_bench_mark(1 + (prog == P_COMPW ? P_COMP : prog == P_WAVE ? P_DRUNK : prog == P_GLOW ? P_GAUSS : prog == P_DOF12 ? P_DOF : prog));
}

static void pass(int prog, int src, int dst, const float a[4], const float b[4]) { pass_tex(prog, g_tex[src], dst, a, b); }

static void gauss(int src, int tmp, int dst, float sigma)   /* sigma em fracao da largura */
{
    float s = sigma * 0.5f;
    pass(P_GAUSS, src, tmp, (float[4]){ s, 0, 0, 0 }, NULL);
    pass(P_GAUSS, tmp, dst, (float[4]){ 0, s * (float)SW / (float)SH, 0, 0 }, NULL);
}

static int blur_on(const PkPostParams *p) { return !(g_bench.flags & BF_NODOF) && p->focal > 0.0f && p->coc * (float)SW >= 0.5f; }
static int bloom_on(const PkPostParams *p) { return !(g_bench.flags & BF_NOBLOOM) && p->emi[0] + p->emi[1] + p->emi[2] > 0.0f; }

/* metade + desfoque (so nos retangulos, com o raio do desfoque de folga) e brilho */
static void soft_passes(const PkPostParams *p, int part)
{
    if (blur_on(p)) {
        if (part) set_rects(p->rect, p->nrect, T_HALF, 2, 0);
        pass(P_HALF, T_SCENE, T_HALF, (float[4]){ 0.5f / RW, 0.5f / RH, 0, 0 }, NULL);
        if (part) set_rects(p->rect, p->nrect, T_DOF, 2, (int)ceilf(p->coc * (float)k_size[T_DOF][0]) + 2);
        pass(p->coc * (float)SW > 9.5f ? P_DOF12 : P_DOF, T_HALF, T_DOF, (float[4]){ p->coc, p->coc * (float)SW / (float)SH, p->coc * (float)SW, 0 }, NULL);
        g_rn = 0;
    }
    if (bloom_on(p) && !(part && p->bloom_same)) {
        int div = RW / k_size[T_BL0][0];   /* 3 ou 4, exato nos dois lados */
        if (part) set_rects(p->rect, p->nrect, T_BL0, div, 2);
        pass(P_MASK, T_SCENE, T_BL0, (float[4]){ 0.5f / SW, 0.5f / SH, 0, 0 }, NULL);
        if (part) set_rects(p->rect, p->nrect, T_BL1, div, 5);
        pass(P_FINE, T_BL0, T_BL1, (float[4]){ 1.5f / 240, 1.5f / 136, 0, 0 }, NULL);
        g_rn = 0;
        pass(P_SHRINK, T_BL0, T_BS0, (float[4]){ 0.25f / 64, 0.25f / 32, 0, 0 }, NULL);
        /* sigma da UE = tamanho x 4 % x 0,5 / sqrt(33,4): 10 -> 3,46 % da largura; 30 e 64 -> 10,4 e 22,1 (juntas: 16,1) */
        gauss(T_BS0, T_BS1, T_BW0, 0.0346f);
        gauss(T_BW0, T_BS1, T_BW1, 0.157f);   /* 0,161 menos o que ja tem */
    }
}

static void glow_pass(const PkPostParams *p, const float emi[4])
{
    const float ar = (float)SH / (float)SW, sc = sqrtf(2.0f) / sqrtf(1.0f + ar * ar) * p->vignette;
    bind(1, g_tex[T_BW0]); bind(2, g_tex[T_BW1]);
    pass(P_GLOW, T_BL1, T_GLOW, (float[4]){ sc, sc * ar, 0, 0 }, emi);
}

static int g_part_bad;
int pk_post_verify_bad(void) { return g_part_bad; }

/* os passes parciais tem de deixar o mesmo que os inteiros: compara linhas das texturas de desfoque e de brilho */
static void soft_verify(const PkPostParams *p, const float emi[4])
{
    enum { ROWS = 12, L = 480 * 4 * ROWS };
    static const char *const nm[3] = { "desfoque", "brilho fino", "brilho" };
    static const int t[3] = { T_DOF, T_BL1, T_GLOW };
    unsigned char *a = malloc(2 * 3 * L);
    if (!a) return;
    int n[3], y0 = p->rect[0].y0 / 2 - 8, y1 = p->rect[0].y1 / 2 + 8;
    for (int i = 0; i < 3; i++) n[i] = read_rows(t[i], a + i * L, ROWS, i ? 0 : y0, i ? k_size[t[i]][1] : y1);
    soft_passes(p, 0);
    if (!p->event000) glow_pass(p, emi);
    for (int i = 0; i < 3; i++) {
        read_rows(t[i], a + (3 + i) * L, ROWS, i ? 0 : y0, i ? k_size[t[i]][1] : y1);
        int max, d = pk_post_diff(a + i * L, a + (3 + i) * L, n[i], 1, &max);
        g_part_bad |= d > n[i] / 1000;
        pk_logf("[POST] parcial x inteiro, %s: maior diferenca %d, %d de %d acima de 1%s", nm[i], max, d, n[i], i && p->bloom_same ? " (nao refeito)" : "");
    }
    free(a);
}

/* visual do nivel 4: programa sem mosaico x programa completo com peso 0 */
static void look_verify(PkPostParams p, unsigned src, int dst, const unsigned ax[3])
{
    enum { ROWS = 24 };
    unsigned char *a = malloc(3 * 960 * 4 * ROWS), *b = a ? a + 960 * 4 * ROWS : NULL, *c = a ? b + 960 * 4 * ROWS : NULL;
    if (!a) return;
    int n = read_rows(dst, c, ROWS, 0, RH), m1, m2;   /* c = o quadro como estava (com mosaico) */
    p.mosaic = 0;
    glViewport(0, 0, RW, RH);
    pk_look_draw(&p, 0, src, g_tex[T_SCENE], ax);
    read_rows(dst, a, ROWS, 0, RH);
    pk_look_all = 1;
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[T_LK0]);
    glViewport(0, 0, k_size[T_LK0][0], k_size[T_LK0][1]);
    pk_look_draw(&p, 1, src, g_tex[T_SCENE], ax);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[dst]);
    glViewport(0, 0, RW, RH);
    pk_look_draw(&p, 0, src, g_tex[T_SCENE], ax);
    pk_look_all = 0;
    read_rows(dst, b, ROWS, 0, RH);
    int d = pk_post_diff(a, b, n, 0, &m1), e = pk_post_diff(c, b, n, 0, &m2);
    pk_logf("[LOOK] nivel 4 sem mosaico, programa curto x completo: %d de %d diferentes (maior %d); com x sem mosaico: %d (maior %d)", d, n, m1, e, m2);
    free(a);
}

void pk_post_end(const PkPostParams *p)
{
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(0);
    glActiveTexture(GL_TEXTURE0);
    int dof = blur_on(p), bloom = bloom_on(p), part = !p->same && p->nrect > 0;
    if (!p->same) soft_passes(p, part);
    const float ar = (float)SH / (float)SW, sc = sqrtf(2.0f) / sqrtf(1.0f + ar * ar) * p->vignette;
    const float e = bloom ? 0.2f / 6.0f : 0.0f, px = dof ? p->coc * (float)SW : 0.0f;
    const float emi[4] = { p->emi[0] * e, p->emi[1] * e, p->emi[2] * e, px };
    const PkDrunkMat *dm = g_bench.flags & BF_NODRUNK ? NULL : p->drunk;
    int radial = p->radial > 0.0f, look = p->look && p->look_a > 0.0f;
    int nega = p->nega > 0.0f || p->zoom > 0.0f || p->shift > 0.0f;
    if (dm) {
        bind(1, p->tex_mask);
        bind(2, p->tex_dark ? p->tex_dark : p->tex_mask);
        pass_tex(P_WAVE, p->tex_wave, T_WAVE, (float[4]){ p->drunk_uv, 0, dm->full, dm->bright },
                 (float[4]){ dm->vig, p->tex_dark ? p->dark_add : 2.0f, p->tex_dark ? p->dark_mul : 1.0f, 0 });
    }
    int after = p->event000 && dm;   /* ondas num passe proprio */
    int left = after + radial + look + nega + (g_low || p->lens > 0.0f), cur = T_OUT;   /* passes depois da composicao: alternam T_OUT e T_OUT2 */
#define NEXT (--left ? (cur == T_OUT ? T_OUT2 : T_OUT) : -1)
    int first = left ? T_OUT : -1;
    if (p->event000) {
        bind(1, g_tex[T_DOF]); bind(2, g_tex[T_BL1]); bind(3, g_tex[T_BW0]); bind(4, g_tex[T_BW1]);
        pass(P_COMP_EV, T_SCENE, first, (float[4]){ sc, sc * ar, px, 0 }, emi);
        if (after) {
            int d = NEXT;
            bind(1, g_tex[T_WAVE]);
            pass(P_DRUNK, cur, d, (float[4]){ dm->wave * 2.0f, 0, 0, 0 }, NULL);
            cur = d;
        }
    } else {
        if (!p->same && !(part && p->bloom_same)) {
            glow_pass(p, emi);
        }
        bind(1, g_tex[T_DOF]); bind(2, g_tex[T_GLOW]);
        if (dm) {   /* leitura deslocada: a cena precisa de filtro (o bit de marca do alfa se mistura so na borda dos emissivos) */
            bind(3, g_tex[T_WAVE]);
            scene_filter(GL_LINEAR);
            pass(P_COMPW, T_SCENE, first, (float[4]){ dm->wave * 2.0f, 0, 0, 0 }, emi);
            scene_filter(GL_NEAREST);
        } else pass(P_COMP, T_SCENE, first, (float[4]){ 0, 0, 0, 0 }, emi);
    }
    if (radial) {
        int d = NEXT;
        pass(P_RADIAL, cur, d, (float[4]){ p->center[0], 1.0f - p->center[1], p->radial * 0.25f / 15.0f, 0 }, NULL);
        cur = d;
    }
    if (look) {
        /* partes suaves em 240x136, uma por quadro (as duas quando o visual acabou de entrar ou mudar), depois o passe final */
        const unsigned ax[3] = { g_tex[T_LK0], g_tex[T_LK1], g_tex[T_MOS] };
        int key = p->look * 4 + p->look_mode, all = key != g_look_key;
        g_look_key = key;
        g_look_odd ^= 1;
        if (p->look == 4 && p->look_mode == 1 && p->mosaic) pass(P_COPY, cur, T_MOS, (float[4]){ 0, 0, 0, 0 }, NULL);
        glViewport(0, 0, k_size[T_LK0][0], k_size[T_LK0][1]);
        for (int n = 1; n <= 2; n++) {
            if (!pk_look_has(p, n) || (!all && n - 1 != g_look_odd && pk_look_has(p, 3 - n))) continue;
            glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[T_LK0 + n - 1]);
            pk_look_draw(p, n, g_tex[cur], g_tex[T_SCENE], ax);
        }
        int d = NEXT;
        glBindFramebuffer(GL_FRAMEBUFFER, d < 0 ? g_scr_fbo : g_fbo[d]);
        if (d < 0) glViewport(0, 0, g_scr_w, g_scr_h);
        else glViewport(0, 0, RW, RH);
        pk_look_draw(p, 0, g_tex[cur], g_tex[T_SCENE], ax);
        pk_bench_mark(13);
        if (p->verify > 1 && d >= 0 && p->look == 4 && p->look_mode == 1) look_verify(*p, g_tex[cur], d, ax);
        cur = d;
    } else g_look_key = 0;
    if (nega) {
        int d = NEXT;
        pass(P_NEGA, cur, d, (float[4]){ p->nega, p->zoom, p->shift, 0 }, NULL);
        cur = d;
    }
    if (p->lens > 0.0f) pass(P_SKILL, cur, -1, (float[4]){ p->lens * 4.0f, 0, 0, 0 }, NULL);
    else if (g_low) pass(P_COPY, cur, -1, (float[4]){ 0, 0, 0, 0 }, NULL);
#undef NEXT
    if (part && p->verify) {
        glEnableVertexAttribArray(0);
        soft_verify(p, emi);
        glBindFramebuffer(GL_FRAMEBUFFER, g_scr_fbo);
        glViewport(0, 0, g_scr_w, g_scr_h);
    }
    glDisableVertexAttribArray(0);
    glUseProgram(0);
}
