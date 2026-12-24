#ifndef PK_VIS_H
#define PK_VIS_H

/* Visibilidade por celula (sem GL): conv/vis.bin, feito no PC por "light_bake ... <saida> CELLS <light.bin> <collide.bin>"
 * (tools/pc/cells.h). Para cada celula onde a camera pode estar, os grupos de 4 triangulos que podem aparecer em qualquer direcao. O
 * pk_world junta os indices deles num buffer e desenha isso no lugar da malha inteira: mesma imagem, menos vertices e triangulos.
 *
 * Arquivo: PkVisHead; u32 inicio dos indices de cada malha do light.bin (em u16; ~0 = nao tem); u32 1a secao de cada
 * instancia (~0 = nao tem); u32 1o grupo de cada secao; u16 celula + 1 [2 andares][ny][nx]; u16 alturas validas (bits) idem;
 * indices u16 (os do light.bin, na mesma ordem); u32 inicio de cada celula; celulas: 2 bits por byte do mapa de
 * grupos (0 = 0x00, 1 = 0xFF, 2 = vem a seguir) e os bytes. Tudo alinhado a 4. */

#include <stdint.h>

#include "pk_light.h"

#define PK_VIS_MAGIC   0x53564B50u   /* "PKVS" */
#define PK_VIS_VERSION 1u            /* mudar junto com a montagem */
#define PK_VIS_GROUP   4u            /* triangulos por grupo */
#define PK_VIS_VOX     10.0f         /* lado do cubo valido (cm) */

typedef struct {
    uint32_t magic, version, light;            /* light = pk_vis_light_key do light.bin usado */
    uint32_t nmesh, ninst, nsec, ngrp, ncell, nx, ny, nidx, max_tris, bits;   /* bits = bytes das celulas */
    int32_t  x0, y0, z0[2];                    /* cubo da origem; z0 = bar, banheiro */
} PkVisHead;

typedef struct {
    PkVisHead h;
    uint8_t  *mem;                             /* o arquivo todo */
    const uint32_t *mesh, *base, *g0, *cell;
    const uint16_t *grid, *zok, *idx;
    const uint8_t  *bits;
} PkVis;

uint32_t pk_vis_light_key(const PkBakeMesh *m, uint32_t nmesh, uint32_t verts);
/* 0 ok; light = pk_vis_light_key do light.bin em uso */
int  pk_vis_load(PkVis *v, const char *path, uint32_t light, uint32_t ninst);
void pk_vis_free(PkVis *v);
/* celula da camera ou -1 (fora do que foi calculado: malha inteira) */
int  pk_vis_cell(const PkVis *v, const float eye[3]);
/* mapa de grupos da celula: (ngrp + 7) / 8 bytes, com folga de 4 */
void pk_vis_unpack(const PkVis *v, int cell, uint8_t *map);
/* copia para out os indices dos grupos visiveis da secao (n indices no total); devolve quantos indices */
uint32_t pk_vis_gather(const PkVis *v, const uint8_t *map, uint32_t sec, const uint16_t *src, uint32_t n, uint16_t *out);

#endif /* PK_VIS_H */
