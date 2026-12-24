#ifndef PK_LIGHT_H
#define PK_LIGHT_H

/* Luzes e neblina dos subniveis LV_Sandbox_MainGame_Light_* / _Fog_* (sem GL).
 *
 * As luzes do jogo sao fixas: o conversor de PC (tools/pc/light_bake.c) calcula a luz difusa com sombras em cada vertice
 * de cada instancia e grava conv/light.bin ("PKLB"); o Vita so le o conjunto da fase atual.
 *
 * Quem liga cada nivel (bytecode): BP_Drinker_Player (partida: Light_MainGame_Backup + Fog_MainGame), BP_Player_Search.
 * SetupLight (busca: Light_Search_Backup + Fog_Seach_Win), CS_Search_StartFromLose (Light_Search_Backup + Fog_Seach_Lose),
 * CS_EVENT_000_00/01 (Light_Event000 + Fog_Event000 -> MainGame). GA_MainGameState_Start descarrega o Opening_Light. */

#include <stdint.h>

#include "pk_scene.h"
#include "pk_smesh.h"

enum { PKL_MAIN = 0, PKL_SEARCH, PKL_EVENT000, PKL_MAIN_OPENING, PKL_SETS };
enum { PKF_NONE = -1, PKF_MAIN = 0, PKF_SEARCH_WIN, PKF_SEARCH_LOSE, PKF_EVENT000, PKF_COUNT };

/* M_Fog (BP_SRS_Fog): valores do ator em cada nivel; formula em pk_world.c (shader compilado M_Fog, uniforms por
 * tools/preshader.py: cb0 = altura, 1/meia-densidade, _, 1/escala; cb1 = intensidade (alfa), cor) */
typedef struct { float height, half, scale, rgb[3]; } PkFog;
extern const PkFog pk_fogs[PKF_COUNT];

/* 2^bias / 2^EV100 (AutoExposure min = max = 5, bias 1; Event000: 0,5) */
float pk_light_exposure(int set);
/* MI_PP_SRSOutline(_Search): Tint do cel (multiplica a cor base; luminancia absoluta) */
extern const float pk_cel_tint[2][3];
extern const float pk_cel_shadow[3];

/* Acrescenta os niveis de luz a cena (depois do mapa e da colisao; a ordem faz parte do formato do light.bin) */
int  pk_light_add_levels(PkScene *sc, PkIoStore *ios, PkSchema *s);
/* o nivel (indice em sc->levels) aparece no conjunto? 1 tambem para os niveis comuns */
int  pk_light_level_in_set(const PkScene *sc, int level, int set);
/* cor linear ja exposta -> sRGB, FilmToneMap completo */
void pk_light_tonemap(const float rgb[3], float out[3]);
int  pk_light_is_level(const PkScene *sc, int level);
/* luz difusa (E/pi, luminancia de um branco) no ponto p com normal n, sem sombra; dir/dist = para o teste de sombra */
int  pk_light_eval(const PkSceneLight *l, const float p[3], const float n[3], float out[3], float dir[3], float *dist);

/* Divide as arestas maiores que max_edge (espaco local) no meio, sem juntas em T: o mesmo codigo roda no PC e no Vita.
 * 0 ok */
int  pk_mesh_refine(PkMeshData *m, float max_edge);
/* aresta maxima de um mesh na cena: PK_LIGHT_EDGE cm no mundo / maior escala das instancias */
#define PK_LIGHT_EDGE 45.0f
float pk_light_mesh_edge(const PkScene *sc, const char *mesh);

/* light.bin: "PKLB", u32 versao 3, u32 instancias, u32 conjuntos, u32 vertices, u32 malhas, u32 inicio das malhas, u32 inicio da visibilidade, { u32 hash do mesh, u32 nverts, u32 1o } por
 * instancia, depois conjuntos x vertices x RGBA8. Cor = (c/255)^4 * PK_LIGHT_MAX.
 * No fim, as malhas ja subdivididas e reduzidas (tools/pc/mesh_simp.h): PkBakeMesh por malha; em offset: materiais (160 B),
 * secoes, posicoes, normais, uv, indices (alinhado a 4). */
#define PK_LIGHT_VERSION 3u
#define PK_LIGHT_HEADER 32
#define PK_LIGHT_MAX 256.0f
typedef struct { uint32_t hash, nverts, first; } PkBakeInst;
typedef struct { uint32_t hash, nverts, nindices, is32, nsections, nmats, offset; float bounds[7]; } PkBakeMesh;
uint32_t pk_light_hash(const char *s);
/* Visibilidade (tools/pc/pvs.h): vistas 0..3 = cameras fixas da partida (k_main_rig do main.c).
 * Depois do cabecalho: u32 1a secao de cada instancia; tabela [vista][secao] {1o indice, indices;
 * 0xFFFFFFFF = lista inteira da malha}, secoes na ordem das instancias, e os indices u16 de cada vista (alinhados a 4). */
#define PK_PVS_VIEWS 4
typedef struct { uint32_t nview, nsec; float pos[4][3], fwd[4][3]; uint32_t nidx[PK_PVS_VIEWS]; } PkPvsHead;
uint32_t pk_bake_mesh_size(const PkBakeMesh *e);
/* monta a malha a partir dos bytes lidos em e->offset; 0 ok (pk_smesh_free depois) */
int  pk_bake_mesh_read(const PkBakeMesh *e, const uint8_t *b, PkMeshData *out);

#endif /* PK_LIGHT_H */
