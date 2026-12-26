#ifndef PK_POST_H
#define PK_POST_H

#include "pk_dirty.h"
#include "pk_iostore.h"

/* Pos-processo do mundo: DepthOfField e vinheta do BCS_PlayerCameraManager (comandos do ChobiScript), bloom e o contraste
 * do Event000. A parte de estado (PkCamFx) nao usa GL.
 *
 * Origem (exe): SetDepthOfField 0x144d68120 (ctor 0x144d680d0: Fstop 1,4, Duration 0,5, Wait falso) -> 0x144db5e20:
 * interpola 1/max(Fstop, 0,1) linear; Reset 0x144db5cc0 -> 0. SetVignette 0x144d68a20 (ctor 0x144d689e0: 0,4 / 0,5) ->
 * 0x144db6010: intensidade e peso; Reset 0x144db5dd0: so o peso volta a 0. Por quadro: UpdateCamera 0x144db46f3.
 * Desfoque: o modo padrao do cvar (2, 0x14110940b) usa o material M_PP_ChobiDofBlur com
 *   FocalDistance = max(dot(ator - camera, frente), 1)
 *   f = 6,912 / tan(vfov/2) mm (sensor 24,576 mm), CocRadius = f^2/N / (max(10 D, f + 1) - f) * 0,036169 / aspecto * escala
 *   SampleCount/escala por sg.PostProcessQuality (0x14793a888): 12/1,0  16/1,5  32/1,5.
 *
 * RadialBlur 0x144d67660 (ctor 0x144d675f0: Strength 0,8, Center (0,5 0,5), In 0,05, Duration 0,4, Wait falso) ->
 * 0x144db5bd0; por quadro (0x144db46f3): linear ate Strength em In, depois Strength x (1 - t/Duration)^2. Material
 * M_PP_RadialBlur: media de 16 amostras de uv ate uv - (uv - centro) x forca x 0,25.
 *
 * Embriaguez = BP_DrunkEffectPostProcess (Set Enable = PostProcess.bEnabled; LevelUp(n) = MI_PostProcess_Drunk_0n).
 * Nasce no GA_MainGameState_Start sem EventScene (GA_MainGame_UpdateDrunkEffect: LevelUp(0); a cada mudanca do alcool do
 * jogador, fracao > 0,6 -> 2, > 0,2 -> 1, senao 0) ou por SpawnActor (prologo, com o material base). Material
 * M_PostProcess_Drunk (depois da curva de tom, nos dois casos):
 *   n = T_WaterNormal(uv + t x Speed).xy x 2 - 1;  c = lerp(cena(uv), cena(uv + n x WaveIntensity), a)
 *   a = lerp(mascara.r, 1, FullScreenAmount);  saida = lerp(c x BrightScale, VignetteColor.rgb, mascara x VignetteColor.a)
 * Escuridao (Dark Enable): ligada pelos volumes com BCS_PostProcessDarkBlendable (0x144dd04b0; ctor 0x144d0f5e0: DarkAdd 0,
 * NoiseAdd 0, NoiseSpeed 24): DA_PPDark_MainGame na luz da partida (NoiseAdd 0,165) e DA_PPDark_SearchLose na neblina da
 * derrota (DarkAdd 0,5). Antes da onda: c *= sat(1 + DarkAdd + 0,05 sin(pi t) - mascara.a) x sat(ruido + NoiseAdd); mascara =
 * Art/bb3894f3e9c831c2. O ruido (T2D_ColorNoise, 24 fatias/s) tem media 0,934 e desvio 0,02: com 0,165 satura em 1.
 *
 * Visual por nivel = BCS_LevelLookSubsystem: DA_GameLevel_02..04.LevelLook -> DA_LevelLook_L2..L4; material da partida (modo 1)
 * ou da busca (modo 2). Troca 0x144e01ce0 (outro nivel ou modo: recomeca do 0), fade linear 0x144e02690 / tick 0x144e0286x:
 * FadeInDuration 2,0, FadeOutDuration 0,5 (ctor 0x144d0ede0). Strength = fade x (1 - fade preto da camera) (0x144dffc50). So com
 * a opcao SpecialScreenEffect ligada (0x144e01be0). 0x144dffd20, so na partida: Tint do cel x lerp(1, SrsTintScale, fade) e
 * DarkAdd = lerp(DarkAdd, ScreenDarkAdd, fade). Formulas dos materiais: pk_look.c.
 *
 * Pulso negativo = BCS_NegaPulseSubsystem (DA_NegaPulse): ArmForDrinkAnimation 0x144dfbf00 so arma com alcool >= MinAlcohol 5;
 * toca 0,711 s depois do inicio da animacao de beber (tick 0x144dfc8b0) ou no fim dela. Envelopes 0x144dfb920 (tempo, entrada/
 * espera/saida, pico): nega 0,435/0,07/0,835 seno (EaseIn), escala 0,3 (1,0 se estoura); zoom 0,06: 0,05/0/0,5; cor
 * 0,012: 0,26/0,03/0,4. SE DrinkingReaction, volume 0,6 (1,0). M_PP_NegaPulse, depois de tudo:
 *   d = (uv - 0,5) / (1 + zoom); r = cena(0,5 + d (1 + 4 cor)), g = cena(0,5 + d), b = cena(0,5 + d (1 - 4 cor))
 *   saida = lerp(c, lerp(Dark, Light, (1 - lum)^0,677), nega) */

typedef struct PkCamFx {
    float dof, dof_from, dof_to, dof_t, dof_dur;                /* 1/Fstop; 0 = desligado */
    float vig, vig_from, vig_to, wgt, wgt_from, wgt_to, vig_t, vig_dur;
    float rad, rad_from, rad_to, rad_in, rad_dur, rad_t, rad_c[2];
    int   rad_on;
    int   drunk, drunk_on, drunk_lv;                            /* ator existe, bEnabled, nivel (-1 = material base) */
    int   drunk_ga, drunk_alc;                                  /* preso ao alcool do jogador; ultimo valor visto */
    float drunk_uv;                                             /* deslocamento acumulado da onda (X = Y) */
    float dark_ext;                                             /* SetScreenDark (pk_scenefx) */
    int   dark;                                                 /* 0 nao, 1 partida, 2 derrota */
    float time;                                                 /* segundos (animacoes dos materiais) */
    int   look, look_mode;                                      /* nivel 2..4 (0 = nenhum), 1 partida / 2 busca */
    float look_a, look_from, look_to, look_t, look_dur;
    int   nega_on;
    float nega_t, nega_scale, nega, zoom, shift;                /* valores do quadro */
    float lens;                                                 /* PP_RunSkill (pk_trickfade.h), 0 = sem */
} PkCamFx;

enum { PK_FX_DOF_SET = 0, PK_FX_DOF_RESET, PK_FX_VIG_SET, PK_FX_VIG_RESET, PK_FX_RADIAL,
       PK_FX_DRUNK_SPAWN, PK_FX_DRUNK_DESTROY, PK_FX_DRUNK_ENABLE, PK_FX_DRUNK_LEVEL };
void  pk_camfx_cmd(PkCamFx *f, int cmd, float value, float dur);
void  pk_camfx_radial(PkCamFx *f, float strength, float cx, float cy, float in, float dur);
/* alcool do jogador (so vale depois do GA Start); 1 = mudou de nivel */
int   pk_camfx_alcohol(PkCamFx *f, int cur, int max);
typedef struct { float bright, speed, wave, full, vig; } PkDrunkMat;
const PkDrunkMat *pk_camfx_drunk(const PkCamFx *f);   /* NULL = sem efeito */
void  pk_camfx_tick(PkCamFx *f, float dt);
/* visual por nivel: level = nivel do jogo, mode 0 nenhum / 1 partida / 2 busca, on = opcao do menu. 1 = trocou */
int   pk_camfx_look(PkCamFx *f, int level, int mode, int on);
void  pk_camfx_look_restart(PkCamFx *f);                 /* GameStarted 0x144d22460: o fade recomeca */
#define PK_NEGA_LEN 1.34f                                /* 0x144dfbc90: maior envelope */
#define PK_NEGA_ANCHOR 0.711f
#define PK_NEGA_MIN_ALCOHOL 5
void  pk_camfx_nega(PkCamFx *f, float scale);
/* CocRadius (fracao da largura); fov_h em graus, dist em cm */
float pk_camfx_coc(const PkCamFx *f, float fov_h, float aspect, float dist, int quality);

typedef struct {
    float focal;       /* cm; 0 = sem desfoque */
    float coc;         /* CocRadius */
    float vignette;    /* VignetteIntensity final */
    float emi[3];      /* cor emissiva ja exposta (fonte do bloom) */
    int   event000;    /* ColorContrast 1,1 e ColorGainShadows 0,75 */
    int   quality;     /* 0..2 */
    float radial, center[2];         /* forca e centro (v para baixo, como na UE) */
    const PkDrunkMat *drunk;         /* NULL = nenhum */
    float drunk_uv;
    unsigned tex_wave, tex_mask;     /* T_WaterNormal, T_DrunkPostProcessMask */
    unsigned tex_dark;               /* mascara da escuridao (0 = sem) */
    float dark_add, dark_mul;        /* 1 + DarkAdd + pulso; ruido medio */
    int   look, look_mode, mosaic;   /* pk_look.c */
    float look_a, time;
    float cam[3], fwd[3], right[3], up[3];   /* direita e cima x tangente do meio-fov: raio com profundidade 1 */
    float nega, zoom, shift;
    int   same;                      /* cena, foco, brilho e vinheta iguais aos do quadro anterior: reaproveita os passes deles */
    int   nrect;                     /* > 0: so estes retangulos da cena mudaram (cena guardada, pk_dirty.h); o resto dos passes vale */
    PkRect rect[PK_DIRTY_MAX];
    int   bloom_same;                /* com nrect: nenhum toca superficie emissiva, o brilho vale inteiro */
    int   verify;                    /* confere os passes parciais contra os inteiros; 2 = tambem o visual (diagnostico) */
    float lens;                      /* PP_RunSkill: no lugar da ampliacao final (um passe a mais so em 960x544) */
} PkPostParams;

/* GL (pk_post.c): begin desenha a cena numa textura; end compoe na tela. begin: 1 = ligado */
int   pk_post_begin(void);
void  pk_post_end(const PkPostParams *p);
void  pk_post_warm(void);              /* so compila os shaders */
/* cena fixa guardada: begin = desenhar as malhas paradas nela (1 = pronto); use = comecar a cena do quadro com a copia */
int   pk_post_static_begin(void);
void  pk_post_static_use(const PkRect *r, int n);   /* n > 0: so estes retangulos; fora deles nada com teste de profundidade desenha */
void  pk_post_size(int *w, int *h);    /* textura da cena */
int   pk_post_static_gen(void);        /* mudou = o conteudo guardado (e o da cena) se perdeu */
int   pk_post_read_scene(unsigned char *px, int rows, const PkRect *in);   /* in: linhas dentro dele */
/* conta valores diferentes por mais de tol; *max = maior diferenca */
int   pk_post_diff(const unsigned char *a, const unsigned char *b, int n, int tol, int *max);
int   pk_post_verify_bad(void);        /* algum passe parcial ja saiu diferente do inteiro */
void  pk_post_disable(void);
/* destino final da cena: 0 = tela; senao um FBO menor (fundo desfocado dos menus). w, h <= 0 = tela inteira */
void  pk_post_set_screen(unsigned fbo, int w, int h);
void pk_post_skipped(void);   /* o quadro nao desenhou o mundo: na volta as duas partes suaves do visual sao refeitas */
int   pk_post_on(void);
void  pk_post_set_low(int low);        /* 1 = cena 3D e efeitos em 720x408 (a interface continua em 960x544) */

/* codigos no alfa da cena para o visual por nivel (os outros valores abaixo de 6/255 viram 0) */
#define PK_POST_A_FAM   "0.0078431"     /* 2/255: CustomDepthStencilValue 1 (video e flipbook do BP_BT0000) */
#define PK_POST_A_GLASS "0.0156863"     /* 4/255: CustomDepthStencilValue 3 (copos e garrafas) */

/* pk_look.c: carrega texturas e shader do nivel (1 = pronto); desenha no framebuffer atual lendo src + alfa da cena */

int   pk_look_load(PkIoStore *ios, int level, int mode);
/* FocusGlow (nivel 3): (2, 24 px, 0,3, 0,8), cor (1, 0, 0,3) x 0,6. O original varre o estencil do copo com foco em 16 direcoes
 * dentro do passe final; aqui sao 8 copias translucidas do sprite atras do copo (APROXIMACAO: sem o brilho na borda de dentro, e
 * a LUT do nivel passa por cima). Raio: 24 px de 1920 na distancia do copo a camera Far (cerca de 170 cm, FOV 70) = 3 cm.
 * g = quad do copo; escreve 8 quads em o e retorna 8. */
struct PkWorldQuad;
int  pk_look_focus_glow(const struct PkWorldQuad *g, struct PkWorldQuad *o, float strength);
/* n = 1 e 2: partes suaves (fumaca, velas, bordas) em textura pequena; 0 = passe final, que le as duas em aux (aux[2] = mosaico) */
int   pk_look_has(const PkPostParams *p, int n);
void  pk_look_draw(const PkPostParams *p, int n, unsigned src, unsigned scene, const unsigned aux[3]);
void  pk_look_free(void);
/* reserva unica das 2 LUTs em tira (8 MB), no boot: com o heap picotado depois de horas de jogo, 4 MB seguidos podem nao existir mais */
/* 1 = o vitaGL deixou livre a memoria das janelas do sistema (so com os trofeus do sistema); chamar antes de pk_look_reserve */
void  pk_look_dialog_free(int on);
void  pk_look_reserve(void);
int   pk_look_level(void);   /* visual carregado (0 = nenhum) */
extern int pk_look_all;

#endif /* PK_POST_H */
