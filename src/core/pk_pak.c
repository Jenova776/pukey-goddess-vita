#include "pk_pak.h"

#include <stdlib.h>
#include <string.h>

#include "pk_oodle.h"

#ifdef __vita__
#include "pk_log.h"
#define PAK_LOG pk_logf
#define PAK_UNIMPL(feat) PK_LOG_UNIMPL(feat)
#else
#include <stdio.h>
#define PAK_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#define PAK_UNIMPL(feat) fprintf(stderr, "[UNIMPLEMENTED] %s (%s:%d)\n", (feat), __FILE__, __LINE__)
#endif

#define PAK_MAGIC 0x5A6F12E1u
#define PAK_TAIL 1024
/* FPakEntry serializado antes dos dados: Offset, Size, USize (3x i64), Method u32, Hash[20], bEncrypted u8, BlockSize u32
 * (+ u32 NumBlocks + 16 B por bloco se comprimido) */
#define PAK_ENTRY_HDR 53

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t rd64(const uint8_t *p) { return (uint64_t)rd32(p) | (uint64_t)rd32(p + 4) << 32; }

typedef struct { const uint8_t *p, *end; int err; } Rd;
static uint32_t r32(Rd *r) { if (r->end - r->p < 4) { r->err = 1; return 0; } uint32_t v = rd32(r->p); r->p += 4; return v; }
static uint64_t r64(Rd *r) { if (r->end - r->p < 8) { r->err = 1; return 0; } uint64_t v = rd64(r->p); r->p += 8; return v; }
static void rskip(Rd *r, size_t n) { if ((size_t)(r->end - r->p) < n) { r->err = 1; return; } r->p += n; }
/* FString; nomes do pak v12 vem sem NUL. UTF-16 nao suportado aqui (nao aparece neste jogo). */
static const char *rstr(Rd *r, uint32_t *len) {
    int32_t n = (int32_t)r32(r);
    *len = 0;
    if (n == 0) return "";
    if (n < 0 || r->end - r->p < n) { r->err = 1; return ""; }
    const char *s = (const char *)r->p;
    r->p += n;
    *len = (uint32_t)n;
    while (*len && s[*len - 1] == 0) (*len)--;
    return s;
}

int pk_pak_open(PkPak *pak, const char *path) {
    memset(pak, 0, sizeof(*pak));
    pak->f = pk_file_open(path);
    if (!pak->f) { PAK_LOG("[PAK] nao abriu %s", path); return -1; }
    int64_t size = pk_file_size(pak->f);
    uint8_t tail[PAK_TAIL];
    if (size < PAK_TAIL || pk_file_read_at(pak->f, size - PAK_TAIL, tail, PAK_TAIL) != 0) goto fail;
    int pos = -1;
    for (int i = PAK_TAIL - 44; i >= 17; i--)
        if (rd32(tail + i) == PAK_MAGIC) { pos = i; break; }
    if (pos < 0) { PAK_LOG("[PAK] magic nao encontrado"); goto fail; }
    if (tail[pos - 1]) { PAK_UNIMPL("pak com indice criptografado"); goto fail; }
    pak->version = rd32(tail + pos + 4);
    int64_t idx_off = (int64_t)rd64(tail + pos + 8), idx_size = (int64_t)rd64(tail + pos + 16);
    strcpy(pak->methods[0], "None");
    for (int i = 0; i < 4 && pos + 44 + 32 * (i + 1) <= PAK_TAIL; i++) {
        memcpy(pak->methods[i + 1], tail + pos + 44 + 32 * i, 31);
        pak->methods[i + 1][31] = 0;
    }
    if (pak->version < 11) PAK_LOG("[PAK] aviso: versao %u (testado so com 12)", pak->version);
    if (idx_off < 0 || idx_size <= 0 || idx_off + idx_size > size || idx_size > (64 << 20)) goto fail;

    uint8_t *idx = (uint8_t *)malloc((size_t)idx_size);
    uint8_t *fdi = NULL;
    if (!idx || pk_file_read_at(pak->f, idx_off, idx, (size_t)idx_size) != 0) { free(idx); goto fail; }
    Rd r = { idx, idx + idx_size, 0 };
    uint32_t ml;
    rstr(&r, &ml);                       /* mount point "../../../" (removido dos caminhos) */
    uint32_t count = r32(&r);
    r64(&r);                             /* path hash seed */
    if (r32(&r)) { r64(&r); r64(&r); rskip(&r, 20); }
    if (!r32(&r)) { PAK_UNIMPL("pak sem full directory index"); free(idx); goto fail; }
    int64_t fdi_off = (int64_t)r64(&r), fdi_size = (int64_t)r64(&r);
    rskip(&r, 20);
    uint32_t enc_size = r32(&r);
    const uint8_t *enc = r.p;
    rskip(&r, enc_size);
    if (r.err || fdi_off < 0 || fdi_off + fdi_size > size || fdi_size > (64 << 20)) { free(idx); goto fail; }
    fdi = (uint8_t *)malloc((size_t)fdi_size);
    if (!fdi || pk_file_read_at(pak->f, fdi_off, fdi, (size_t)fdi_size) != 0) { free(idx); free(fdi); goto fail; }

    pak->entries = (PkPakEntry *)calloc(count ? count : 1, sizeof(PkPakEntry));
    size_t pool_cap = (size_t)fdi_size * 2 + 64, pool_used = 0;
    pak->pool = (char *)malloc(pool_cap);
    uint32_t bs_cap = 1024;
    pak->block_sizes = (uint32_t *)malloc(bs_cap * 4);

    Rd d = { fdi, fdi + fdi_size, 0 };
    uint32_t ndirs = r32(&d);
    for (uint32_t di = 0; di < ndirs && !d.err; di++) {
        uint32_t dl;
        const char *dir = rstr(&d, &dl);
        uint32_t nf = r32(&d);
        for (uint32_t fi = 0; fi < nf && !d.err; fi++) {
            uint32_t fl;
            const char *fn = rstr(&d, &fl);
            int32_t eo = (int32_t)r32(&d);
            if (pak->count >= count) { d.err = 1; break; }
            if (eo < 0 || (uint32_t)eo >= enc_size) { PAK_UNIMPL("pak: entrada nao codificada"); continue; }
            /* caminho: dir ("/" na raiz) + nome */
            const char *ds = dir; uint32_t dsl = dl;
            if (dsl && ds[0] == '/') { ds++; dsl--; }
            if (pool_used + dsl + fl + 1 > pool_cap) {
                /* caminhos guardados como offsets ate o fim, entao realloc e seguro */
                pool_cap = (pool_cap + dsl + fl + 1) * 2;
                char *np = (char *)realloc(pak->pool, pool_cap);
                if (!np) { d.err = 1; break; }
                pak->pool = np;
            }
            PkPakEntry *e = &pak->entries[pak->count++];
            e->path = (const char *)(uintptr_t)pool_used;
            memcpy(pak->pool + pool_used, ds, dsl);
            memcpy(pak->pool + pool_used + dsl, fn, fl);
            pool_used += dsl + fl;
            pak->pool[pool_used++] = 0;

            /* FPakEntry codificado (bitfield) */
            Rd er = { enc + eo, enc + enc_size, 0 };
            uint32_t v = r32(&er);
            uint32_t bsz = v & 0x3F;
            e->block_size = bsz == 0x3F ? r32(&er) : bsz << 11;
            e->method = (v >> 23) & 0x3F;
            e->offset = (v & (1u << 31)) ? (int64_t)r32(&er) : (int64_t)r64(&er);
            e->size = (v & (1u << 30)) ? (int64_t)r32(&er) : (int64_t)r64(&er);
            e->csize = e->method ? ((v & (1u << 29)) ? (int64_t)r32(&er) : (int64_t)r64(&er)) : e->size;
            if (v & (1u << 22)) PAK_UNIMPL("pak: entrada criptografada");
            e->block_count = (v >> 6) & 0xFFFF;
            /* o bitfield guarda BlockSize>>11 (perde os bits baixos): com 1 bloco, o bloco e o arquivo inteiro */
            if (e->block_count == 1) e->block_size = (uint32_t)e->size;
            e->first_block = pak->block_sizes_count;
            if (e->method && e->block_count) {
                if (pak->block_sizes_count + e->block_count > bs_cap) {
                    while (pak->block_sizes_count + e->block_count > bs_cap) bs_cap *= 2;
                    pak->block_sizes = (uint32_t *)realloc(pak->block_sizes, bs_cap * 4);
                }
                for (uint32_t b = 0; b < e->block_count; b++)
                    pak->block_sizes[pak->block_sizes_count++] =
                        (e->block_count == 1 && !(v & (1u << 22))) ? (uint32_t)e->csize : r32(&er);
            }
            if (er.err) d.err = 1;
        }
    }
    free(idx);
    free(fdi);
    if (d.err) { PAK_LOG("[PAK] directory index invalido"); goto fail; }
    for (uint32_t i = 0; i < pak->count; i++) pak->entries[i].path = pak->pool + (uintptr_t)pak->entries[i].path;
    PAK_LOG("[PAK] %s: v%u %u arquivos, metodo=%s", path, pak->version, pak->count, pak->methods[1]);
    return 0;
fail:
    pk_pak_close(pak);
    return -1;
}

void pk_pak_close(PkPak *pak) {
    if (pak->f) pk_file_close(pak->f);
    free(pak->entries); free(pak->pool); free(pak->block_sizes);
    memset(pak, 0, sizeof(*pak));
}

int pk_pak_find(const PkPak *pak, const char *path) {
    for (uint32_t i = 0; i < pak->count; i++)
        if (strcmp(pak->entries[i].path, path) == 0) return (int)i;
    return -1;
}

static int64_t data_start(const PkPakEntry *e) {
    return e->offset + PAK_ENTRY_HDR + (e->method ? 4 + 16 * (int64_t)e->block_count : 0);
}

int64_t pk_pak_raw_offset(const PkPak *pak, uint32_t idx) {
    if (idx >= pak->count || pak->entries[idx].method) return -1;
    return data_start(&pak->entries[idx]);
}

int pk_pak_read(PkPak *pak, uint32_t idx, uint64_t off, void *dst_v, size_t len) {
    if (idx >= pak->count) return -1;
    const PkPakEntry *e = &pak->entries[idx];
    if (off > (uint64_t)e->size || len > (uint64_t)e->size - off) return -1;
    if (!e->method) return pk_file_read_at(pak->f, data_start(e) + (int64_t)off, dst_v, len);
    if (strcmp(pak->methods[e->method < 5 ? e->method : 0], "Oodle") != 0) {
        PAK_UNIMPL("pak: compressao diferente de Oodle");
        return -1;
    }
    uint8_t *dst = (uint8_t *)dst_v;
    uint8_t *cbuf = NULL, *ubuf = NULL;
    int rc = 0;
    int64_t cpos = data_start(e);
    for (uint32_t b = 0; b < e->block_count && len; b++) {
        uint32_t cs = pak->block_sizes[e->first_block + b];
        uint64_t bstart = (uint64_t)b * e->block_size;
        uint64_t bu = (uint64_t)e->size - bstart < e->block_size ? (uint64_t)e->size - bstart : e->block_size;
        if (off >= bstart + bu) { cpos += cs; continue; }
        if (!cbuf) {
            cbuf = (uint8_t *)malloc(e->block_size + PK_OODLE_SAFE_SPACE);
            ubuf = (uint8_t *)malloc(e->block_size + PK_OODLE_SAFE_SPACE);
            if (!cbuf || !ubuf) { rc = -1; break; }
        }
        if (cs > e->block_size + PK_OODLE_SAFE_SPACE || pk_file_read_at(pak->f, cpos, cbuf, cs) != 0) { rc = -1; break; }
        if (pk_oodle_decompress(cbuf, cs, ubuf, (size_t)bu) != (int)bu) {
            PAK_LOG("[PAK] Oodle falhou: %s bloco %u", e->path, b);
            rc = -2;
            break;
        }
        size_t in = (size_t)(off - bstart);
        size_t take = (size_t)bu - in;
        if (take > len) take = len;
        memcpy(dst, ubuf + in, take);
        dst += take; off += take; len -= take;
        cpos += cs;
    }
    free(cbuf);
    free(ubuf);
    return rc;
}

int pk_pak_read_all(PkPak *pak, uint32_t idx, uint8_t **out, size_t *out_size) {
    if (idx >= pak->count) return -1;
    size_t n = (size_t)pak->entries[idx].size;
    uint8_t *buf = (uint8_t *)malloc(n + 1);
    if (!buf) return -1;
    int rc = pk_pak_read(pak, idx, 0, buf, n);
    if (rc != 0) { free(buf); return rc; }
    buf[n] = 0;
    *out = buf;
    *out_size = n;
    return 0;
}
