#ifndef PK_MATERIAL_H
#define PK_MATERIAL_H

/* MaterialInstanceConstant (e cadeia de Parent) -> o minimo para desenhar sem os shaders da UE:
 * textura de cor base, tint e modo de mistura. */

#include <stdint.h>

#include "pk_iostore.h"
#include "pk_uprops.h"

#define PK_MAT_MAX_PARAMS 24

typedef struct {
    char  name[48];
    char  tex[160];     /* pacote "/Game/..." (textura) */
} PkMatTexParam;

typedef struct {
    char  name[48];
    float rgba[4];
} PkMatVecParam;

/* Um nivel da cadeia (como esta no pacote) */
typedef struct {
    char          cls[40];       /* MaterialInstanceConstant, Material, ... */
    char          parent[160];   /* "" se nao ha */
    int           ntex, nvec;
    PkMatTexParam tex[PK_MAT_MAX_PARAMS];
    PkMatVecParam vec[PK_MAT_MAX_PARAMS];
    int           ndef;
    char          deftex[PK_MAT_MAX_PARAMS][160];   /* ReferencedDefaultTextures (texturas das expressoes) */
    int           blend_mode;    /* -1 se nao sobrescrito; 0 opaco, 1 masked, 2 translucido, 3 aditivo, 4 modulado */
    int           two_sided;     /* -1 se nao sobrescrito */
    int           unlit;         /* Material com ShadingModel = MSM_Unlit (0) */
} PkMatLevel;

/* Resultado resolvido */
typedef struct {
    char  base_tex[160];         /* "" se nao achou */
    float tint[4];
    int   blend_mode;
    int   two_sided;
    int   unlit;                 /* ShadingModel do material base = Unlit */
    int   emissive_color;        /* MI_SRS_*: media de "Emissive Color" >= 0,05 (bit 0 do Specular no passe base) */
    int   has_emissive;          /* raiz 'bottlelight': cor emissiva = vetor "Param" (shader compilado) */
    float emissive[3];
    char  root[160];             /* material base (fim da cadeia) */
} PkMaterial;

int pk_mat_read_level(PkIoStore *ios, const PkSchema *s, const char *game_path, PkMatLevel *out);
/* Segue Parent ate 8 niveis; o filho tem prioridade. 0 ok (mesmo sem textura), <0 erro. */
/* game_path tambem aceita "<pai>|<textura>": MaterialInstanceDynamic gravado no mapa (pk_scene) */
int pk_mat_resolve(PkIoStore *ios, const PkSchema *s, const char *game_path, PkMaterial *out);

#endif /* PK_MATERIAL_H */
