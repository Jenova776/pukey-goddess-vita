#ifndef PK_COLLIDE_H
#define PK_COLLIDE_H

/* Colisao do cenario para o jogador (sem GL, testavel no PC).
 * Fonte = BodySetup de cada StaticMesh da cena (como a CharacterMovement da UE, que usa a colisao "simples"):
 *  - CollisionTraceFlag 3 (UseComplexAsSimple): triangulos do proprio mesh (LOD lido pelo pk_smesh);
 *  - senao AggGeom: ConvexElems (IndexData; sem indices = caixa dos vertices), BoxElems, SphylElems e SphereElems
 *    (estes dois aproximados por caixa);
 *  - perfil NoCollision/Overlap* (do componente ou do DefaultInstance do BodySetup) = nao bloqueia.
 * Tudo vira triangulos no mundo numa grade 2D (xy). */

#include <stdint.h>

#include "pk_iostore.h"
#include "pk_scene.h"
#include "pk_uprops.h"

typedef struct PkCollide PkCollide;

PkCollide *pk_collide_build(PkIoStore *ios, const PkSchema *s, const PkScene *sc);
void       pk_collide_free(PkCollide *c);

/* Colisao ja montada (collide.bin do conversor: light_bake ... <saida> COLLIDE): montar no Vita leva 6,5 s. Cabecalho de 40 B: "PKCL",
 * versao, chave da cena (meshes, perfis e niveis), triangulos, celulas x e y, referencias, bytes por triangulo, origem x e y; depois
 * os triangulos, o inicio das celulas e as referencias. load: NULL = nao existe ou e de outra cena (monta na hora). */
#define PK_COLLIDE_VERSION 1u   /* mudar quando mudar a montagem */
int        pk_collide_save(const PkCollide *c, const PkScene *sc, const char *path);
PkCollide *pk_collide_load(const char *path, const PkScene *sc);
int        pk_collide_equal(const PkCollide *a, const PkCollide *b);

/* niveis (indice em PkScene.levels) que colidem; bit i = nivel i. Padrao: todos. */
void pk_collide_set_levels(PkCollide *c, uint32_t mask);

/* Chao: superficie mais alta em (x, y) com z em [zmin, zmax] e normal.z >= min_nz. 1 se achou (*z, *nz). */
int pk_collide_floor(const PkCollide *c, float x, float y, float zmin, float zmax, float min_nz, float *z, float *nz);

/* Esfera (centro p, raio r) contra os triangulos: empurra p para fora so no plano xy, ignorando superficies com
 * |normal.z| >= skip_nz (chao/teto). Retorna quantos contatos. */
int pk_collide_push_xy(const PkCollide *c, float p[3], float r, float skip_nz);

/* Caixa extra alinhada aos eixos, so para o jogador (InvisibleWall: nao entra no trace de linha). lo NULL = tira. */
void pk_collide_set_box(PkCollide *c, const float lo[3], const float hi[3]);

/* Segmento a -> b: 1 se algum triangulo fica no caminho (trace de linha). */
int pk_collide_segment(const PkCollide *c, const float a[3], const float b[3]);

/* estatisticas */
void pk_collide_bounds(const PkCollide *c, float lo[3], float hi[3]);
int pk_collide_tris(const PkCollide *c);

#endif /* PK_COLLIDE_H */
