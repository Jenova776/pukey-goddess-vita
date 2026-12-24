#ifndef PK_LOOKDATA_H
#define PK_LOOKDATA_H

/* Tabelas de cor (LUT 4096x256) e texturas de apoio do visual por nivel (pk_look.c). Montar no Vita levava ~2,5 s por nivel;
 * o conversor grava tudo pronto em conv/look.bin ("light_bake ... <saida> LOOK"): cabecalho 12 B (magica, versao, quantidade),
 * entradas {u32 posicao, u16 w, u16 h} e os pixels em RGB (Screen: 1 canal). Sem o arquivo, monta no aparelho como antes.
 * Mudou alguma formula em pk_lookdata.c: subir a versao e regerar. */
#include <stddef.h>
#include <stdint.h>

#include "pk_iostore.h"

#define PK_LOOKDATA_VERSION 1u
enum { PK_LD_L2 = 0, PK_LD_L2_SEARCH, PK_LD_L3, PK_LD_L3_SEARCH, PK_LD_L4, PK_LD_LUTS, PK_LD_GRAIN = PK_LD_LUTS, PK_LD_SCREEN, PK_LD_BLOBS, PK_LD_COUNT };

/* RGBA (malloc) ou NULL */
uint8_t *pk_lookdata_make(PkIoStore *ios, int id, int *w, int *h);          /* dos assets do jogo */
uint8_t *pk_lookdata_load(const char *file, int id, int *w, int *h);        /* do look.bin */
int      pk_lookdata_save(const char *file, uint8_t *const px[PK_LD_COUNT], const int size[PK_LD_COUNT][2]);

/* nivel 0 da textura como esta no pacote (malloc) */
uint8_t *pk_texture_read_raw(PkIoStore *ios, const char *uasset_path, int *w, int *h, char *fmt, size_t fmt_len);

#endif /* PK_LOOKDATA_H */
