#ifndef PK_BINKA_H
#define PK_BINKA_H

/* Decodificador Bink Audio (variante DCT, "Bink Audio 2", usada pelo UEBA da UE5).
 * Derivado do libavcodec/binkaudio.c do FFmpeg:
 *   Bink Audio decoder
 *   Copyright (c) 2007-2011 Peter Ross (pross@xvid.org)
 *   Copyright (c) 2009 Daniel Verkamp (daniel@drv.nu)
 *   GNU Lesser General Public License, versao 2.1 ou posterior (licenses/LGPL-2.1.txt); usado aqui sob a GPL-3 do projeto,
 * com DCT-III propria via FFT. Validado amostra a amostra contra o ffmpeg (tools/pc/binka_test.c). */

#include <stdint.h>

#define PK_BINKA_MAX_CH    2
#define PK_BINKA_MAX_FRAME 2048

typedef struct {
    int      channels;
    int      rate;
    int      frame_len;       /* tamanho da transformada (512/1024/2048) */
    int      overlap_len;     /* frame_len / 16 */
    int      out_len;         /* amostras por canal por bloco = frame_len - overlap_len */
    int      num_bands;
    int      first;
    float    root;
    unsigned bands[26];
    float    quant_table[96];
    float    previous[PK_BINKA_MAX_CH][PK_BINKA_MAX_FRAME / 16];
    float    coeffs[PK_BINKA_MAX_FRAME + 2];
    float    out[PK_BINKA_MAX_CH][PK_BINKA_MAX_FRAME];
    /* DCT-III via FFT complexa de frame_len pontos */
    float   *fft_re, *fft_im;  /* trabalho */
    float   *tw_cos, *tw_sin;  /* e^{+2pi i k/N}, k < N/2 */
    float   *pre_cos, *pre_sin;/* e^{i pi k/(2N)} */
    uint16_t *bitrev;
} PkBinka;

/* 0 ok, <0 erro (canais fora de 1..2, memoria). */
int  pk_binka_init(PkBinka *b, int channels, int rate);
void pk_binka_free(PkBinka *b);
/* Esquece o bloco anterior (usar ao pular/rebobinar). */
void pk_binka_reset(PkBinka *b);

/* Decodifica o payload de um quadro UEBA (sem o marcador 0x9999 nem o tamanho).
 * Um quadro pode ter mais de um bloco. Escreve float intercalado em out (capacidade em amostras por canal).
 * Retorna amostras por canal escritas, ou <0 em erro. */
int  pk_binka_decode(PkBinka *b, const uint8_t *data, int size, float *out, int max_samples);

#endif /* PK_BINKA_H */
