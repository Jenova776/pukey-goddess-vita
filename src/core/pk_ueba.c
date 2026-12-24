#include "pk_ueba.h"

#include <stdlib.h>
#include <string.h>

#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define UEBA_LOG pk_logf
#else
#include <stdio.h>
#define UEBA_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

int pk_ueba_open(PkUeba *s, PkIoStore *ios, const char *uasset_path)
{
    memset(s, 0, sizeof(*s));
    s->ios = ios;
    s->ubulk_idx = -1;
    int idx = pk_ios_find(ios, uasset_path);
    if (idx < 0) { UEBA_LOG("ueba: nao achei %s", uasset_path); return -1; }
    if (pk_ios_read_all(ios, (uint32_t)idx, &s->pkg, &s->pkg_size) != 0) return -2;

    PkZenPackage z;
    if (pk_zen_parse(&z, s->pkg, s->pkg_size) != 0) { pk_ueba_close(s); return -3; }
    int rc = 0;
    if (z.bulk_count < 2) { rc = -4; goto out; }
    const PkBulkEntry *h = &z.bulk[0];
    int64_t ho = (int64_t)z.header_size + h->offset;
    if ((h->flags & PK_BULK_SEPARATE_FILE) || h->size < 28 || ho + 28 > (int64_t)s->pkg_size ||
        memcmp(s->pkg + ho, "ABEU", 4) != 0) { rc = -5; goto out; }
    const uint8_t *hp = s->pkg + ho;
    s->channels = hp[5];
    s->rate = (int)rd32(hp + 8);
    s->total_samples = rd32(hp + 12);

    s->chunk_count = (int)z.bulk_count - 1;
    s->chunks = calloc((size_t)s->chunk_count, sizeof(PkUebaChunk));
    if (!s->chunks) { rc = -2; goto out; }
    int need_ubulk = 0;
    for (int i = 0; i < s->chunk_count; i++) {
        const PkBulkEntry *e = &z.bulk[i + 1];
        PkUebaChunk *c = &s->chunks[i];
        c->size = e->size;
        if (e->flags & PK_BULK_OPTIONAL) { UEBA_LOG("[UNIMPLEMENTED] ueba: bloco em .uptnl (%s)", uasset_path); rc = -6; goto out; }
        if (e->flags & PK_BULK_SEPARATE_FILE) {
            c->in_ubulk = 1;
            c->offset = e->offset;
            need_ubulk = 1;
        } else {
            c->offset = (int64_t)z.header_size + e->offset;
            if (c->offset < 0 || c->offset + c->size > (int64_t)s->pkg_size) { rc = -7; goto out; }
        }
        if ((size_t)c->size > s->ccap) s->ccap = (size_t)c->size;
    }
    if (need_ubulk) {
        char ub[512];
        size_t pl = strlen(uasset_path);
        if (pl < 7 || pl + 1 > sizeof(ub)) { rc = -8; goto out; }
        snprintf(ub, sizeof(ub), "%.*s.ubulk", (int)(pl - 7), uasset_path);
        s->ubulk_idx = pk_ios_find(ios, ub);
        if (s->ubulk_idx < 0) { UEBA_LOG("ueba: sem .ubulk para %s", uasset_path); rc = -8; goto out; }
    }
    if (pk_binka_init(&s->dec, s->channels, s->rate) < 0) {
        UEBA_LOG("[UNIMPLEMENTED] ueba: %d canais / %d Hz (%s)", s->channels, s->rate, uasset_path);
        rc = -9;
        goto out;
    }
    s->cbuf = malloc(s->ccap ? s->ccap : 1);
    s->nbuf = malloc(s->ccap ? s->ccap : 1);
    s->next_idx = -1;
    s->want_idx = 0;
    s->pcm_cap = s->dec.out_len * 8;
    s->pcm = malloc(sizeof(float) * (size_t)s->pcm_cap * (size_t)s->channels);
    if (!s->cbuf || !s->nbuf || !s->pcm) rc = -2;
out:
    pk_zen_free(&z);
    if (rc < 0) pk_ueba_close(s);
    return rc;
}

static int read_chunk(PkUeba *s, int idx, uint8_t *dst)
{
    const PkUebaChunk *c = &s->chunks[idx];
    if (c->in_ubulk)
        return pk_ios_read(s->ios, (uint32_t)s->ubulk_idx, (uint64_t)c->offset, dst, (size_t)c->size) == 0 ? 0 : -1;
    memcpy(dst, s->pkg + c->offset, (size_t)c->size);
    return 0;
}

int pk_ueba_prefetch(PkUeba *s)
{
    int w = s->want_idx;
    if (w < 0 || w >= s->chunk_count || s->next_idx >= 0) return 0;
    if (read_chunk(s, w, s->nbuf) != 0) return -1;
    s->nlen = (size_t)s->chunks[w].size;
    __sync_synchronize();
    s->next_idx = w;
    return 1;
}

static int load_chunk(PkUeba *s)
{
    if (s->cur_chunk >= s->chunk_count) return 0;
    int idx = s->cur_chunk++;
    int ready = s->next_idx;
    __sync_synchronize();
    if (ready == idx) {
        uint8_t *t = s->cbuf; s->cbuf = s->nbuf; s->nbuf = t;
        s->clen = s->nlen;
    } else {
        if (read_chunk(s, idx, s->cbuf) != 0) return -1;
        s->clen = (size_t)s->chunks[idx].size;
        s->sync_loads++;
    }
    s->want_idx = s->cur_chunk < s->chunk_count ? s->cur_chunk : (s->loop ? 0 : -1);
    __sync_synchronize();
    s->next_idx = -1;   /* nbuf livre para a thread de prefetch */
    s->cpos = 0;
    if (s->clen >= 15 && memcmp(s->cbuf, "SEEK", 4) == 0) s->cpos = 15 + 2u * rd16(s->cbuf + 11);
    return 1;
}

/* Decodifica o proximo quadro para s->pcm. 1 ok, 0 fim, <0 erro. */
static int next_frame(PkUeba *s)
{
    while (s->cpos + 4 > s->clen) {
        int r = load_chunk(s);
        if (r <= 0) return r;
    }
    const uint8_t *p = s->cbuf + s->cpos;
    if (rd16(p) != 0x9999) { UEBA_LOG("ueba: marcador ruim no bloco %d+%u", s->cur_chunk - 1, (unsigned)s->cpos); return -1; }
    uint32_t sz = rd16(p + 2), hdr = 4;
    if (sz == 0xFFFF) {
        if (s->cpos + 8 > s->clen) return -1;
        sz = rd16(p + 4);
        hdr = 8;
    }
    if (s->cpos + hdr + sz > s->clen) return -1;
    int got = pk_binka_decode(&s->dec, p + hdr, (int)sz, s->pcm, s->pcm_cap);
    if (got < 0) return -1;
    s->cpos += hdr + sz;
    s->pcm_len = got;
    s->pcm_pos = 0;
    return 1;
}

int pk_ueba_read(PkUeba *s, float *out, int frames)
{
    if (s->error) return -1;
    int done = 0;
    while (done < frames && s->produced < s->total_samples) {
        if (s->pcm_pos >= s->pcm_len) {
            int r = next_frame(s);
            if (r < 0) { s->error = 1; return done ? done : -1; }
            if (r == 0) break;
        }
        int n = s->pcm_len - s->pcm_pos;
        if (n > frames - done) n = frames - done;
        if ((uint32_t)n > s->total_samples - s->produced) n = (int)(s->total_samples - s->produced);
        memcpy(out + (size_t)done * s->channels, s->pcm + (size_t)s->pcm_pos * s->channels,
               sizeof(float) * (size_t)n * (size_t)s->channels);
        s->pcm_pos += n;
        done += n;
        s->produced += (uint32_t)n;
    }
    return done;
}

void pk_ueba_rewind(PkUeba *s)
{
    s->cur_chunk = 0;
    s->clen = s->cpos = 0;
    s->pcm_len = s->pcm_pos = 0;
    s->produced = 0;
    s->error = 0;
    s->want_idx = 0;
    pk_binka_reset(&s->dec);
}

/* Tabela SEEK do bloco: u16 amostras/quadro em +5, u32 amostra inicial em +7, u16 n em +11. Os blocos tem tamanhos parecidos:
 * chute proporcional e depois um de cada vez. */
int pk_ueba_seek(PkUeba *s, uint32_t sample)
{
    pk_ueba_rewind(s);
    if (sample == 0 || sample >= s->total_samples) return sample ? -1 : 0;
    int i = (int)((uint64_t)sample * (uint64_t)s->chunk_count / s->total_samples), up = 0;
    for (int tries = 0; tries < 2 * s->chunk_count + 2; tries++) {
        s->cur_chunk = i;
        s->next_idx = -1;
        if (load_chunk(s) != 1 || s->clen < 15 || memcmp(s->cbuf, "SEEK", 4)) break;
        const uint8_t *h = s->cbuf;
        uint32_t spf = rd16(h + 5), first = rd16(h + 7) | (uint32_t)rd16(h + 9) << 16, n = rd16(h + 11);
        if (sample < first && i > 0 && !up) { i--; continue; }
        if (n && spf && sample >= first + n * spf && i + 1 < s->chunk_count) { i++; up = 1; continue; }
        uint32_t f = sample > first && spf ? (sample - first) / spf : 0;
        for (uint32_t k = 0; k < f && s->cpos + 4 <= s->clen; k++) {
            const uint8_t *p = s->cbuf + s->cpos;
            uint32_t sz = rd16(p + 2), hdr = 4;
            if (rd16(p) != 0x9999) { pk_ueba_rewind(s); return -2; }
            if (sz == 0xFFFF) { sz = rd16(p + 4); hdr = 8; }
            s->cpos += hdr + sz;
            first += spf;
        }
        s->produced = first;
        s->sync_loads = 0;
        return 0;
    }
    pk_ueba_rewind(s);
    return -1;
}

void pk_ueba_close(PkUeba *s)
{
    pk_binka_free(&s->dec);
    free(s->pkg);
    free(s->chunks);
    free(s->cbuf);
    free(s->nbuf);
    free(s->pcm);
    memset(s, 0, sizeof(*s));
    s->ubulk_idx = -1;
}
