#ifndef PK_OODLE_H
#define PK_OODLE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* O decodificador escreve ate PK_OODLE_SAFE_SPACE bytes alem de dst_len:
 * aloque sempre dst_len + PK_OODLE_SAFE_SPACE. */
#define PK_OODLE_SAFE_SPACE 64

/* Descomprime um stream Oodle (Kraken/Mermaid/Selkie/Leviathan) como os blocos do IoStore/pak da UE5.
 * Retorna o numero de bytes escritos (== dst_len) ou -1 em erro. LZNA/Bitknit nao suportados. */
int pk_oodle_decompress(const void *src, size_t src_len, void *dst, size_t dst_len);

#ifdef __cplusplus
}
#endif

#endif /* PK_OODLE_H */
