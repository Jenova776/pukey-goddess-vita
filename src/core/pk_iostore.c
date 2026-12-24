#include "pk_iostore.h"
#include "pk_prefetch.h"
#ifdef __vita__
#include "pk_hitch.h"
#endif

#include <stdlib.h>
#include <string.h>

#include "pk_oodle.h"

#ifdef __vita__
#include "pk_log.h"
#define IOS_LOG pk_logf
#define IOS_UNIMPL(feat) PK_LOG_UNIMPL(feat)
#else
#include <stdio.h>
#define IOS_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#define IOS_UNIMPL(feat) fprintf(stderr, "[UNIMPLEMENTED] %s (%s:%d)\n", (feat), __FILE__, __LINE__)
#endif

#define UTOC_HEADER_SIZE 144
#define IOS_NONE 0xFFFFFFFFu

static const char UTOC_MAGIC[] = "-==--==--==--==-"; /* 16 bytes, sem o NUL */

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t rd64(const uint8_t *p) { return (uint64_t)rd32(p) | (uint64_t)rd32(p + 4) << 32; }
static uint64_t rd_le(const uint8_t *p, int n) { uint64_t v = 0; for (int i = n - 1; i >= 0; i--) v = v << 8 | p[i]; return v; }
static uint64_t rd_be(const uint8_t *p, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v = v << 8 | p[i]; return v; }

/* ---- leitor do directory index ---- */
typedef struct { const uint8_t *p, *end; int err; } Rd;

static uint32_t rd_u32(Rd *r) {
    if (r->end - r->p < 4) { r->err = 1; return 0; }
    uint32_t v = rd32(r->p); r->p += 4; return v;
}

/* UTF-16LE -> UTF-8 em buffer novo (malloc). */
static char *utf16_to_utf8(const uint8_t *p, uint32_t nchars, uint32_t *len_out) {
    char *o = (char *)malloc((size_t)nchars * 3 + 1);
    uint32_t k = 0;
    for (uint32_t i = 0; i < nchars; i++) {
        uint32_t c = (uint32_t)p[2 * i] | (uint32_t)p[2 * i + 1] << 8;
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < nchars) {
            uint32_t c2 = (uint32_t)p[2 * i + 2] | (uint32_t)p[2 * i + 3] << 8;
            c = 0x10000 + ((c - 0xD800) << 10) + (c2 - 0xDC00);
            i++;
            o = (char *)realloc(o, (size_t)nchars * 3 + 2);
        }
        if (c == 0) break;
        if (c < 0x80) o[k++] = (char)c;
        else if (c < 0x800) { o[k++] = (char)(0xC0 | c >> 6); o[k++] = (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { o[k++] = (char)(0xE0 | c >> 12); o[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); o[k++] = (char)(0x80 | (c & 0x3F)); }
        else { o[k++] = (char)(0xF0 | c >> 18); o[k++] = (char)(0x80 | ((c >> 12) & 0x3F)); o[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); o[k++] = (char)(0x80 | (c & 0x3F)); }
    }
    o[k] = 0;
    *len_out = k;
    return o;
}

/* FString: len > 0 = ANSI/UTF-8; len < 0 = UTF-16LE com -len caracteres (convertido; *owned = 1). */
static const char *rd_fstr_ex(Rd *r, uint32_t *len_out, int *owned) {
    int32_t n = (int32_t)rd_u32(r);
    *owned = 0;
    if (n == 0) { *len_out = 0; return ""; }
    if (n < 0) {
        int64_t bytes = -(int64_t)n * 2;
        if (r->end - r->p < bytes) { r->err = 1; *len_out = 0; return ""; }
        char *s = utf16_to_utf8(r->p, (uint32_t)(-(int64_t)n), len_out);
        r->p += bytes;
        *owned = 1;
        return s;
    }
    if (r->end - r->p < n) { r->err = 1; *len_out = 0; return ""; }
    const char *s = (const char *)r->p;
    r->p += n;
    *len_out = (uint32_t)n;
    while (*len_out && s[*len_out - 1] == 0) (*len_out)--;
    return s;
}

static const char *rd_fstr(Rd *r, uint32_t *len_out) {
    int owned;
    const char *s = rd_fstr_ex(r, len_out, &owned);
    if (owned) { free((void *)s); *len_out = 0; return ""; } /* so usado para o mount point */
    return s;
}

typedef struct { uint32_t name, first_child, next_sibling, first_file; } DirEnt;
typedef struct { uint32_t name, next_file, user_data; } FileEnt;
typedef struct { const char *s; uint32_t len; int owned; } StrRef;

typedef struct {
    const DirEnt *dirs; uint32_t ndirs;
    const FileEnt *files; uint32_t nfiles;
    const StrRef *strs; uint32_t nstrs;
    PkIoStore *ios;
    char *pool; size_t pool_used, pool_cap;
    char path[1024];
} Walk;

static int walk_dir(Walk *w, uint32_t di, size_t plen, int depth) {
    if (di >= w->ndirs || depth > 64) return -1;
    const DirEnt *d = &w->dirs[di];
    if (d->name != IOS_NONE) {
        if (d->name >= w->nstrs) return -1;
        const StrRef *s = &w->strs[d->name];
        if (plen + s->len + 2 >= sizeof(w->path)) return -1;
        memcpy(w->path + plen, s->s, s->len);
        plen += s->len;
        w->path[plen++] = '/';
    }
    for (uint32_t fi = d->first_file; fi != IOS_NONE; fi = w->files[fi].next_file) {
        if (fi >= w->nfiles) return -1;
        const FileEnt *f = &w->files[fi];
        if (f->name >= w->nstrs || f->user_data >= w->ios->chunk_count) return -1;
        const StrRef *s = &w->strs[f->name];
        size_t need = plen + s->len + 1;
        if (w->pool_used + need > w->pool_cap) {
            /* os ponteiros sao fixados no fim (guardamos offsets ate la) */
            size_t nc = (w->pool_cap + need) * 2;
            char *np = (char *)realloc(w->pool, nc);
            if (!np) return -1;
            w->pool = np; w->pool_cap = nc;
        }
        memcpy(w->pool + w->pool_used, w->path, plen);
        memcpy(w->pool + w->pool_used + plen, s->s, s->len);
        w->pool[w->pool_used + need - 1] = 0;
        PkIosFile *out = &w->ios->files[w->ios->file_count++];
        out->path = (const char *)(uintptr_t)w->pool_used;
        out->toc_index = f->user_data;
        w->pool_used += need;
    }
    for (uint32_t c = d->first_child; c != IOS_NONE; c = w->dirs[c].next_sibling) {
        if (c >= w->ndirs) return -1;
        if (walk_dir(w, c, plen, depth + 1) != 0) return -1;
    }
    return 0;
}

static int parse_dir_index(PkIoStore *ios, const uint8_t *p, size_t size) {
    Rd r = { p, p + size, 0 };
    uint32_t len;
    const char *mount = rd_fstr(&r, &len);
    (void)mount;
    uint32_t ndirs = rd_u32(&r);
    if (r.err || ndirs > (size_t)(r.end - r.p) / 16) return -1;
    DirEnt *dirs = (DirEnt *)malloc(sizeof(DirEnt) * (ndirs ? ndirs : 1));
    for (uint32_t i = 0; i < ndirs; i++) {
        dirs[i].name = rd_u32(&r); dirs[i].first_child = rd_u32(&r);
        dirs[i].next_sibling = rd_u32(&r); dirs[i].first_file = rd_u32(&r);
    }
    uint32_t nfiles = rd_u32(&r);
    if (r.err || nfiles > (size_t)(r.end - r.p) / 12) { free(dirs); return -1; }
    FileEnt *files = (FileEnt *)malloc(sizeof(FileEnt) * (nfiles ? nfiles : 1));
    for (uint32_t i = 0; i < nfiles; i++) {
        files[i].name = rd_u32(&r); files[i].next_file = rd_u32(&r); files[i].user_data = rd_u32(&r);
    }
    uint32_t nstrs = rd_u32(&r);
    if (r.err || nstrs > (size_t)(r.end - r.p) / 4) { free(dirs); free(files); return -1; }
    StrRef *strs = (StrRef *)malloc(sizeof(StrRef) * (nstrs ? nstrs : 1));
    for (uint32_t i = 0; i < nstrs; i++) strs[i].s = rd_fstr_ex(&r, &strs[i].len, &strs[i].owned);
    int rc = -1;
    if (!r.err) {
        ios->files = (PkIosFile *)malloc(sizeof(PkIosFile) * (nfiles ? nfiles : 1));
        Walk w = { dirs, ndirs, files, nfiles, strs, nstrs, ios, NULL, 0, 0, {0} };
        rc = ndirs ? walk_dir(&w, 0, 0, 0) : 0;
        if (rc == 0) {
            ios->string_pool = w.pool;
            for (uint32_t i = 0; i < ios->file_count; i++)
                ios->files[i].path = w.pool + (uintptr_t)ios->files[i].path;
        } else {
            free(w.pool);
        }
    }
    for (uint32_t i = 0; i < nstrs; i++)
        if (strs[i].owned) free((void *)strs[i].s);
    free(dirs); free(files); free(strs);
    if (r.err) IOS_LOG("[IOS] directory index: leitura passou do fim");
    return rc;
}

static void build_hash(PkIoStore *ios);

int pk_ios_open(PkIoStore *ios, const char *utoc_path) {
    memset(ios, 0, sizeof(*ios));
    PkFile *toc = pk_file_open(utoc_path);
    if (!toc) { IOS_LOG("[IOS] nao abriu %s", utoc_path); return -1; }
    int64_t toc_size = pk_file_size(toc);
    uint8_t *b = (uint8_t *)malloc((size_t)toc_size);
    int rc = -1;
    if (!b || pk_file_read_at(toc, 0, b, (size_t)toc_size) != 0) goto out;
    if (toc_size < UTOC_HEADER_SIZE || memcmp(b, UTOC_MAGIC, 16) != 0) { IOS_LOG("[IOS] magic invalido"); goto out; }

    ios->version = b[16];
    uint32_t hdr_size = rd32(b + 20);
    ios->chunk_count = rd32(b + 24);
    ios->block_count = rd32(b + 28);
    uint32_t blk_es = rd32(b + 32);
    ios->method_count = rd32(b + 36);
    uint32_t meth_len = rd32(b + 40);
    ios->block_size = rd32(b + 44);
    uint32_t dir_size = rd32(b + 48);
    uint32_t parts = rd32(b + 52);
    uint8_t flags = b[80];
    uint32_t seeds = rd32(b + 84);
    uint32_t no_ph = rd32(b + 96);

    if (ios->version != 8) IOS_LOG("[IOS] aviso: utoc versao %u (testado so com 8)", ios->version);
    if (flags & 2) { IOS_UNIMPL("IoStore criptografado"); goto out; }
    if (parts > 1) { IOS_UNIMPL("IoStore com varias particoes (.ucas _s1)"); goto out; }
    if (blk_es != 12 || meth_len > 32 || ios->method_count > 4) { IOS_LOG("[IOS] layout inesperado"); goto out; }

    size_t o = hdr_size;
    size_t need = o + (size_t)ios->chunk_count * 22 + (size_t)(seeds + no_ph) * 4 + (size_t)ios->block_count * 12
                + (size_t)ios->method_count * meth_len;
    if (need > (size_t)toc_size) { IOS_LOG("[IOS] utoc truncado"); goto out; }

    ios->chunks = (PkIosChunk *)calloc(ios->chunk_count, sizeof(PkIosChunk));
    ios->blocks = (PkIosBlock *)calloc(ios->block_count, sizeof(PkIosBlock));
    for (uint32_t i = 0; i < ios->chunk_count; i++) {
        const uint8_t *c = b + o + i * 12;
        ios->chunks[i].id = rd64(c);
        ios->chunks[i].index = (uint16_t)(c[8] | c[9] << 8);
        ios->chunks[i].pad = c[10];
        ios->chunks[i].type = c[11] & 0x3F;
    }
    o += (size_t)ios->chunk_count * 12;
    for (uint32_t i = 0; i < ios->chunk_count; i++) {
        const uint8_t *e = b + o + i * 10;
        ios->chunks[i].offset = rd_be(e, 5);
        ios->chunks[i].length = rd_be(e + 5, 5);
    }
    o += (size_t)ios->chunk_count * 10;
    o += (size_t)(seeds + no_ph) * 4;
    for (uint32_t i = 0; i < ios->block_count; i++) {
        const uint8_t *e = b + o + i * 12;
        ios->blocks[i].offset = rd_le(e, 5);
        ios->blocks[i].csize = (uint32_t)rd_le(e + 5, 3);
        ios->blocks[i].usize = (uint32_t)rd_le(e + 8, 3);
        ios->blocks[i].method = e[11];
    }
    o += (size_t)ios->block_count * 12;
    for (uint32_t i = 0; i < ios->method_count; i++) {
        memcpy(ios->method_names[i], b + o + i * meth_len, meth_len < 31 ? meth_len : 31);
        ios->method_names[i][31] = 0;
    }
    o += (size_t)ios->method_count * meth_len;
    if (flags & 4) { /* Signed: hash_size + 2 hashes de TOC + hash por bloco */
        uint32_t hs = rd32(b + o);
        o += 4 + (size_t)hs * 2 + (size_t)20 * ios->block_count;
    }
    if ((flags & 8) && dir_size) {
        if (o + dir_size > (size_t)toc_size || parse_dir_index(ios, b + o, dir_size) != 0) {
            IOS_LOG("[IOS] directory index invalido");
            goto out;
        }
    }

    /* .ucas ao lado do .utoc */
    {
        size_t n = strlen(utoc_path);
        char *ucas = (char *)malloc(n + 1);
        memcpy(ucas, utoc_path, n + 1);
        if (n >= 5) memcpy(ucas + n - 5, ".ucas", 5);
        ios->ucas = pk_file_open(ucas);
        if (!ios->ucas) IOS_LOG("[IOS] nao abriu %s", ucas);
        free(ucas);
        if (!ios->ucas) goto out;
    }
    rc = 0;
    build_hash(ios);
    IOS_LOG("[IOS] %s: v%u chunks=%u blocos=%u arquivos=%u metodo=%s",
            utoc_path, ios->version, ios->chunk_count, ios->block_count, ios->file_count,
            ios->method_count ? ios->method_names[0] : "-");
out:
    free(b);
    pk_file_close(toc);
    if (rc != 0) pk_ios_close(ios);
#ifndef __vita__
    if (rc == 0) pk_pf_start(ios);   /* PC: so com PK_PF=1 (testes); no Vita e o main.c */
#endif
    return rc;
}

void pk_ios_close(PkIoStore *ios) {
    if (ios->ucas) pk_file_close(ios->ucas);
    free(ios->chunks); free(ios->blocks); free(ios->files); free(ios->hash); free(ios->string_pool);
    memset(ios, 0, sizeof(*ios));
}

static uint32_t path_hash(const char *s) {
    uint32_t h = 2166136261u;
    for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}

static void build_hash(PkIoStore *ios) {
    uint32_t cap = 64;
    while (cap < ios->file_count * 2) cap *= 2;
    ios->hash = (uint32_t *)calloc(cap, sizeof(uint32_t));
    if (!ios->hash) return;   /* pk_ios_find procura um a um */
    ios->hash_cap = cap;
    for (uint32_t i = 0; i < ios->file_count; i++) {
        uint32_t h = path_hash(ios->files[i].path) & (cap - 1);
        while (ios->hash[h]) h = (h + 1) & (cap - 1);
        ios->hash[h] = i + 1;
    }
}

int pk_ios_find(const PkIoStore *ios, const char *path) {
    if (ios->hash) {
        for (uint32_t h = path_hash(path) & (ios->hash_cap - 1); ios->hash[h]; h = (h + 1) & (ios->hash_cap - 1)) {
            const PkIosFile *f = &ios->files[ios->hash[h] - 1];
            if (strcmp(f->path, path) == 0) return (int)f->toc_index;
        }
        return -1;
    }
    for (uint32_t i = 0; i < ios->file_count; i++)
        if (strcmp(ios->files[i].path, path) == 0) return (int)ios->files[i].toc_index;
    return -1;
}

/* Descomprime o bloco bi inteiro em dst (capacidade usize + PK_OODLE_SAFE_SPACE). cbuf = buffer do comprimido
 * (por chamada: pk_ios_read pode rodar em varias threads; o ucas usa leitura posicional). */
static int read_block(PkIoStore *ios, uint32_t bi, uint8_t *dst, uint8_t *cbuf) {
    const PkIosBlock *bl = &ios->blocks[bi];
    if (bl->method == 0) {
        return pk_file_read_at(ios->ucas, (int64_t)bl->offset, dst, bl->usize);
    }
    if (bl->method > ios->method_count || strcmp(ios->method_names[bl->method - 1], "Oodle") != 0) {
        IOS_UNIMPL("metodo de compressao IoStore diferente de Oodle");
        return -1;
    }
    if (bl->csize > ios->block_size + PK_OODLE_SAFE_SPACE) return -1;
    int n = -1;
    for (int k = 0; k < 2 && n != (int)bl->usize; k++) {   /* dado errado sem erro do cartao: le mais uma vez */
        if (pk_file_read_at(ios->ucas, (int64_t)bl->offset, cbuf, bl->csize) != 0) return -1;
        n = pk_oodle_decompress(cbuf, bl->csize, dst, bl->usize);
    }
    if (n != (int)bl->usize) {
        IOS_LOG("[IOS] Oodle falhou no bloco %u (csize=%u usize=%u)", bi, bl->csize, bl->usize);
        return -2;
    }
    return 0;
}

int pk_ios_read(PkIoStore *ios, uint32_t toc_index, uint64_t off, void *dst_v, size_t len) {
    if (toc_index >= ios->chunk_count) return -1;
    const PkIosChunk *c = &ios->chunks[toc_index];
    if (off > c->length || len > c->length - off) return -1;
    if (pk_pf_ios_get(ios, toc_index, off, dst_v, len)) return 0;
#ifdef __vita__
    uint64_t t0 = pk_hitch_now();
    uint32_t want = (uint32_t)len;
#endif
    const size_t total = len;
    uint8_t *dst = (uint8_t *)dst_v;
    uint64_t pos = c->offset + off;
    uint8_t *tmp = NULL;
    uint8_t *cbuf = (uint8_t *)malloc(ios->block_size + PK_OODLE_SAFE_SPACE);
    if (!cbuf) return -1;
    int rc = 0;
    while (len) {
        uint32_t bi = (uint32_t)(pos / ios->block_size);
        uint32_t in = (uint32_t)(pos % ios->block_size);
        if (bi >= ios->block_count) { rc = -1; break; }
        uint32_t usize = ios->blocks[bi].usize;
        if (in >= usize) { rc = -1; break; }
        size_t take = usize - in;
        if (take > len) take = len;
        if (in == 0 && take == usize && len >= (size_t)usize + PK_OODLE_SAFE_SPACE) {
            /* bloco inteiro com folga: descomprime direto no destino */
            rc = read_block(ios, bi, dst, cbuf);
        } else {
            if (!tmp) tmp = (uint8_t *)malloc(ios->block_size + PK_OODLE_SAFE_SPACE);
            rc = tmp ? read_block(ios, bi, tmp, cbuf) : -1;
            if (rc == 0) memcpy(dst, tmp + in, take);
        }
        if (rc != 0) break;
        dst += take; pos += take; len -= take;
    }
    free(tmp);
    free(cbuf);
    if (rc == 0) pk_pf_ios_done(ios, toc_index, off, dst_v, total);
#ifdef __vita__
    pk_hitch_read(ios, toc_index, want, t0);
#endif
    return rc;
}

int pk_ios_read_all(PkIoStore *ios, uint32_t toc_index, uint8_t **out, size_t *out_size) {
    if (toc_index >= ios->chunk_count) return -1;
    size_t n = (size_t)ios->chunks[toc_index].length;
    uint8_t *buf = (uint8_t *)malloc(n + PK_OODLE_SAFE_SPACE);
    if (!buf) return -1;
    int rc = pk_ios_read(ios, toc_index, 0, buf, n);
    if (rc != 0) { free(buf); return rc; }
    *out = buf;
    *out_size = n;
    return 0;
}
