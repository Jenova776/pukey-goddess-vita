#ifndef PK_VISDRAW_H
#define PK_VISDRAW_H

/* Lado GL da visibilidade por celula (pk_vis.h): junta os indices visiveis da celula da camera num buffer, secao por secao, na 1a vez
 * em que cada uma e desenhada. Guarda as ultimas celulas; se todas ainda podem estar em uso pela GPU, o quadro usa a malha inteira. */
#include <stdint.h>

#include "pk_light.h"

typedef struct PkVisDraw PkVisDraw;

PkVisDraw *pk_visdraw_create(const char *path, const PkBakeMesh *bm, uint32_t nmesh, uint32_t verts, uint32_t ninst);
void pk_visdraw_free(PkVisDraw *v);
/* inicio do quadro; 1 = ha lista para esta posicao da camera */
int  pk_visdraw_frame(PkVisDraw *v, const float eye[3]);
/* secao da instancia (indice na cena) feita da malha 'mesh' do light.bin: 1 = usar o buffer *ibo a partir de *first (em indices), *n
 * indices (0 = nada a desenhar); 0 = malha inteira */
int  pk_visdraw_section(PkVisDraw *v, int inst, int mesh, int sec, uint32_t first_index, uint32_t nidx, unsigned *ibo, uint32_t *first, uint32_t *n);

#endif /* PK_VISDRAW_H */
