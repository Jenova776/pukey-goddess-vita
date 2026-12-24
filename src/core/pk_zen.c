#include "pk_zen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ZEN_SUMMARY_SIZE 0x3C
#define EXPORT_ENTRY_SIZE 72

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t rd64(const uint8_t *p) { return (uint64_t)rd32(p) | (uint64_t)rd32(p + 4) << 32; }

/* Name batch (name map e ImportedPackageNames): u32 n, u32 bytes, u64 hashver, u64 hash[n], i16 BE len[n] (<0 =
 * UTF-16: bit 15 + 15 bits de tamanho), strings. UTF-16 vira UTF-8 (ate 3 bytes por unidade). Retorna o offset depois das strings ou 0. */
static size_t parse_name_batch(const uint8_t *b, size_t o, size_t limit, char ***out, uint32_t *count) {
    *out = NULL;
    *count = 0;
    if (o + 4 > limit) return 0;
    if (rd32(b + o) == 0) return o + 4;   /* batch vazio: so o u32 0 */
    if (o + 16 > limit) return 0;
    uint32_t n = rd32(b + o), nbytes = rd32(b + o + 4);
    o += 8 + 8 + (size_t)n * 8;
    if (o + (size_t)n * 2 > limit) return 0;
    const uint8_t *lens = b + o;
    o += (size_t)n * 2;
    char *pool = (char *)malloc((size_t)nbytes * 2 + n + 1);
    char **names = (char **)malloc(sizeof(char *) * (n ? n : 1));
    if (!pool || !names) { free(pool); free(names); return 0; }
    pool[0] = 0;
    names[0] = pool;
    size_t pp = 0;
    for (uint32_t i = 0; i < n; i++) {
        /* FSerializedNameHeader: bit 15 = UTF-16, 15 bits = tamanho em caracteres */
        uint16_t hv = (uint16_t)(lens[2 * i] << 8 | lens[2 * i + 1]);
        int32_t ln = (hv & 0x8000) ? -(int32_t)(hv & 0x7FFF) : (int32_t)hv;
        names[i] = pool + pp;
        if (ln >= 0) {
            if (o + (size_t)ln > limit) goto fail;
            memcpy(pool + pp, b + o, (size_t)ln);
            pp += (size_t)ln;
            o += (size_t)ln;
        } else {
            size_t cnt = (size_t)(-ln);
            if (o + cnt * 2 > limit) goto fail;
            for (size_t k = 0; k < cnt; k++) {
                uint32_t c = (uint32_t)b[o + 2 * k] | (uint32_t)b[o + 2 * k + 1] << 8;
                if (c < 0x80) pool[pp++] = (char)c;
                else if (c < 0x800) { pool[pp++] = (char)(0xC0 | c >> 6); pool[pp++] = (char)(0x80 | (c & 0x3F)); }
                else { pool[pp++] = (char)(0xE0 | c >> 12); pool[pp++] = (char)(0x80 | ((c >> 6) & 0x3F)); pool[pp++] = (char)(0x80 | (c & 0x3F)); }
            }
            o += cnt * 2;
        }
        pool[pp++] = 0;
    }
    *out = names;
    *count = n;
    return o;
fail:
    free(pool);
    free(names);
    return 0;
}

static void free_names(char **names) {
    if (names) free(names[0]);   /* names[0] = inicio do pool */
    free(names);
}

static int parse(PkZenPackage *pkg, const uint8_t *b, size_t size, int partial);

/* sem estado global: a thread de leitura adiantada tambem chama */
int pk_zen_parse_partial(PkZenPackage *pkg, const uint8_t *b, size_t size) { return parse(pkg, b, size, 1); }
int pk_zen_parse(PkZenPackage *pkg, const uint8_t *b, size_t size) { return parse(pkg, b, size, 0); }

static int parse(PkZenPackage *pkg, const uint8_t *b, size_t size, int partial) {
    memset(pkg, 0, sizeof(*pkg));
    if (size < ZEN_SUMMARY_SIZE) return -1;
    pkg->data = b;
    pkg->size = size;
    if (rd32(b + 0) != 0) return -2;  /* bHasVersioningInfo: nao aparece em pacotes cozidos deste jogo */
    pkg->header_size = rd32(b + 4);
    pkg->package_name = rd32(b + 8);
    pkg->package_flags = rd32(b + 16);
    pkg->cooked_header_size = rd32(b + 20);
    uint32_t off_imports = rd32(b + 28), off_exports = rd32(b + 32), off_imp_names = rd32(b + 48);
    uint32_t off_cell_imp = rd32(b + 52);
    if (pkg->header_size > size || off_imports > off_exports || off_exports > off_cell_imp || off_cell_imp > pkg->header_size)
        return -3;

    /* name map */
    size_t o = parse_name_batch(b, ZEN_SUMMARY_SIZE, pkg->header_size, &pkg->names, &pkg->name_count);
    if (!o) return -6;

    /* i64 PadSize + pad, i64 BulkDataMapSize, entradas de 32 bytes */
    if (o + 8 > pkg->header_size) return -7;
    o += 8 + (size_t)rd64(b + o);
    if (o + 8 > pkg->header_size) return -7;
    uint64_t bulk_bytes = rd64(b + o);
    o += 8;
    if (o + bulk_bytes > pkg->header_size) return -7;
    pkg->bulk_count = (uint32_t)(bulk_bytes / 32);
    pkg->bulk = (PkBulkEntry *)calloc(pkg->bulk_count ? pkg->bulk_count : 1, sizeof(PkBulkEntry));
    for (uint32_t i = 0; i < pkg->bulk_count; i++) {
        const uint8_t *e = b + o + 32 * i;
        pkg->bulk[i].offset = (int64_t)rd64(e);
        pkg->bulk[i].dup_offset = (int64_t)rd64(e + 8);
        pkg->bulk[i].size = (int64_t)rd64(e + 16);
        pkg->bulk[i].flags = rd32(e + 24);
    }

    uint32_t off_hashes = rd32(b + 24);
    if (off_hashes <= off_imports && off_imports <= pkg->header_size) {
        pkg->imp_hashes = b + off_hashes;
        pkg->imp_hash_count = (off_imports - off_hashes) / 8;
    }
    pkg->import_count = (off_exports - off_imports) / 8;
    pkg->imports = (uint64_t *)calloc(pkg->import_count ? pkg->import_count : 1, 8);
    for (uint32_t i = 0; i < pkg->import_count; i++) pkg->imports[i] = rd64(b + off_imports + 8 * i);

    pkg->export_count = (off_cell_imp - off_exports) / EXPORT_ENTRY_SIZE;
    pkg->exports = (PkZenExport *)calloc(pkg->export_count ? pkg->export_count : 1, sizeof(PkZenExport));
    for (uint32_t i = 0; i < pkg->export_count; i++) {
        const uint8_t *e = b + off_exports + EXPORT_ENTRY_SIZE * i;
        PkZenExport *x = &pkg->exports[i];
        x->serial_offset = rd64(e);
        x->serial_size = rd64(e + 8);
        x->name = rd32(e + 16);
        x->name_num = rd32(e + 20);
        x->outer = rd64(e + 24);
        x->class_index = rd64(e + 32);
        x->super_index = rd64(e + 40);
        x->template_index = rd64(e + 48);
        x->public_hash = rd64(e + 56);
        x->object_flags = rd32(e + 64);
        if (!partial && pkg->header_size + x->serial_offset + x->serial_size > size) return -8;
    }

    /* ImportedPackageNames: name batch + u32 numero[n] (numero k>0 -> sufixo _{k-1}) */
    if (off_imp_names && off_imp_names < pkg->header_size) {
        size_t e = parse_name_batch(b, off_imp_names, pkg->header_size, &pkg->imp_pkgs, &pkg->imp_pkg_count);
        if (!e || e + 4u * pkg->imp_pkg_count > pkg->header_size) return -9;
        if (!pkg->imp_pkg_count) return 0;
        pkg->imp_pkg_nums = (uint32_t *)malloc(4u * (pkg->imp_pkg_count ? pkg->imp_pkg_count : 1));
        for (uint32_t i = 0; i < pkg->imp_pkg_count; i++) pkg->imp_pkg_nums[i] = rd32(b + e + 4 * i);
    }
    return 0;
}

int pk_zen_import_package(const PkZenPackage *pkg, int32_t pkg_index, char *out, size_t cap) {
    if (pkg_index >= 0 || (uint32_t)(-pkg_index - 1) >= pkg->import_count) return -1;
    uint64_t v = pkg->imports[-pkg_index - 1];
    if (v >> 62 != 2) return -2;   /* so PackageImport */
    uint32_t pi = (uint32_t)(v >> 32) & 0x3FFFFFFFu;
    if (pi >= pkg->imp_pkg_count) return -3;
    uint32_t num = pkg->imp_pkg_nums[pi];
    if (num) snprintf(out, cap, "%s_%u", pkg->imp_pkgs[pi], num - 1);
    else snprintf(out, cap, "%s", pkg->imp_pkgs[pi]);
    return 0;
}

int pk_zen_resolve_object(const PkZenPackage *pkg, uint64_t v, char *out, size_t cap, uint64_t *hash) {
    if (v >> 62 != 2) return -1;
    uint32_t pi = (uint32_t)(v >> 32) & 0x3FFFFFFFu, hi = (uint32_t)v;
    if (pi >= pkg->imp_pkg_count || hi >= pkg->imp_hash_count) return -2;
    uint32_t num = pkg->imp_pkg_nums ? pkg->imp_pkg_nums[pi] : 0;
    if (num) snprintf(out, cap, "%s_%u", pkg->imp_pkgs[pi], num - 1);
    else snprintf(out, cap, "%s", pkg->imp_pkgs[pi]);
    *hash = rd64(pkg->imp_hashes + 8 * (size_t)hi);
    return 0;
}

int pk_zen_find_public(const PkZenPackage *pkg, uint64_t hash) {
    for (uint32_t e = 0; e < pkg->export_count; e++)
        if (pkg->exports[e].public_hash == hash) return (int)e;
    return -1;
}

void pk_zen_free(PkZenPackage *pkg) {
    free_names(pkg->names);
    free_names(pkg->imp_pkgs);
    free(pkg->imp_pkg_nums);
    free(pkg->bulk);
    free(pkg->imports);
    free(pkg->exports);
    memset(pkg, 0, sizeof(*pkg));
}

/* O FTexturePlatformData vem depois das propriedades nao versionadas (que nao sabemos pular sem o schema).
 * Ancora: a FString do formato de pixel ("PF_...") precedida de SizeX, SizeY, PackedData.
 * A estrutura depois dela e validada ate o fim (payload inline bate com o bulk map, sobra so o FName None). */
int pk_zen_texture_info(const PkZenPackage *pkg, uint32_t ei, PkTexInfo *t) {
    memset(t, 0, sizeof(*t));
    if (ei >= pkg->export_count) return -1;
    const uint8_t *b = pkg->data;
    size_t start = pkg->header_size + (size_t)pkg->exports[ei].serial_offset;
    size_t end = start + (size_t)pkg->exports[ei].serial_size;
    if (end > pkg->size) end = pkg->size;   /* pacote lido so no comeco (pk_zen_parse_partial): t->w/h ja saem certos */
    size_t p;
    int32_t ln = 0;
    for (p = start + 16; p + 3 <= end; p++) {
        if (b[p] != 'P' || b[p + 1] != 'F' || b[p + 2] != '_') continue;
        ln = (int32_t)rd32(b + p - 4);
        if (ln > 4 && ln < 32 && p + (size_t)ln <= end && b[p + ln - 1] == 0) break;
    }
    if (p + 3 > end) return -2;
    t->w = (int32_t)rd32(b + p - 16);
    t->h = (int32_t)rd32(b + p - 12);
    t->packed = rd32(b + p - 8);
    memcpy(t->pixel_format, b + p, (size_t)ln);
    size_t o = p + (size_t)ln;
    if (t->packed & (1u << 30)) o += 8;  /* FOptTexturePlatformData: ExtData, NumMipsInTail */
    if (o + 8 > end) return -3;
    t->first_mip = (int32_t)rd32(b + o);
    t->mip_count = (int32_t)rd32(b + o + 4);
    o += 8;
    if (t->mip_count < 0 || t->mip_count > PK_TEX_MAX_MIPS) return -4;
    for (int m = 0; m < t->mip_count; m++) {
        PkTexMip *mp = &t->mips[m];
        if (o + 4 > end) return -5;
        mp->bulk_index = rd32(b + o);
        o += 4;
        if (mp->bulk_index >= pkg->bulk_count) return -6;
        const PkBulkEntry *be = &pkg->bulk[mp->bulk_index];
        mp->size = be->size;
        if (be->flags & (PK_BULK_SEPARATE_FILE | PK_BULK_OPTIONAL)) {
            mp->inline_offset = -1;
            mp->bulk_offset = be->offset;
        } else {
            /* offset relativo ao inicio do export (textura que nao e o export 0, ex. Texture2DArray depois do
             * BCS_TextureArrayFrameMap); nos pacotes com a textura no export 0 da no mesmo */
            mp->inline_offset = (int64_t)start + be->offset;
            mp->bulk_offset = -1;
            if ((size_t)mp->inline_offset != o) return -7;  /* layout inesperado */
            o += (size_t)be->size;
        }
        if (o + 12 > end) return -8;
        mp->w = (int32_t)rd32(b + o);
        mp->h = (int32_t)rd32(b + o + 4);
        mp->d = (int32_t)rd32(b + o + 8);
        o += 12;
    }
    if (o + 4 > end) return -9;
    t->is_virtual = (int32_t)rd32(b + o);
    return 0;
}
