#ifndef PK_IOSTORE_H
#define PK_IOSTORE_H

/* Leitor de container IoStore da UE5 (.utoc + .ucas), TOC versao 8, sem criptografia.
 * Formato documentado no docs/FORMATS.md. */

#include <stddef.h>
#include <stdint.h>

#include "pk_file.h"

typedef struct {
    uint64_t id;          /* FIoChunkId: 8 bytes de id */
    uint16_t index;
    uint8_t  type;        /* EIoChunkType: 1=ExportBundleData(.uasset/.umap) 2=BulkData(.ubulk) ... */
    uint8_t  pad;
    uint64_t offset;      /* no espaco descomprimido do container */
    uint64_t length;
} PkIosChunk;

typedef struct {
    uint64_t offset;      /* no .ucas */
    uint32_t csize;
    uint32_t usize;
    uint8_t  method;      /* 0 = sem compressao, 1.. = indice em method_names */
} PkIosBlock;

typedef struct {
    const char *path;     /* sem o mount point "../../../", ex.: PUKEY_GODDESS_SHOT_TRICK/Content/... */
    uint32_t    toc_index;
} PkIosFile;

typedef struct {
    PkFile     *ucas;
    uint32_t    version;
    uint32_t    block_size;
    uint32_t    chunk_count;
    uint32_t    block_count;
    uint32_t    file_count;
    uint32_t   *hash;          /* caminho -> indice em files + 1 (enderecamento aberto) */
    uint32_t    hash_cap;      /* potencia de 2 */
    PkIosChunk *chunks;
    PkIosBlock *blocks;
    PkIosFile  *files;
    char       *string_pool;
    char        method_names[4][32];
    uint32_t    method_count;
} PkIoStore;

int  pk_ios_open(PkIoStore *ios, const char *utoc_path);
void pk_ios_close(PkIoStore *ios);

/* Indice do TOC para um caminho (comparacao exata, sem mount point) ou -1. */
int  pk_ios_find(const PkIoStore *ios, const char *path);

/* Le [off, off+len) de um chunk, descomprimindo os blocos necessarios. 0 ou <0 em erro.
 * Pode ser chamada de varias threads ao mesmo tempo (no Vita; no PC o stdio e compartilhado). */
int  pk_ios_read(PkIoStore *ios, uint32_t toc_index, uint64_t off, void *dst, size_t len);

/* Le o chunk inteiro em buffer novo (malloc). 0 ou <0. */
int  pk_ios_read_all(PkIoStore *ios, uint32_t toc_index, uint8_t **out, size_t *out_size);

#endif /* PK_IOSTORE_H */
