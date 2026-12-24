#ifndef PK_DXT_H
#define PK_DXT_H
/* Reducao de texturas DXT1/DXT5 sem mips menores (sem GL, testavel no PC): decodifica k x k texels por texel de saida,
 * tira a media (cor ponderada pelo alfa no DXT5, para a borda nao puxar a cor dos texels transparentes) e recodifica.
 * Substitui a antiga "amostragem de blocos" (copiava 1 bloco 4x4 a cada k), que deixava as imagens quadriculadas. */
#include <stddef.h>
#include <stdint.h>

/* rgba[16][4] de um bloco (8 B no DXT1, 16 B no DXT5). DXT1: modo de 3 cores como RGB, alfa 255 (igual ao Vita). */
void pk_dxt_decode_block(const uint8_t *src, int dxt1, uint8_t rgba[16][4]);
void pk_dxt_encode_block(const uint8_t rgba[16][4], int dxt1, uint8_t *dst);

/* menor potencia de 2 que faz w/k e h/k caberem em max_dim */
int  pk_dxt_reduce_factor(int w, int h, int max_dim);
/* w x h -> (*nw) x (*nh) (multiplos de 4, w/k arredondado para baixo). NULL sem memoria; senao liberar com free(). */
uint8_t *pk_dxt_reduce(const uint8_t *src, int w, int h, int dxt1, int k, int *nw, int *nh, size_t *size);

/* BGRA8 -> RGBA8 por media de caixa k x k (k inteiro, o menor que faz caber em max_dim). NULL sem memoria; liberar com free(). */
uint8_t *pk_bgra_reduce(const uint8_t *src, int w, int h, int max_dim, int *nw, int *nh);

#endif
