#ifndef PK_TEXT_H
#define PK_TEXT_H

/* Textos do jogo: DA_LocalizeTextData_*.uasset (Bacchus/Text), todos os idiomas inline.
 * Carrega so um idioma (UTF-8). Formato em tools/text_inspect.py e no docs/FORMATS.md. */

#include <stddef.h>
#include <stdint.h>

#include "pk_iostore.h"

typedef struct {
    uint32_t count, cap;
    const char **keys;
    const char **texts;
    char       **blocks;     /* memoria das strings, um bloco por arquivo */
    uint32_t     block_count;
    uint32_t    *hash;       /* tabela aberta: indice+1, 0 = vazio */
    uint32_t     hash_size;
    char         lang[16];
} PkText;

/* lang: "pt-BR", "en", "ja"... (sem diferenciar maiusculas). 0 ok. */
int  pk_text_load(PkText *t, PkIoStore *ios, const char *lang);
void pk_text_free(PkText *t);
/* Texto da chave ou NULL. */
const char *pk_text_get(const PkText *t, const char *key);
/* modelo com "{0}" -> out com o numero; sem {0}, "modelo n" */
void pk_text_fmt1(char *out, size_t cap, const char *model, int n);
/* Troca de idioma com telas abertas: texto ja montado em 'from' -> o mesmo em 'to' (texto inteiro, modelo com {0} e numero,
 * "A : n", ou partes separadas por espaco/quebra). 1 = traduzido em out. Dois textos iguais em chaves diferentes: vale o 1o SYS_. */
int  pk_text_translate(const PkText *from, const PkText *to, const char *s, char *out, size_t cap);

#endif /* PK_TEXT_H */
