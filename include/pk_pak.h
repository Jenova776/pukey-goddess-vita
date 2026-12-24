#ifndef PK_PAK_H
#define PK_PAK_H

/* Leitor de .pak da UE (versao 12, indice nao criptografado, Oodle ou sem compressao). */

#include <stddef.h>
#include <stdint.h>

#include "pk_file.h"

typedef struct {
    const char *path;       /* sem mount point, ex.: PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Movie/... */
    int64_t     offset;     /* do FPakEntry repetido no arquivo */
    int64_t     size;       /* descomprimido */
    int64_t     csize;
    uint32_t    method;     /* 0 = nenhum */
    uint32_t    block_size;
    uint32_t    block_count;
    uint32_t    first_block;/* indice em PkPak.block_sizes (comprimidos) */
} PkPakEntry;

typedef struct {
    PkFile     *f;
    uint32_t    version;
    uint32_t    count;
    PkPakEntry *entries;
    char       *pool;
    uint32_t   *block_sizes;
    uint32_t    block_sizes_count;
    char        methods[5][32];  /* [0] = "None" */
} PkPak;

int  pk_pak_open(PkPak *pak, const char *path);
void pk_pak_close(PkPak *pak);
int  pk_pak_find(const PkPak *pak, const char *path);
/* Offset absoluto dos dados de uma entrada sem compressao (para streaming direto, ex.: MP4). <0 se comprimida. */
int64_t pk_pak_raw_offset(const PkPak *pak, uint32_t idx);
int  pk_pak_read(PkPak *pak, uint32_t idx, uint64_t off, void *dst, size_t len);
int  pk_pak_read_all(PkPak *pak, uint32_t idx, uint8_t **out, size_t *out_size);

#endif /* PK_PAK_H */
