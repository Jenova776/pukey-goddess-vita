/* TEXLZ: junta smalltex.bin, worldtex.bin, look.bin e data_out/Tex num arquivo so, comprimido sem perda (include/pk_texlz.h) */
#include <dirent.h>
#include <sys/stat.h>
#include "pk_lookdata.h"
#include "pk_lz4.h"
#include "pk_texlz.h"

typedef struct { PkTexLzEntry e; uint8_t *c; char name[300]; } LzItem;
#define LZ_MAX 8192
static LzItem g_lzi[LZ_MAX];
static int    g_nlzi;

/* d passa a ser daqui */
static void lz_add(int kind, uint32_t hash, uint8_t *d, uint32_t size, const PkTexPackEntry *p, const char *name)
{
    if (g_nlzi >= LZ_MAX || !d) { printf("TEXLZ cheio ou sem dados: %s\n", name); exit(1); }
    LzItem *t = &g_lzi[g_nlzi++];
    t->e.hash = hash; t->e.kind = (uint32_t)kind; t->e.size = size;
    if (p) { t->e.w = p->w; t->e.h = p->h; t->e.levels = p->levels; t->e.dxt1 = p->dxt1; memcpy(t->e.fmt, p->fmt, sizeof(t->e.fmt)); }
    t->c = d;
    snprintf(t->name, sizeof(t->name), "%s", name);
}

static uint8_t *lz_file(const char *fn, size_t *n)
{
    FILE *f = fopen(fn, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n + 1);
    if (b && fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

static int lz_pack(const char *dir, const char *file, int kind)
{
    char fn[600];
    size_t n = 0;
    uint32_t h[6];
    snprintf(fn, sizeof(fn), "%s/%s", dir, file);
    uint8_t *b = lz_file(fn, &n);
    if (!b) { printf("nao abri %s\n", fn); return 1; }
    memcpy(h, b, sizeof(h));
    if (h[0] != PK_TEXPACK_MAGIC || h[1] != PK_TEXPACK_VERSION) { printf("%s de outra versao\n", fn); return 1; }
    for (uint32_t i = 0; i < h[3]; i++) {
        PkTexPackEntry e;
        memcpy(&e, b + sizeof(h) + i * sizeof(e), sizeof(e));
        if ((size_t)e.offset + e.size > n) { printf("%s cortado\n", fn); return 1; }
        uint8_t *d = malloc(e.size);
        if (d) memcpy(d, b + e.offset, e.size);
        lz_add(kind, e.hash, d, e.size, &e, file);
    }
    free(b);
    return 0;
}

static void lz_dir(const char *root, const char *rel)
{
    char p[900];
    snprintf(p, sizeof(p), "%s/%s", root, rel);
    DIR *d = opendir(p);
    for (struct dirent *q; d && (q = readdir(d));) {
        char r[400];
        struct stat st;
        if (q->d_name[0] == '.') continue;
        snprintf(r, sizeof(r), "%s%s%s", rel, rel[0] ? "/" : "", q->d_name);
        snprintf(p, sizeof(p), "%s/%s", root, r);
        if (stat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { lz_dir(root, r); continue; }
        size_t n = 0, l = strlen(r);
        if (l < 6 || strcmp(r + l - 5, ".pktx")) continue;
        uint8_t *b = lz_file(p, &n);
        lz_add(PK_LZ_PKTX, pk_light_hash(r), b, (uint32_t)n, NULL, r);
    }
    if (d) closedir(d);
}

static int lz_cmp(const void *a, const void *b)
{
    const LzItem *x = a, *y = b;
    if (x->e.kind != y->e.kind) return x->e.kind < y->e.kind ? -1 : 1;
    int c = strcmp(x->name, y->name);
    return c ? c : (x->e.offset > y->e.offset) - (x->e.offset < y->e.offset);
}

static int texlz(PkIoStore *ios, const char *out, const char *conv)
{
    static const char circle[] = "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Art/Effect/Glass/T_MAT_CIRCLE.uasset@128";
    char fn[600];
    if (lz_pack(conv, "smalltex.bin", PK_LZ_SMALL) || lz_pack(conv, "worldtex.bin", PK_LZ_WORLD)) return 1;
    /* circulo sob os copos: 800x800 sem mip, reduzido para 100x100 no aparelho a cada partida (sw_prep_glass, lado 128) */
    TpTex t;
    char p[256];
    memset(&t, 0, sizeof(t));
    snprintf(p, sizeof(p), "%.*s", (int)sizeof(circle) - 5, circle);
    if (!tp_read(ios, conv, p, 128, &t) || t.e.levels) { printf("T_MAT_CIRCLE nao reduzida\n"); return 1; }
    lz_add(PK_LZ_SMALL, pk_light_hash(circle), t.d, t.e.size, &t.e, circle);
    snprintf(fn, sizeof(fn), "%s/Tex", conv);
    lz_dir(fn, "");
    snprintf(fn, sizeof(fn), "%s/look.bin", conv);
    for (int id = 0; id < PK_LD_COUNT; id++) {
        int w, h;
        uint8_t *px = pk_lookdata_load(fn, id, &w, &h);
        if (!px) { printf("look.bin: tabela %d nao lida\n", id); return 1; }
        const size_t n = (size_t)w * h, ch = id == PK_LD_SCREEN ? 1 : 3;
        uint8_t *d = malloc(n * ch);
        for (size_t c = 0; d && c < ch; c++)
            for (size_t i = 0; i < n; i++) d[c * n + i] = (uint8_t)(px[i * 4 + c] - (i ? px[i * 4 - 4 + c] : 0));
        PkTexPackEntry e = { 0 };
        e.w = (uint16_t)w; e.h = (uint16_t)h; e.levels = (uint16_t)ch;
        lz_add(PK_LZ_LOOK, PK_LOOKDATA_VERSION << 8 | (uint32_t)id, d, (uint32_t)(n * ch), &e, "look");
        free(px);
    }
    int bad = 0;
    for (int i = 0; i < g_nlzi; i++) g_lzi[i].e.offset = (uint32_t)i;   /* ordem original dentro de cada arquivo */
    qsort(g_lzi, (size_t)g_nlzi, sizeof(g_lzi[0]), lz_cmp);
#pragma omp parallel for schedule(dynamic) num_threads(4) reduction(+ : bad)
    for (int i = 0; i < g_nlzi; i++) {
        LzItem *q = &g_lzi[i];
        uint8_t *c = malloc(q->e.size), *z = malloc(q->e.size);
        for (int k = 0; k < i; k++) if (g_lzi[k].e.hash == q->e.hash && g_lzi[k].e.kind == q->e.kind) { printf("ERRO: hash repetido %s\n", q->name); bad++; }
        size_t n = c && z ? pk_lz4_encode(q->c, q->e.size, c, q->e.size) : 0;
        q->e.csize = q->e.size;
        if (n && n < q->e.size) {
            if (pk_lz4_decode(c, n, z, q->e.size) != 0 || memcmp(z, q->c, q->e.size)) { printf("ERRO: %s nao volta igual\n", q->name); bad++; }
            memcpy(q->c, c, n);
            q->e.csize = (uint32_t)n;
        }
        free(c);
        free(z);
    }
    if (bad) return 1;
    uint32_t h[4] = { PK_TEXLZ_MAGIC, PK_TEXLZ_VERSION, (uint32_t)g_nlzi, 0 }, at = (uint32_t)(sizeof(h) + (size_t)g_nlzi * sizeof(PkTexLzEntry));
    double raw[4] = { 0 }, cmp[4] = { 0 };
    int cnt[4] = { 0 };
    FILE *f = fopen(out, "wb");
    if (!f) return 1;
    int ok = fwrite(h, sizeof(h), 1, f) == 1;
    for (int i = 0; i < g_nlzi; i++) {
        PkTexLzEntry *e = &g_lzi[i].e;
        e->offset = at;
        at += e->csize;
        raw[e->kind] += e->size; cmp[e->kind] += e->csize; cnt[e->kind]++;
        ok &= fwrite(e, sizeof(*e), 1, f) == 1;
    }
    for (int i = 0; i < g_nlzi; i++) ok &= fwrite(g_lzi[i].c, 1, g_lzi[i].e.csize, f) == g_lzi[i].e.csize;
    ok &= fclose(f) == 0;
    static const char *const kn[4] = { "smalltex", "worldtex", "Tex", "look" };
    for (int k = 0; k < 4; k++) printf("%s: %d, %.1f -> %.1f MB\n", kn[k], cnt[k], raw[k] / 1e6, cmp[k] / 1e6);
    printf("%s: %d entradas, %.1f MB%s\n", out, g_nlzi, at / 1e6, ok ? "" : " ERRO");
    return !ok;
}
