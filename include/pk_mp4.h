#ifndef PK_MP4_H
#define PK_MP4_H

/* Leitor de MP4 pequeno (so a trilha de video H.264), sem dependencia de GL/sceIo: devolve o fluxo Annex B pronto para o
 * sceAvcdec (SPS/PPS do avcC antes do 1o quadro). ISO/IEC 14496-12 (caixas) e 14496-15 (avcC). */

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t  *es;         /* Annex B de todos os quadros, em sequencia */
    uint32_t *off;        /* n + 1 posicoes em es (quadro i = off[i]..off[i + 1]) */
    int       n;          /* quadros */
    float     frame_s;    /* duracao de um quadro (os videos convertidos tem taxa fixa) */
    int       w, h;       /* tamanho codificado (multiplo de 16), do SPS */
    int       refs;       /* max_num_ref_frames do SPS */
    int       reorder;    /* 1 = ha quadros B (caixa ctts): a saida atrasa em relacao a entrada */
} PkMp4;

/* d = arquivo inteiro na memoria (nao e guardado). 0 ou < 0. */
int  pk_mp4_parse(PkMp4 *m, const uint8_t *d, size_t len);
void pk_mp4_free(PkMp4 *m);

#endif /* PK_MP4_H */
