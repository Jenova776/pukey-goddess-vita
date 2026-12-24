#ifndef PK_UIMASK_H
#define PK_UIMASK_H

/* Partes nao transparentes das texturas da interface (sem GL). Uma moldura ou a mao do jogador ocupa a tela toda, mas na maior
 * parte com alfa 0 (ou o verde do chroma key), e a GPU paga cada pixel. conv/uimask.bin (ui_test ... UIMASK) traz, por textura,
 * ate PK_UIMASK_MAX retangulos sem sobreposicao que cobrem todo pixel visivel, ja com a borda do filtro bilinear nos niveis
 * de mip 0 a 2; o pk_uiw desenha so eles. Fora dos retangulos o resultado e identico (alfa 0). Sem o arquivo: quad inteiro.
 * Regerar se mudar o lado das texturas da UI (1024, fatias 960), o pk_dxt ou o limite do chroma key (0,25). */

#include <stdint.h>

#define PK_UIMASK_MAGIC   0x4D554B50u   /* "PKUM" */
#define PK_UIMASK_VERSION 1u
#define PK_UIMASK_MAX     16
#define PK_UIMASK_ONE     16384.0f      /* 1,0 em UV */

typedef struct { uint16_t u0, v0, u1, v1, opaque, pad; } PkUiRect;   /* opaque = alfa 255 em toda a area (menos chroma) */
typedef struct { uint32_t hash; uint16_t first, n; } PkUiMask;       /* hash = pk_light_hash(recurso do brush); n = 0: textura vazia */
/* arquivo: u32 magica, versao, nmask, nrect; PkUiMask[] em ordem de hash; PkUiRect[] */

int  pk_uimask_open(const char *path);          /* n de texturas ou <0 */
void pk_uimask_close(void);
void pk_uimask_enable(int on);                  /* medicao: 0 = quads inteiros */
const PkUiMask *pk_uimask_find(const char *res);   /* NULL = fora da tabela */
const PkUiRect *pk_uimask_rects(const PkUiMask *m);
int  pk_uimask_on(void);

#endif /* PK_UIMASK_H */
