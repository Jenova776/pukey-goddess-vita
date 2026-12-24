#ifndef PK_ZEN_H
#define PK_ZEN_H

/* Zen package (.uasset/.umap do IoStore, UE 5.6). Formato no docs/FORMATS.md e em tools/zen_inspect.py. */

#include <stddef.h>
#include <stdint.h>

#define PK_BULK_SEPARATE_FILE 0x100u   /* payload no .ubulk */
#define PK_BULK_OPTIONAL      0x800u   /* payload no .uptnl (nao usado neste jogo ate agora) */

typedef struct {
    int64_t  offset;      /* inline: relativo a header_size; separado: offset no .ubulk */
    int64_t  dup_offset;
    int64_t  size;
    uint32_t flags;
} PkBulkEntry;

typedef struct {
    uint64_t serial_offset;   /* relativo a header_size */
    uint64_t serial_size;
    uint32_t name;            /* indice no name map */
    uint32_t name_num;        /* numero do FName (k>0 -> sufixo _{k-1}) */
    uint64_t outer, class_index, super_index, template_index, public_hash;
    uint32_t object_flags;
} PkZenExport;

typedef struct {
    const uint8_t *data;      /* buffer do .uasset (nao copiado; o chamador mantem vivo) */
    size_t         size;
    uint32_t       header_size;
    uint32_t       cooked_header_size;
    uint32_t       package_flags;
    uint32_t       name_count;
    char         **names;     /* UTF-8, um bloco so (names[0] e o inicio do bloco) */
    uint32_t       bulk_count;
    PkBulkEntry   *bulk;
    uint32_t       import_count;
    uint64_t      *imports;
    uint32_t       export_count;
    PkZenExport   *exports;
    uint32_t       package_name;
    char         **imp_pkgs;       /* ImportedPackageNames (sem o numero) */
    uint32_t      *imp_pkg_nums;
    uint32_t       imp_pkg_count;
    const uint8_t *imp_hashes;     /* ImportedPublicExportHashes (u64, dentro de data) */
    uint32_t       imp_hash_count;
} PkZenPackage;

int  pk_zen_parse(PkZenPackage *pkg, const uint8_t *data, size_t size);
/* Igual, com so o comeco do pacote (header + primeiros exports): exports alem de 'size' nao sao validados. Nao
 * thread-safe. Usar so os exports que cabem (header_size + serial_offset + serial_size <= size). */
int  pk_zen_parse_partial(PkZenPackage *pkg, const uint8_t *data, size_t size);
void pk_zen_free(PkZenPackage *pkg);

/* FPackageIndex negativo (import) -> nome do pacote importado ("/Game/..."). 0 ok, <0 nao e import de pacote. */
int  pk_zen_import_package(const PkZenPackage *pkg, int32_t pkg_index, char *out, size_t cap);

/* FPackageObjectIndex de import de pacote (imports[i] ou template_index) -> pacote + hash publico do export */
int  pk_zen_resolve_object(const PkZenPackage *pkg, uint64_t v, char *out, size_t cap, uint64_t *hash);
/* export com esse hash publico, ou -1 */
int  pk_zen_find_public(const PkZenPackage *pkg, uint64_t hash);

#define PK_ZEN_IMPORT_TYPE(v) ((unsigned)((v) >> 62))   /* 0 export, 1 script, 2 pacote, 3 nulo */

#define PK_TEX_MAX_MIPS 16

typedef struct {
    uint32_t bulk_index;
    int64_t  inline_offset;   /* >= 0: payload dentro do .uasset nesse offset absoluto; -1: no .ubulk */
    int64_t  bulk_offset;     /* offset no .ubulk (se separado) */
    int64_t  size;
    int32_t  w, h, d;
} PkTexMip;

typedef struct {
    char     pixel_format[32];   /* "PF_DXT5", "PF_BC7", ... */
    int32_t  w, h;
    uint32_t packed;             /* NumSlices | flags */
    int32_t  first_mip;
    int32_t  mip_count;
    PkTexMip mips[PK_TEX_MAX_MIPS];
    int32_t  is_virtual;
} PkTexInfo;

/* Procura o FTexturePlatformData no export ei. 0 ok, <0 nao e textura/erro. */
int pk_zen_texture_info(const PkZenPackage *pkg, uint32_t ei, PkTexInfo *out);

#endif /* PK_ZEN_H */
