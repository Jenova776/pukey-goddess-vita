#ifndef PK_FILE_H
#define PK_FILE_H

/* Leitura aleatoria de arquivos grandes (>4 GB ok). Vita: sceIo 64-bit; PC (testes): stdio 64-bit. */

#include <stddef.h>
#include <stdint.h>

typedef struct PkFile PkFile;

PkFile  *pk_file_open(const char *path);
int64_t  pk_file_size(PkFile *f);
/* Le exatamente len bytes em off. Retorna 0 ou -1. */
int      pk_file_read_at(PkFile *f, int64_t off, void *dst, size_t len);
void     pk_file_close(PkFile *f);
/* Grava 'path' inteiro sem nunca deixa-lo pela metade: <path>.tmp, confere relendo, guarda o anterior como <path><keep_ext> (NULL = nao guarda) e
 * troca. 0 ok; -1 nao abriu, -2 escrita curta (cartao cheio), -3 releitura diferente (o arquivo de antes continua); -4 nao renomeou. */
int      pk_file_replace(const char *path, const void *data, size_t len, const char *keep_ext);
#ifdef __vita__
unsigned pk_file_errors(void);   /* leituras que falharam ate agora (cada uma e tentada mais 3 vezes, reabrindo o arquivo) */
#endif

#endif /* PK_FILE_H */
