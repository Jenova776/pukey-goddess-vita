#ifndef PK_SMESH_H
#define PK_SMESH_H

/* UStaticMesh cozido (UE 5.6) de um pacote zen -> buffers de CPU do primeiro LOD com dados.
 * Layout no docs/FORMATS.md e em tools/mesh_inspect.py (referencia validada byte a byte). */

#include <stdint.h>

#include "pk_uprops.h"
#include "pk_zen.h"

#define PK_SMESH_MAX_MATS 16

typedef struct {
    int32_t material;     /* indice em mats[] */
    int32_t first_index;
    int32_t num_tris;
    int32_t min_vertex, max_vertex;
} PkMeshSection;

typedef struct {
    uint32_t       nverts;
    uint32_t       nindices;
    int            is32;           /* indices u32 (senao u16) */
    int            lod;            /* LOD usado (MinLOD > 0 => os primeiros estao cozidos fora) */
    float         *pos;            /* nverts * 3 (cm, espaco UE) */
    float         *uv;             /* nverts * 2 (canal 0) */
    int8_t        *normal;         /* nverts * 4 (TangentZ, /127) */
    void          *indices;
    int            nsections;
    PkMeshSection *sections;
    int            nmats;
    char           mats[PK_SMESH_MAX_MATS][160];  /* pacote do MaterialInterface ("/Game/...") ou "" */
    float          bounds[7];      /* origem xyz, extensao xyz, raio */
} PkMeshData;

/* Le o export StaticMesh 'ei'. 0 ok, <0 erro (logado). */
int  pk_smesh_parse(const PkSchema *s, const PkZenPackage *pkg, uint32_t ei, PkMeshData *out);
/* Acha o export de classe StaticMesh e le. */
int  pk_smesh_parse_pkg(const PkSchema *s, const PkZenPackage *pkg, PkMeshData *out);
void pk_smesh_free(PkMeshData *m);

/* "/Game/X/Y" -> "PUKEY_GODDESS_SHOT_TRICK/Content/X/Y.uasset" */
void pk_game_path_to_ios(const char *game_path, char *out, size_t cap);

#endif /* PK_SMESH_H */
