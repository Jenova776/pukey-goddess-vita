#ifndef PK_SCENE_H
#define PK_SCENE_H

/* Mapa (.umap) -> instancias de StaticMesh e cameras, em coordenadas de mundo da UE
 * (cm, Z para cima, mao esquerda). Segue LevelStreamingAlwaysLoaded (e Dynamic, se pedido). */

#include "pk_iostore.h"
#include "pk_uprops.h"

#define PK_SCENE_MAX_OVER 4
#define PK_SCENE_MAX_CAMS 16

typedef struct {
    char  mesh[160];                          /* "/Game/..." */
    float m[16];                              /* local -> mundo, coluna-maior (p_mundo = m * p) */
    int   nover;
    char  over[PK_SCENE_MAX_OVER][224];       /* OverrideMaterials ("" = usa o do mesh) */
    short level;                              /* indice em levels[] */
    signed char coll;                         /* colisao do componente: -1 = a do mesh, 0 = nenhuma, 1 = bloqueia */
    int   owner;                              /* ator dono: (nivel << 16) | (export + 1); 0 = sem dono */
    unsigned char no_main;                    /* bRenderInMainPass falso: so mascara de profundidade, nao se desenha */
    unsigned char cdepth;                     /* bRenderCustomDepth: recebe o cel do MI_PP_SRSOutline */
    unsigned char no_shadow;                  /* CastShadow = False */
} PkSceneMesh;

/* Luzes (LightComponent): so os niveis com elas; ver pk_light.h */
enum { PK_LIGHT_DIRECTIONAL, PK_LIGHT_POINT, PK_LIGHT_SPOT, PK_LIGHT_RECT };
#define PK_SCENE_MAX_LIGHTS 64
typedef struct {
    int   type;
    float pos[3], dir[3];                     /* dir = eixo X (para onde a luz aponta) */
    float rgb[3];                             /* LightColor em linear */
    float intensity, radius, falloff;
    float cos_in, cos_out;
    int   candelas, inverse_square, shadows;
    short level;
} PkSceneLight;

typedef struct {
    char  name[48];
    float m[16];                              /* colunas: frente (X), direita (Y), cima (Z), posicao */
    short level;
} PkSceneCamera;

/* Atores de gameplay de classes Blueprint conhecidas (BP_WarpPoint, BP_SendEventVolume, BP_Drinker_Player, BP_Board,
 * BP_GrassPlacementHandler, BP_InteractObjectReward, BP_InteractObject_Rabbit) */
#define PK_SCENE_MAX_ACTORS 80
typedef struct {
    char  cls[48];                            /* pacote curto da classe ("BP_WarpPoint") */
    char  tag[48];                            /* 1a entrada de Actor.Tags ("" se nao tem) */
    float m[16];                              /* RootComponent no mundo */
    int   has_cam;                            /* componente Camera: rotacao no mundo (pitch, yaw, roll em graus) */
    float cam_rot[3];
    int   has_box;                            /* BoxComponent "Box": mundo + BoxExtent (meia-extensao local) */
    float box_m[16], box_ext[3];
    int   has_vec;                            /* BP_GrassPlacementHandler: SpawnLocationOffset */
    float vec[3];
    /* BP_InteractObjectReward (pk_interact.c) */
    int   interact_id;                        /* InteractPointID (0 = nao e ponto de interacao) */
    int   interact_lose, interact_inside, interact_front;   /* bCanInteractWhenLose, bInsideFamRoom, bInteractOnlyFromFront */
    float interact_yaw;                       /* InteractFrontYawOffset */
    int   outline;                            /* OutlineActor: PkSceneMesh.owner do ator contornado (0 = nenhum) */
    char  interact_text[32], interact_text_fam[32];         /* InteractActionText(WhileFamInRoom): chaves */
    int   lp_line;                            /* BP_LPCandle: LPLine (vida que a vela representa) */
    short level;
    int   id;                                 /* (nivel << 16) | (export + 1), igual a PkSceneMesh.owner */
} PkSceneActor;

typedef struct {
    PkSceneMesh  *meshes;
    int           nmeshes, cap;
    PkSceneCamera cams[PK_SCENE_MAX_CAMS];
    int           ncams;
    PkSceneActor  actors[PK_SCENE_MAX_ACTORS];
    int           nactors;
    PkSceneLight  lights[PK_SCENE_MAX_LIGHTS];
    int           nlights;
    char          levels[32][64];
    int           nlevels;
    int           skipped_bp;                 /* componentes de Blueprint sem StaticMesh na instancia */
} PkScene;

/* flags */
#define PK_SCENE_ALWAYS_LOADED 1   /* carrega os LevelStreamingAlwaysLoaded */

/* Adiciona um nivel (e, com flags, os subniveis). 0 ok, <0 erro. */
int  pk_scene_add_level(PkScene *sc, PkIoStore *ios, PkSchema *s, const char *game_path, int flags);
/* indice do ator com a tag (ou -1) */
int  pk_scene_find_tag(const PkScene *sc, const char *tag);
/* indice do 1o ator da classe ("BP_Board") ou -1 */
int  pk_scene_find_class(const PkScene *sc, const char *cls);
/* matriz (colunas X/Y/Z) -> pitch, yaw, roll em graus (inversa do pk_ue_transform, sem escala) */
void pk_ue_rotator(const float m[16], float rot[3]);
void pk_scene_free(PkScene *sc);

/* FRotationMatrix da UE (graus: pitch, yaw, roll) + escala + translacao -> m coluna-maior */
void pk_ue_transform(const float loc[3], const float rot[3], const float scale[3], float m[16]);
void pk_mat4_mul(const float a[16], const float b[16], float out[16]);

#endif /* PK_SCENE_H */
