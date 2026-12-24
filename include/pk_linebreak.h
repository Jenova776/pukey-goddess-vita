#ifndef PK_LINEBREAK_H
#define PK_LINEBREAK_H

/* Pontos de quebra de linha do texto da UI (sem GL). O Slate usa o iterador de linha da ICU; as regras daqui sao
 * conferidas contra ela, texto por texto, por tools/linebreak_check.py. */

#include <stddef.h>

/* Bytes do proximo trecho inquebravel a partir de s, com os espacos que o seguem; *vis = sem esses espacos. */
size_t pk_lb_segment(const char *s, size_t *vis);
/* Lista de palavras tailandesas (toma posse do malloc; NULL = nenhuma): ordenada por byte, uma por linha. */
void   pk_lb_set_thai_words(char *words);

#endif /* PK_LINEBREAK_H */
