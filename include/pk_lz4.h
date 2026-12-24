#ifndef PK_LZ4_H
#define PK_LZ4_H

/* LZ4 (formato de bloco, https://github.com/lz4/lz4/blob/dev/doc/lz4_Block_format.md), escrito aqui para as texturas de conv/texlz.bin:
 * quadro da Fam e quadrinho sao quase todos transparentes ou lisos (1080p: 2 MB -> ~150 KB) e o cartao do Vita le ~13 MB/s. */

#include <stddef.h>
#include <stdint.h>

/* 0 = saiu exatamente dn bytes; <0 = dado invalido (nunca escreve fora de dst nem le fora de src) */
int    pk_lz4_decode(const uint8_t *src, size_t sn, uint8_t *dst, size_t dn);
/* conversor do PC: procura longa. Devolve o tamanho ou 0 se nao coube em cap */
size_t pk_lz4_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap);

#endif /* PK_LZ4_H */
