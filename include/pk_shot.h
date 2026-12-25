#ifndef PK_SHOT_H
#define PK_SHOT_H
/* Foto da tela em QOI (qoiformat.org: sem perda, ~3x menor que o PPM e rapido de gravar). Sem GL.
 * px = RGBA, w x h. Devolve o tamanho em bytes ou <0; out precisa de PK_QOI_MAX(w, h) bytes. */
#include <stdint.h>
#define PK_QOI_MAX(w, h) (14u + (unsigned)(w) * (unsigned)(h) * 4u + 8u)
int pk_qoi_encode(const uint8_t *px, int w, int h, uint8_t *out);
#endif
