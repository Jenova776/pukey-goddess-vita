#include "pk_text.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define TXT_LOG pk_logf
#else
#include <stdio.h>
#define TXT_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define TEXT_DIR "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Text/DA_LocalizeTextData_"

typedef struct { const uint8_t *p, *end; int err; } Rd;

static uint32_t r16(Rd *r) { if (r->end - r->p < 2) { r->err = 1; return 0; } uint32_t v = r->p[0] | r->p[1] << 8; r->p += 2; return v; }
static uint32_t r32(Rd *r) {
    if (r->end - r->p < 4) { r->err = 1; return 0; }
    uint32_t v = (uint32_t)r->p[0] | (uint32_t)r->p[1] << 8 | (uint32_t)r->p[2] << 16 | (uint32_t)r->p[3] << 24;
    r->p += 4;
    return v;
}

/* FString -> UTF-8 em out (cap bytes, sempre terminado). Retorna tamanho escrito ou -1. Se out == NULL so pula. */
static int rstr(Rd *r, char *out, size_t cap) {
    int32_t n = (int32_t)r32(r);
    if (r->err) return -1;
    if (n == 0) { if (out) out[0] = 0; return 0; }
    if (n > 0) {
        if (r->end - r->p < n) { r->err = 1; return -1; }
        size_t len = (size_t)n - 1;
        if (out) {
            if (len + 1 > cap) { r->err = 1; return -1; }
            /* ANSI = Latin-1 */
            size_t k = 0;
            for (size_t i = 0; i < len; i++) {
                uint8_t c = r->p[i];
                if (c < 0x80) out[k++] = (char)c;
                else { out[k++] = (char)(0xC0 | c >> 6); out[k++] = (char)(0x80 | (c & 0x3F)); }
                if (k + 2 >= cap) { r->err = 1; return -1; }
            }
            out[k] = 0;
            len = k;
        }
        r->p += n;
        return (int)len;
    }
    int64_t units = -(int64_t)n;
    if (r->end - r->p < units * 2) { r->err = 1; return -1; }
    size_t k = 0;
    if (out) {
        for (int64_t i = 0; i < units - 1; i++) {
            uint32_t c = (uint32_t)r->p[2 * i] | (uint32_t)r->p[2 * i + 1] << 8;
            if (c >= 0xD800 && c < 0xDC00 && i + 1 < units - 1) {
                uint32_t c2 = (uint32_t)r->p[2 * i + 2] | (uint32_t)r->p[2 * i + 3] << 8;
                c = 0x10000 + ((c - 0xD800) << 10) + (c2 - 0xDC00);
                i++;
            }
            if (k + 5 >= cap) { r->err = 1; return -1; }
            if (c < 0x80) out[k++] = (char)c;
            else if (c < 0x800) { out[k++] = (char)(0xC0 | c >> 6); out[k++] = (char)(0x80 | (c & 0x3F)); }
            else if (c < 0x10000) { out[k++] = (char)(0xE0 | c >> 12); out[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[k++] = (char)(0x80 | (c & 0x3F)); }
            else { out[k++] = (char)(0xF0 | c >> 18); out[k++] = (char)(0x80 | ((c >> 12) & 0x3F)); out[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[k++] = (char)(0x80 | (c & 0x3F)); }
        }
        out[k] = 0;
    }
    r->p += units * 2;
    return (int)k;
}

static int ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}

static uint32_t fnv(const char *s) {
    uint32_t h = 2166136261u;
    for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}

static void add(PkText *t, const char *key, const char *text) {
    if (t->count == t->cap) {
        t->cap = t->cap ? t->cap * 2 : 1024;
        t->keys = (const char **)realloc(t->keys, sizeof(char *) * t->cap);
        t->texts = (const char **)realloc(t->texts, sizeof(char *) * t->cap);
    }
    t->keys[t->count] = key;
    t->texts[t->count] = text;
    t->count++;
}

/* Le um DA_LocalizeTextData; strings do idioma pedido vao para um bloco novo. */
static int load_one(PkText *t, const uint8_t *b, size_t n, const char *lang) {
    PkZenPackage z;
    if (pk_zen_parse(&z, b, n) != 0 || z.export_count < 1) { pk_zen_free(&z); return -1; }
    const uint8_t *start = b + z.header_size + z.exports[0].serial_offset;
    Rd r = { start, start + z.exports[0].serial_size, 0 };
    pk_zen_free(&z);

    if (r16(&r) != 0x0501) return -2;  /* skip 1, 2 valores, ultimo */
    uint32_t nl = r32(&r);
    int li = -1;
    char tmp[64];
    for (uint32_t i = 0; i < nl && !r.err; i++) {
        if (rstr(&r, tmp, sizeof(tmp)) < 0) return -3;
        if (ieq(tmp, lang)) li = (int)i;
    }
    if (li < 0) return -4;

    /* bloco: limite generoso (UTF-8 <= 1.5x o UTF-16 do arquivo) */
    size_t cap = n * 2 + 64, used = 0;
    char *blk = (char *)malloc(cap);
    if (!blk) return -5;
    uint32_t ne = r32(&r);
    for (uint32_t e = 0; e < ne && !r.err; e++) {
        if (r16(&r) != 0x0500) { r.err = 1; break; }
        int kl = rstr(&r, blk + used, cap - used);
        if (kl < 0) break;
        const char *key = blk + used;
        used += (size_t)kl + 1;
        uint32_t nt = r32(&r);
        if (nt != nl) { r.err = 1; break; }
        const char *text = NULL;
        for (uint32_t i = 0; i < nt && !r.err; i++) {
            if ((int)i == li) {
                int tl = rstr(&r, blk + used, cap - used);
                if (tl < 0) break;
                text = blk + used;
                used += (size_t)tl + 1;
            } else {
                rstr(&r, NULL, 0);
            }
        }
        if (!r.err) add(t, key, text);
    }
    if (r.err) { free(blk); return -6; }
    t->blocks = (char **)realloc(t->blocks, sizeof(char *) * (t->block_count + 1));
    t->blocks[t->block_count++] = blk;  /* sem realloc para encolher: os ponteiros apontam para dentro de blk */
    return (int)ne;
}

int pk_text_load(PkText *t, PkIoStore *ios, const char *lang) {
    memset(t, 0, sizeof(*t));
    strncpy(t->lang, lang, sizeof(t->lang) - 1);
    size_t dl = strlen(TEXT_DIR);
    int files = 0;
    for (uint32_t i = 0; i < ios->file_count; i++) {
        const char *p = ios->files[i].path;
        size_t pl = strlen(p);
        if (strncmp(p, TEXT_DIR, dl) != 0 || pl < 7 || strcmp(p + pl - 7, ".uasset") != 0) continue;
        uint8_t *b; size_t n;
        if (pk_ios_read_all(ios, ios->files[i].toc_index, &b, &n) != 0) continue;
        int rc = load_one(t, b, n, lang);
        free(b);
        if (rc < 0) TXT_LOG("[TXT] %s: erro %d", p, rc);
        else files++;
    }
    if (!t->count) return -1;
    t->hash_size = 1;
    while (t->hash_size < t->count * 2) t->hash_size <<= 1;
    t->hash = (uint32_t *)calloc(t->hash_size, 4);
    for (uint32_t i = 0; i < t->count; i++) {
        uint32_t h = fnv(t->keys[i]) & (t->hash_size - 1);
        while (t->hash[h]) h = (h + 1) & (t->hash_size - 1);
        t->hash[h] = i + 1;
    }
    TXT_LOG("[TXT] idioma %s: %u textos de %d arquivos", lang, t->count, files);
    return 0;
}

void pk_text_free(PkText *t) {
    for (uint32_t i = 0; i < t->block_count; i++) free(t->blocks[i]);
    free(t->blocks); free(t->keys); free(t->texts); free(t->hash);
    memset(t, 0, sizeof(*t));
}

const char *pk_text_get(const PkText *t, const char *key) {
    if (!t->hash) return NULL;
    uint32_t h = fnv(key) & (t->hash_size - 1);
    while (t->hash[h]) {
        uint32_t i = t->hash[h] - 1;
        if (strcmp(t->keys[i], key) == 0) return t->texts[i];
        h = (h + 1) & (t->hash_size - 1);
    }
    return NULL;
}

static int only_number(const char *s, size_t n)
{
    int d = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] >= '0' && s[i] <= '9') d = 1;
        else if (!strchr(" +-%/.()\xC3\x97", s[i])) return 0;
    }
    return d || !n;
}

static int translate(const PkText *from, const PkText *to, const char *s, size_t n, char *out, size_t cap, int depth)
{
    if (only_number(s, n)) return snprintf(out, cap, "%.*s", (int)n, s) < (int)cap;
    const char *hit = NULL;
    for (uint32_t i = 0; i < from->count; i++) {
        const char *t = from->texts[i];
        if (!t || (t != s && (strncmp(t, s, n) || t[n]))) continue;
        const char *r = pk_text_get(to, from->keys[i]);
        if (!r || !r[0]) continue;
        if (t == s) { hit = r; break; }
        if (!hit || !strncmp(from->keys[i], "SYS_", 4)) {
            int sys = !strncmp(from->keys[i], "SYS_", 4);
            hit = r;
            if (sys) break;
        }
    }
    if (hit) return snprintf(out, cap, "%s", hit) < (int)cap;
    if (n > 96) return 0;
    for (uint32_t i = 0; i < from->count; i++) {
        const char *t = from->texts[i], *p = t ? strstr(t, "{0}") : NULL;
        if (!p || strstr(p + 3, "{1}")) continue;
        size_t a = (size_t)(p - t), b = strlen(p + 3);
        if (a + b == 0 || n <= a + b || strncmp(t, s, a) || strncmp(p + 3, s + n - b, b) || !only_number(s + a, n - a - b)) continue;
        const char *r = pk_text_get(to, from->keys[i]), *q = r ? strstr(r, "{0}") : NULL;
        if (!q) continue;
        return snprintf(out, cap, "%.*s%.*s%s", (int)(q - r), r, (int)(n - a - b), s + a, q + 3) < (int)cap;
    }
    for (size_t i = 1; depth < 4 && i + 1 < n; i++) {
        size_t g = !strncmp(s + i, " : ", 3) && i + 3 < n ? 3 : s[i] == ' ' || s[i] == '\n' ? 1 : 0;
        if (!g || !translate(from, to, s, i, out, cap, 4)) continue;
        size_t l = strlen(out);
        if (l + g + 1 >= cap) return 0;
        memcpy(out + l, s + i, g);
        out[l + g] = 0;
        if (translate(from, to, s + i + g, n - i - g, out + l + g, cap - l - g, depth + 1)) return 1;
    }
    return 0;
}

void pk_text_fmt1(char *out, size_t cap, const char *model, int n)
{
    const char *p = strstr(model, "{0}");
    if (p) snprintf(out, cap, "%.*s%d%s", (int)(p - model), model, n, p + 3);
    else snprintf(out, cap, "%s %d", model, n);
}

int pk_text_translate(const PkText *from, const PkText *to, const char *s, char *out, size_t cap)
{
    return s && s[0] && translate(from, to, s, strlen(s), out, cap, 0);
}
