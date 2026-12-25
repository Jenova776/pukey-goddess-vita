#ifndef PK_WORLD_H
#define PK_WORLD_H

/* Cena 3D na GPU (vitaGL, pipeline fixo): meshes, materiais e texturas com cache, desenho com camera da UE. */

#include "pk_fx.h"
#include "pk_glow.h"
#include "pk_iostore.h"
#include "pk_liquid.h"
#include "pk_scene.h"
#include "pk_uprops.h"

typedef struct PkWorld PkWorld;

typedef struct {
    int draws;        /* chamadas de desenho no ultimo frame */
    int tris;
    int culled;       /* instancias fora do frustum */
    int meshes, textures, materials;
    int load_ms;
} PkWorldStats;

/* Antes de pk_world_create: liga a cadeia de mips das texturas (desliga com o arquivo mips_off) */
void     pk_world_enable_mips(int on);
/* diagnostico: 0 = cadeia de mips completa, 1 = so o nivel 0 (texturas com cadeia propria). Retorna quantas mudaram. */
int      pk_world_mip_debug(PkWorld *w, int only_level0);
/* tex_max: maior dimensao de textura carregada */
PkWorld *pk_world_create(PkIoStore *ios, const PkSchema *s, const PkScene *sc, int tex_max);
/* cam: matriz de camera (colunas frente/direita/cima/pos, espaco UE); fov_h em graus */
void     pk_world_draw(PkWorld *w, const float cam[16], float fov_h, float aspect);
/* 1 = a interface cobre a tela inteira com algo opaco: pk_world_draw so prepara texturas, sem desenhar */
void     pk_world_set_covered(PkWorld *w, int on);
/* pos-processo do proximo quadro (pk_post.h): foco (cm) e CocRadius do desfoque (0 = sem), vinheta, qualidade 0..2 */
void     pk_world_set_post(PkWorld *w, float focal, float coc, float vignette, int quality);
/* embriaguez e desfoque radial */
struct PkCamFx;
/* + visual por nivel e pulso negativo; cam_fade = preto da camera (0..1), mosaic = mosaico do nivel 4 ligado */
void     pk_world_set_post_fx(PkWorld *w, const struct PkCamFx *f, float cam_fade, int mosaic);
void     pk_world_set_lighting(PkWorld *w, int on);
/* light.bin do conversor (pk_light.h): chamar antes de pk_world_create, com os niveis de luz ja na cena */
void     pk_world_light_file(const char *path);
/* conjunto de luzes (PKL_*, com as malhas dos niveis de luz) e neblina (PKF_*). 0 ok, <0 sem light.bin */
void     pk_world_prefetch_light(PkWorld *w);   /* os outros conjuntos de luz para a RAM, em segundo plano */
int      pk_world_set_light(PkWorld *w, const PkScene *sc, int set, int fog);
/* Material ("/Game/...") que mostra um video com chroma key (ex.: MI_Fam_Movie); tex = frame atual (0 = esconde) */
void     pk_world_set_video(PkWorld *w, const char *material, unsigned int tex, float u1, float v1);
/* Desloca (no mundo, cm) e esconde/mostra as instancias de um ator (PkSceneActor.id). Retorna quantas. */
/* contornos do quadro (pk_glow.h); n = 0 apaga */
void     pk_world_set_glow(PkWorld *w, const PkGlow *g, int n);
int      pk_world_set_actor(PkWorld *w, int owner, const float off[3], int hidden);
/* igual, so nas instancias cujo mesh contem 'mesh' (ex. "SM_GodRays"); mesh NULL = todas */
int      pk_world_set_actor_mesh(PkWorld *w, int owner, const char *mesh, const float off[3], int hidden);
/* gira (yaw, graus) as instancias de um ator em volta de um ponto; acumula com a posicao atual (chamar com off 0) */
void     pk_world_rotate_actor(PkWorld *w, int owner, const float pivot[3], float yaw);
/* pose do ator a partir da original: gira em volta de 'pivot' (r = para onde vao os eixos X, Y, Z do mundo) e soma 'off' */
int      pk_world_pose_actor(PkWorld *w, int owner, const float pivot[3], const float r[9], const float off[3], int hidden);
/* troca o material 'from' por 'to' (on = 1) ou desfaz (0) nas instancias do ator 'owner' e nas que cabem na caixa dele com
 * 10 cm de folga (0x144e19b40, 0x14693de60). Retorna quantos slots. */
int      pk_world_swap_material(PkWorld *w, int owner, const char *from, const char *to, int on);
/* Quads soltos no mundo (sprites Paper2D, planos de numero): desenhados sem luz, cor * textura (sRGB).
 * translucent 0 = masked (corte em alfa 0,33, grava profundidade), 1 = translucido (alfa da textura).
 * tex = '/Game/...' (cache do mundo) ou gl_tex. O vetor precisa durar ate o pk_world_draw. */
typedef struct PkWorldQuad {
    const char  *tex;
    unsigned int gl_tex;
    float        xyz[6][3];
    float        uv[6][2];
    float        color[4];
    int          translucent;
    int          nodepth;        /* BaseM_SpriteMaterial_DisableDepthTest */
    int          stencil;        /* 0 nada, 1 Fam, 2 copo/garrafa (PK_POST_A_*) */
} PkWorldQuad;
/* esconde/mostra as malhas de um nivel perto de um ponto (5 cm); retorna quantas */
int      pk_world_hide_mesh_at(PkWorld *w, const PkScene *sc, const char *level, const char *mesh, const float pos[3], int hidden);
/* particulas aditivas viradas para a camera, num desenho so; o vetor precisa durar ate o pk_world_draw */
#define PK_WORLD_POINTS 112
void     pk_world_set_points(PkWorld *w, const PkFxPoint *p, int n);
/* n-esima malha (caminho contem 'mesh'; NULL = todas) de um ator, matriz atual e chave propria de "nao desenhar"
 * (independente do hidden do ator) */
int      pk_world_find(const PkWorld *w, int owner, const char *mesh, int nth);
const float *pk_world_inst_matrix(const PkWorld *w, int i);
void     pk_world_inst_off(PkWorld *w, int i, int off);
/* a instancia passa a ser desenhada com uma cor emissiva propria (linear, antes da exposicao), escalada em torno da origem dela; sem a marca do bloom */
const char *pk_world_inst_mesh(const PkWorld *w, int i);
void     pk_world_inst_emissive(PkWorld *w, int i, const float rgb[3], float scale);
/* liquido dos tubos do placar (material M_BoardLiquid) no lugar das malhas inst[0] (Fam) e inst[1] (jogador) */
void     pk_world_set_liquid(PkWorld *w, const int inst[2], const PkLiqOut o[2], float time);
int      pk_world_liquid_seen(const PkWorld *w);   /* algum tubo na tela no ultimo quadro */
void     pk_world_set_quads(PkWorld *w, const PkWorldQuad *q, int n);
/* carrega uma textura no cache antes do 1o uso (evita travada no meio da animacao). 0 ok */
/* parte util do video da Fam (pk_famrect): so ela conta no redesenho parcial */
void     pk_world_set_video_rect(PkWorld *w, const float uv[4]);
/* cantos no mundo (u0v0, u1v0, u0v1, u1v1) de um retangulo do video da Fam; 0 = o plano nao esta na cena */
int      pk_world_video_quad(const PkWorld *w, const float uv[4], float out[4][3]);
int      pk_world_preload(PkWorld *w, const char *tex);
/* solta os quadros de Flipbook da Fam e a folha do aceno sem uso ha mais de 'idle' quadros (voltam sozinhos quando pedidos) */
int      pk_world_trim(PkWorld *w, uint32_t idle);
/* carga sem travar: 2 = ja estava na GPU; se a leitura adiantada terminou, sobe (load) e devolve 1; senao pede a leitura e devolve 0 */
int      pk_world_feed(PkWorld *w, const char *tex, int load);
/* compila os shaders da cena, do pos-processo e da carta queimando; level 2 a 4: ja deixa pronto o visual do nivel */
void     pk_world_warm(PkWorld *w, int level);
void     pk_world_stats(const PkWorld *w, PkWorldStats *out);
void     pk_world_destroy(PkWorld *w);

#endif /* PK_WORLD_H */
