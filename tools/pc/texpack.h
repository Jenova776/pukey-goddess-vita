/* TEXPACK: grava em um arquivo as texturas que o pk_world_create carrega (materiais das malhas e das instancias), no lado
 * maximo 512, com a mesma escolha do pk_texture_load_ex (ver include/pk_texpack.h). So DXT; as outras seguem pelo jogo. */
#include "pk_convpath.h"
#include "pk_dxt.h"
#include "pk_oodle.h"
#include "pk_texpack.h"
#include "pk_zen.h"

#define TP_DIM 512
typedef struct { char path[256]; PkTexPackEntry e; uint8_t *d; } TpTex;
#define TP_MAX 4096
static TpTex g_tp[TP_MAX];
static int   g_ntp, g_tp_skip, g_ntm;
static PkTexPackMat g_tm[512];
static char  g_tm_path[512][256];

static size_t tp_bytes(int w, int h, int dxt1) { return (size_t)((w + 3) / 4) * (size_t)((h + 3) / 4) * (dxt1 ? 8 : 16); }

/* 1 = textura pronta em *t; 0 = fica de fora (nao e textura ou nao e DXT) */
static int tp_read(PkIoStore *ios, const char *conv, const char *path, int dim, TpTex *t)
{
    int idx = pk_ios_find(ios, path);
    uint8_t *b = NULL;
    size_t n = 0;
    PkZenPackage z;
    PkTexInfo ti;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) return 0;
    if (pk_zen_parse(&z, b, n) != 0) { free(b); return 0; }
    int ok = pk_zen_texture_info(&z, 0, &ti) == 0;
    int dxt1 = ok && !strcmp(ti.pixel_format, "PF_DXT1"), dxt = dxt1 || (ok && !strcmp(ti.pixel_format, "PF_DXT5"));
    if (ok && !dxt && strcmp(ti.pixel_format, "PF_B8G8R8A8") && strcmp(ti.pixel_format, "PF_G8")) {   /* .pktx do conversor */
        char cr[400], fn[700];
        const char *rel = strstr(path, "/Content/");
        pk_conv_tex_rel(rel ? rel + 9 : path, cr, sizeof(cr));
        snprintf(fn, sizeof(fn), "%s/Tex/%s", conv, cr);
        FILE *f = fopen(fn, "rb");
        uint32_t h[6];
        ok = 0;
        if (f && fread(h, 4, 6, f) == 6 && h[0] == 0x58544B50u && h[1] == 1 && (h[2] == 1 || h[2] == 5)) {
            t->d = malloc(h[5]);
            ok = t->d && fread(t->d, 1, h[5], f) == h[5];
            t->e.w = (uint16_t)h[3]; t->e.h = (uint16_t)h[4]; t->e.size = h[5]; t->e.dxt1 = h[2] == 1;
            snprintf(t->e.fmt, sizeof(t->e.fmt), "pktx%u", h[2]);
        }
        if (f) fclose(f);
    } else if (dxt) {
        int m = 0;
        while (m + 1 < ti.mip_count && (ti.mips[m].w > dim || ti.mips[m].h > dim)) m++;
        while (m > 0 && (ti.mips[m].w % 4 || ti.mips[m].h % 4)) m--;
        const PkTexMip *mp = &ti.mips[m];
        int want = 1;
        if (mp->w <= dim && mp->h <= dim)
            while (m + want < ti.mip_count && ti.mips[m + want].w >= 4 && ti.mips[m + want].h >= 4) want++;
        int chain = want > 1 && !(mp->w & (mp->w - 1)) && !(mp->h & (mp->h - 1));
        if (!chain) want = 1;
        size_t total = 0, at = 0;
        for (int i = 0; i < want; i++) total += tp_bytes(ti.mips[m + i].w, ti.mips[m + i].h, dxt1);
        t->d = malloc(total);
        t->e.w = (uint16_t)mp->w; t->e.h = (uint16_t)mp->h; t->e.dxt1 = (uint16_t)dxt1; t->e.levels = (uint16_t)(chain ? want : 0);
        t->e.size = (uint32_t)total;
        snprintf(t->e.fmt, sizeof(t->e.fmt), "%.11s", ti.pixel_format);
        char ub[512];
        snprintf(ub, sizeof(ub), "%.*s.ubulk", (int)(strlen(path) - 7), path);
        for (int i = 0; i < want && ok; i++) {
            const PkTexMip *q = &ti.mips[m + i];
            size_t qb = tp_bytes(q->w, q->h, dxt1);
            ok = (int64_t)qb == q->size;
            uint8_t *own = NULL;
            const uint8_t *px = b + (q->inline_offset >= 0 ? q->inline_offset : 0);
            if (ok && q->inline_offset < 0) {
                int bi = pk_ios_find(ios, ub);
                px = own = malloc(qb + PK_OODLE_SAFE_SPACE);
                ok = bi >= 0 && pk_ios_read(ios, (uint32_t)bi, (uint64_t)q->bulk_offset, own, qb) == 0;
            }
            if (ok && chain) pk_swizzle_blocks(t->d + at, px, (unsigned)(q->w + 3) / 4, (unsigned)(q->h + 3) / 4, dxt1 ? 8 : 16, 1);
            else if (ok && (q->w > dim || q->h > dim)) {
                int nw, nh;
                size_t nb;
                free(t->d);
                t->d = pk_dxt_reduce(px, q->w, q->h, dxt1, pk_dxt_reduce_factor(q->w, q->h, dim), &nw, &nh, &nb);
                ok = t->d != NULL;
                t->e.w = (uint16_t)nw; t->e.h = (uint16_t)nh; t->e.size = (uint32_t)nb;
            } else if (ok) memcpy(t->d, px, qb);
            at += qb;
            free(own);
        }
    } else ok = 0;
    pk_zen_free(&z);
    free(b);
    if (!ok) { free(t->d); t->d = NULL; }
    return ok;
}

static void tp_mat(PkIoStore *ios, const PkSchema *s, const char *conv, const char *mat)
{
    PkMaterial M;
    char p[256];
    for (int i = 0; i < g_ntm; i++) if (!strcmp(g_tm_path[i], mat)) return;
    if (!mat[0]) return;
    memset(&M, 0, sizeof(M));
    if (pk_mat_resolve(ios, s, mat, &M) != 0) return;
    if (g_ntm >= (int)(sizeof(g_tm) / sizeof(g_tm[0]))) { printf("TEXPACK cheio (materiais)\n"); return; }
    snprintf(g_tm_path[g_ntm], sizeof(g_tm_path[0]), "%s", mat);
    g_tm[g_ntm].hash = pk_light_hash(mat);
    for (int i = 0; i < g_ntm; i++) if (g_tm[i].hash == g_tm[g_ntm].hash) { printf("ERRO: hash repetido %s\n", mat); exit(1); }
    g_tm[g_ntm++].m = M;
    if (!M.base_tex[0]) return;
    pk_game_path_to_ios(M.base_tex, p, sizeof(p));
    for (int i = 0; i < g_ntp; i++) if (!strcmp(g_tp[i].path, p)) return;
    if (g_ntp >= (int)(sizeof(g_tp) / sizeof(g_tp[0]))) { printf("TEXPACK cheio\n"); return; }
    TpTex *t = &g_tp[g_ntp++];
    memset(t, 0, sizeof(*t));
    snprintf(t->path, sizeof(t->path), "%s", p);
    t->e.hash = pk_light_hash(p);
    if (!tp_read(ios, conv, p, TP_DIM, t)) { g_tp_skip++; printf("fica de fora: %s\n", p); }
}

static int tp_cmp(const void *a, const void *b) { return strcmp(((const TpTex *)a)->path, ((const TpTex *)b)->path); }

static int tp_write(const char *out, uint32_t dim)
{
    if (!dim) qsort(g_tp, (size_t)g_ntp, sizeof(g_tp[0]), tp_cmp);   /* arquivos vizinhos no jogo ficam vizinhos aqui */
    uint32_t n = 0, at;
    for (int i = 0; i < g_ntp; i++) {
        if (!g_tp[i].d) continue;
        for (int k = 0; k < i; k++) if (g_tp[k].d && g_tp[k].e.hash == g_tp[i].e.hash) { printf("ERRO: hash repetido %s\n", g_tp[i].path); return 1; }
        n++;
    }
    at = (PK_TEXPACK_HEADER + n * (uint32_t)sizeof(PkTexPackEntry) + (uint32_t)g_ntm * (uint32_t)sizeof(PkTexPackMat) + 63) & ~63u;
    FILE *f = fopen(out, "wb");
    if (!f) return 1;
    uint32_t h[PK_TEXPACK_HEADER / 4] = { PK_TEXPACK_MAGIC, PK_TEXPACK_VERSION, dim, n, (uint32_t)g_ntm, sizeof(PkTexPackMat) };
    int ok = fwrite(h, sizeof(h), 1, f) == 1, reduced = 0;
    for (int i = 0; i < g_ntp; i++) {
        if (!g_tp[i].d) continue;
        g_tp[i].e.offset = at;
        at = (at + g_tp[i].e.size + 63) & ~63u;
        reduced += !g_tp[i].e.levels;
        ok &= fwrite(&g_tp[i].e, sizeof(PkTexPackEntry), 1, f) == 1;
    }
    ok &= fwrite(g_tm, sizeof(PkTexPackMat), (size_t)g_ntm, f) == (size_t)g_ntm;
    for (int i = 0; i < g_ntp; i++)
        if (g_tp[i].d) ok &= fseek(f, (long)g_tp[i].e.offset, SEEK_SET) == 0 && fwrite(g_tp[i].d, 1, g_tp[i].e.size, f) == g_tp[i].e.size;
    ok &= fclose(f) == 0;
    printf("%s: %d materiais, %u texturas (%d sem mips), %d de fora, %.1f MB%s\n", out, g_ntm, n, reduced, g_tp_skip, at / 1e6, ok ? "" : " ERRO");
    return !ok;
}

static int texpack(PkIoStore *ios, const PkSchema *s, const PkScene *sc, const char *out, const char *conv)
{
    for (int i = 0; i < sc->nmeshes; i++) {
        const PkSceneMesh *m = &sc->meshes[i];
        int seen = 0;
        for (int k = 0; k < i && !seen; k++) seen = !strcmp(sc->meshes[k].mesh, m->mesh);
        char p[256];
        uint8_t *b = NULL;
        size_t n = 0;
        pk_game_path_to_ios(m->mesh, p, sizeof(p));
        int idx = seen ? -1 : pk_ios_find(ios, p);
        PkZenPackage z;
        PkMeshData md;
        if (idx >= 0 && pk_ios_read_all(ios, (uint32_t)idx, &b, &n) == 0 && pk_zen_parse(&z, b, n) == 0) {
            if (pk_smesh_parse_pkg(s, &z, &md) == 0) {
                for (int k = 0; k < md.nmats; k++) tp_mat(ios, s, conv, md.mats[k]);
                pk_smesh_free(&md);
            }
            pk_zen_free(&z);
        }
        free(b);
        for (int k = 0; k < m->nover; k++) tp_mat(ios, s, conv, m->over[k]);
    }
    return tp_write(out, TP_DIM);
}

static void ts_add(const char *key, PkTexPackEntry e, uint8_t *d)
{
    if (g_ntp >= TP_MAX) { printf("TEXSMALL cheio\n"); exit(1); }
    TpTex *t = &g_tp[g_ntp++];
    snprintf(t->path, sizeof(t->path), "%s", key);
    t->e = e;
    t->e.hash = pk_light_hash(key);
    t->d = d;
}

/* fatias de um Texture2DArray, como no pk_texture_load_array */
static int ts_array(const PkZenPackage *z, const uint8_t *b, const char *path)
{
    PkTexInfo t;
    int rc = -1;
    for (uint32_t e = 0; e < z->export_count && rc; e++) rc = pk_zen_texture_info(z, e, &t);
    if (rc) return 0;
    const PkTexMip *mp = &t.mips[0];
    int slices = (int)(t.packed & 0x3FFFFFFFu), dxt1 = !strcmp(t.pixel_format, "PF_DXT1"), dxt = dxt1 || !strcmp(t.pixel_format, "PF_DXT5");
    int bgra = !strcmp(t.pixel_format, "PF_B8G8R8A8");
    size_t sb = bgra ? (size_t)mp->w * mp->h * 4 : tp_bytes(mp->w, mp->h, dxt1);
    if ((!dxt && !bgra) || slices < 1 || mp->inline_offset < 0 || (int64_t)(sb * slices) != mp->size) return 0;
    int dim = bgra ? PK_TEXSMALL_NUM : PK_TEXSMALL_ARR;
    for (int i = 0; i < slices; i++) {
        PkTexPackEntry e = { 0 };
        const uint8_t *px = b + mp->inline_offset + sb * (size_t)i;
        int nw, nh;
        size_t nb;
        uint8_t *d = bgra ? pk_bgra_reduce(px, mp->w, mp->h, dim, &nw, &nh)
                          : pk_dxt_reduce(px, mp->w, mp->h, dxt1, pk_dxt_reduce_factor(mp->w, mp->h, dim), &nw, &nh, &nb);
        if (!d) { printf("sem memoria\n"); exit(1); }
        char key[320];
        snprintf(key, sizeof(key), "%s#%d@%d", path, i, dim);
        e.w = (uint16_t)nw; e.h = (uint16_t)nh; e.dxt1 = (uint16_t)(bgra ? 2 : dxt1); e.size = (uint32_t)(bgra ? (size_t)nw * nh * 4 : nb);
        snprintf(e.fmt, sizeof(e.fmt), "%.11s", t.pixel_format);
        ts_add(key, e, d);
    }
    return slices;
}

/* DXT de qualquer lado -> nw x nh (potencias de 2) com swizzle, por media de area ponderada pelo alfa */
static uint8_t *ts_resample(const uint8_t *src, int w, int h, int dxt1, int nw, int nh)
{
    int bs = dxt1 ? 8 : 16, bw = (w + 3) / 4;
    uint8_t *px = malloc((size_t)w * h * 4), *lin = malloc(tp_bytes(nw, nh, dxt1)), *out = malloc(tp_bytes(nw, nh, dxt1));
    if (!px || !lin || !out) { printf("sem memoria\n"); exit(1); }
    for (int y = 0; y < h; y += 4)
        for (int x = 0; x < w; x += 4) {
            uint8_t b[16][4];
            pk_dxt_decode_block(src + ((size_t)(y / 4) * bw + x / 4) * bs, dxt1, b);
            for (int i = 0; i < 16; i++)
                if (x + (i & 3) < w && y + (i >> 2) < h) memcpy(px + ((size_t)(y + (i >> 2)) * w + x + (i & 3)) * 4, b[i], 4);
        }
    double fx = (double)w / nw, fy = (double)h / nh;
    for (int by = 0; by < nh / 4; by++)
        for (int bx = 0; bx < nw / 4; bx++) {
            uint8_t b[16][4];
            for (int i = 0; i < 16; i++) {
                double x0 = (bx * 4 + (i & 3)) * fx, x1 = x0 + fx, y0 = (by * 4 + (i >> 2)) * fy, y1 = y0 + fy, c[3] = { 0, 0, 0 }, al = 0, n = 0;
                for (int y = (int)y0; y < h && y < y1; y++)
                    for (int x = (int)x0; x < w && x < x1; x++) {
                        double cx = (x + 1 < x1 ? x + 1 : x1) - (x > x0 ? x : x0), cy = (y + 1 < y1 ? y + 1 : y1) - (y > y0 ? y : y0), k = cx * cy;
                        const uint8_t *q = px + ((size_t)y * w + x) * 4;
                        for (int j = 0; j < 3; j++) c[j] += q[j] * k * q[3];
                        al += k * q[3];
                        n += k;
                    }
                for (int j = 0; j < 3; j++) b[i][j] = al > 0 ? (uint8_t)(c[j] / al + 0.5) : 0;
                b[i][3] = n > 0 ? (uint8_t)(al / n + 0.5) : 0;
            }
            pk_dxt_encode_block((const uint8_t (*)[4])b, dxt1, lin + ((size_t)by * (nw / 4) + bx) * bs);
        }
    pk_swizzle_blocks(out, lin, (unsigned)nw / 4, (unsigned)nh / 4, (unsigned)bs, 1);
    free(px);
    free(lin);
    return out;
}

/* Quadros dos efeitos e dos fantasmas (.pktx de lado qualquer): lado potencia de 2, swizzle pronto. No Vita cada um custava ~190 ms
 * (arquivo solto + conversao do vitaGL). Efeito em tela cheia (CONFUSE, 34 quadros vivos ao mesmo tempo): 1 MB -> 256 KB cada. */
static int ts_frames(PkIoStore *ios, const char *conv, const char *path)
{
    int ghost = strstr(path, "/Art/Character/Ghost/Texture/") != NULL;
    if (!ghost && !strstr(path, "/Art/Effect/TrickEffect/Texture/")) return 0;
    int dim = strstr(path, "TRICKEFFECT_CONFUSE") ? PK_TEXSMALL_UI : PK_TEXSMALL_WORLD, side = ghost ? 1024 : 512;
    TpTex t;
    memset(&t, 0, sizeof(t));
    int rc;
    #pragma omp critical(ts_io)
    rc = tp_read(ios, conv, path, dim, &t);
    if (!rc) return 0;
    if (strncmp(t.e.fmt, "pktx", 4)) { free(t.d); return 0; }
    uint8_t *d = ts_resample(t.d, t.e.w, t.e.h, t.e.dxt1, side, side);
    free(t.d);
    t.e.w = t.e.h = (uint16_t)side;
    t.e.levels = 1;
    t.e.size = (uint32_t)tp_bytes(side, side, t.e.dxt1);
    char key[320];
    snprintf(key, sizeof(key), "%s@%d", path, dim);
    #pragma omp critical(ts_put)
    ts_add(key, t.e, d);
    return 1;
}

/* TEXSMALL: tudo que o motor reduziria ao carregar (ver pk_texpack.h) */
static int texsmall(PkIoStore *ios, const char *out, const char *conv)
{
    int narr = 0, nfr = 0;
    size_t by[2] = { 0, 0 };
    #pragma omp parallel for schedule(dynamic)
    for (uint32_t i = 0; i < ios->file_count; i++) {
        const char *path = ios->files[i].path, *name = strrchr(path, '/');
        size_t len = strlen(path);
        uint8_t *b = NULL;
        size_t n = 0;
        PkZenPackage z;
        PkTexInfo ti;
        if (len < 7 || strcmp(path + len - 7, ".uasset") || !strncmp(path, "Engine/", 7)) continue;
        int is_arr = name && (!strncmp(name, "/T2DArray_", 10) || !strncmp(name, "/T2DA_", 6));
        int rc;
        #pragma omp critical(ts_io)
        rc = pk_ios_read_all(ios, ios->files[i].toc_index, &b, &n);
        if (rc != 0 || pk_zen_parse(&z, b, n) != 0) { free(b); continue; }
        if (is_arr) {
            #pragma omp critical(ts_put)
            narr += ts_array(&z, b, path) > 0;
        } else if (pk_zen_texture_info(&z, 0, &ti) != 0) {
        } else if (ts_frames(ios, conv, path)) {
            #pragma omp atomic
            nfr++;
        } else if (!strcmp(ti.pixel_format, "PF_B8G8R8A8") && ti.mip_count == 1 && ti.mips[0].inline_offset >= 0 && strstr(path, "/Art/UI/") &&
                   (ti.mips[0].w > PK_TEXSMALL_UI || ti.mips[0].h > PK_TEXSMALL_UI)) {   /* caixa de fala 1970x660: 5 MB sem compressao */
            PkTexPackEntry e = { 0 };
            int nw, nh;
            uint8_t *d = pk_bgra_reduce(b + ti.mips[0].inline_offset, ti.mips[0].w, ti.mips[0].h, PK_TEXSMALL_UI, &nw, &nh);
            if (!d) { printf("sem memoria\n"); exit(1); }
            char key[320];
            snprintf(key, sizeof(key), "%s@%d", path, PK_TEXSMALL_UI);
            e.w = (uint16_t)nw; e.h = (uint16_t)nh; e.dxt1 = 2; e.size = (uint32_t)nw * (uint32_t)nh * 4;
            snprintf(e.fmt, sizeof(e.fmt), "%.11s", ti.pixel_format);
            #pragma omp critical(ts_put)
            {
                ts_add(key, e, d);
                printf("BGRA %dx%d -> %dx%d: %s\n", ti.mips[0].w, ti.mips[0].h, nw, nh, path);
            }
        } else if (!strncmp(ti.pixel_format, "PF_DXT", 6)) {
            static const int dims[2] = { PK_TEXSMALL_WORLD, PK_TEXSMALL_UI };
            for (int k = 0; k < 2; k++) {
                int m = 0, dim = k && strstr(path, "/Art/Character/Fam/") && strstr(path, "_2K") ? PK_TEXSMALL_FAM2K : dims[k];
                while (m + 1 < ti.mip_count && (ti.mips[m].w > dim || ti.mips[m].h > dim)) m++;
                while (m > 0 && (ti.mips[m].w % 4 || ti.mips[m].h % 4)) m--;
                if (ti.mips[m].w <= dim && ti.mips[m].h <= dim) continue;   /* tem mip menor: segue pelo jogo */
                TpTex t;
                memset(&t, 0, sizeof(t));
                #pragma omp critical(ts_io)
                rc = tp_read(ios, conv, path, dim, &t);
                #pragma omp critical(ts_put)
                if (rc) {
                    char key[320];
                    snprintf(key, sizeof(key), "%s@%d", path, dim);
                    ts_add(key, t.e, t.d);
                    by[k] += t.e.size;
                } else printf("fica de fora: %s\n", path);
            }
        }
        pk_zen_free(&z);
        free(b);
    }
    printf("%d quadros de efeitos e fantasmas em potencia de 2\n", nfr);
    printf("%d Texture2DArray; %.1f MB no lado %d, %.1f MB no lado %d\n", narr, by[0] / 1e6, PK_TEXSMALL_WORLD, by[1] / 1e6, PK_TEXSMALL_UI);
    return tp_write(out, 0);
}
