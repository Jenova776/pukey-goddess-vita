#include "pk_texture.h"
#include "pk_file.h"
#include "pk_light.h"
#include "pk_texpack.h"
#include "pk_convpath.h"
#include "pk_dxt.h"
#include "pk_texlz.h"

#include <stdlib.h>
#include <string.h>
#include <vitaGL.h>
#include <psp2/gxm.h>

#include "pk_log.h"
#include "pk_oodle.h"
#include "pk_prefetch.h"
#include "pk_zen.h"

static int mip_bytes(const char *fmt, int w, int h, size_t *out) {
    size_t bw = (size_t)(w + 3) / 4, bh = (size_t)(h + 3) / 4;
    if (!strcmp(fmt, "PF_DXT1")) *out = bw * bh * 8;
    else if (!strcmp(fmt, "PF_DXT5")) *out = bw * bh * 16;
    else if (!strcmp(fmt, "PF_B8G8R8A8")) *out = (size_t)w * h * 4;
    else if (!strcmp(fmt, "PF_G8")) *out = (size_t)w * h;
    else return -1;
    return 0;
}

/* Textura convertida no PC (tools/pc/tex_convert.c): conv/Tex/<caminho sem "<Projeto>/Content/">.pktx,
 * com os niveis fundos juntados por '+' (pk_convpath.h) */
static void pktx_name(const char *path, char *fn, size_t cap)
{
    const char *rel = strstr(path, "/Content/");
    rel = rel ? rel + 9 : path;
    char cr[400];
    pk_conv_tex_rel(rel, cr, sizeof(cr));
    snprintf(fn, cap, PK_DATA_DIR "/conv/Tex/%s", cr);
}

/* arquivo inteiro na RAM (malloc); 0 ok */
static int read_pktx(const char *fn, uint8_t **out, size_t *size, int sliced)
{
    PkFile *f = pk_file_open(fn);
    if (!f) return -10;
    int64_t n = pk_file_size(f);
    uint8_t *b = n > 24 && n < (64 << 20) ? (uint8_t *)malloc((size_t)n) : NULL;
    int rc = b && (sliced ? pk_pf_read_file(f, 0, b, (size_t)n) : pk_file_read_at(f, 0, b, (size_t)n)) == 0 ? 0 : -12;
    pk_file_close(f);
    if (rc) { free(b); return rc; }
    *out = b;
    *size = (size_t)n;
    return 0;
}

static void dxt_upload(GLuint tex, int dxt1, int w, int h, const uint8_t *px, size_t n, PkTexture *out);

/* sobe e libera o arquivo lido */
static int upload_pktx(const char *path, uint8_t *b, size_t size, PkTexture *out)
{
    uint32_t h[6];
    memcpy(h, b, sizeof(h));
    if (h[0] != 0x58544B50u || h[1] != 1) { free(b); return -11; }
    if (h[5] > size - 24) { free(b); return -12; }
    const uint8_t *data = b + 24;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (h[2] == 1 || h[2] == 5)
        dxt_upload(tex, h[2] == 1, (int)h[3], (int)h[4], data, h[5], out);
    else
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, (GLsizei)h[3], (GLsizei)h[4], 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, data);
    free(b);
    out->gl_id = tex;
    out->w = (int32_t)h[3];
    out->h = (int32_t)h[4];
    snprintf(out->pixel_format, sizeof(out->pixel_format), "pktx%u", (unsigned)h[2]);
    pk_logf("[TEX] %s: convertida (pktx fmt %u) %ux%u", path, (unsigned)h[2], (unsigned)h[3], (unsigned)h[4]);
    return 0;
}

/* .pktx dentro do texlz.bin (so existe para formato que o Vita nao le) ou NULL */
static const PkTexLzEntry *pktx_lz(const char *path)
{
    char cr[400];
    const char *rel = strstr(path, "/Content/");
    pk_conv_tex_rel(rel ? rel + 9 : path, cr, sizeof(cr));
    return pk_texlz_find(PK_LZ_PKTX, pk_light_hash(cr));
}

static int load_pktx(const char *path, PkTexture *out)
{
    char fn[512];
    uint8_t *b;
    size_t n;
    const PkTexLzEntry *z = pktx_lz(path);
    if (z && z->size > 24 && (b = pk_texlz_read(z, 0))) return upload_pktx(path, b, z->size, out);
    pktx_name(path, fn, sizeof(fn));
    int rc = read_pktx(fn, &b, &n, 0);
    if (rc == -10) pk_logf("[TEX] %s nao existe: rode o conversor (tools/pc/tex_convert)", fn);
    return rc ? rc : upload_pktx(path, b, n, out);
}

/* Le o pacote; se so o comeco ja diz que o formato nao e do Vita (BC7...), devolve 1 sem ler o resto (varios MB que nao servem). */
#define PKG_HEAD 65536u
static int read_pkg(PkIoStore *ios, int idx, uint8_t **out, size_t *size)
{
    const size_t n = (size_t)ios->chunks[idx].length;
    if (n <= 2 * PKG_HEAD) return pk_ios_read_all(ios, (uint32_t)idx, out, size);
    uint8_t *b = (uint8_t *)malloc(n + PK_OODLE_SAFE_SPACE);
    if (!b) return -1;
    if (pk_ios_read(ios, (uint32_t)idx, 0, b, PKG_HEAD) != 0) { free(b); return -1; }
    PkZenPackage z;
    PkTexInfo t;
    size_t e;
    memset(&t, 0, sizeof(t));
    if (pk_zen_parse_partial(&z, b, PKG_HEAD) == 0) {
        (void)pk_zen_texture_info(&z, 0, &t);   /* falha nos mips que nao foram lidos; o formato ja saiu */
        int foreign = !strncmp(t.pixel_format, "PF_", 3) && mip_bytes(t.pixel_format, 4, 4, &e) != 0;
        if (foreign) { pk_zen_free(&z); free(b); return 1; }
    }
    pk_zen_free(&z);
    if (pk_ios_read(ios, (uint32_t)idx, PKG_HEAD, b + PKG_HEAD, n - PKG_HEAD) != 0) { free(b); return -1; }
    *out = b;
    *size = n;
    return 0;
}


static int is_pot(int v) { return v > 0 && !(v & (v - 1)); }

static int g_swz_yfirst = 1, g_swz_ok = -1;   /* variante 1 = igual ao vitaGL (autoteste no Vita3K) */

/* Compara o swizzle proprio com o do vitaGL (sobe via glCompressedTexImage2D, espera a GPU e le de volta).
 * No Vita3K a transferencia e imediata, entao o resultado e confiavel la. */
int pk_texture_swizzle_selftest(void)
{
    static const int dims[][3] = { { 64, 64, 1 }, { 128, 32, 1 }, { 32, 128, 5 }, { 512, 512, 1 }, { 8, 8, 5 } };
    int pass[2] = { 0, 0 }, total = 0;
    for (unsigned d = 0; d < sizeof(dims) / sizeof(dims[0]); d++) {
        int w = dims[d][0], h = dims[d][1], dxt1 = dims[d][2] == 1, bs = dxt1 ? 8 : 16;
        unsigned bw = (unsigned)w / 4, bh = (unsigned)h / 4;
        size_t n = (size_t)bw * bh * bs;
        uint8_t *src = (uint8_t *)malloc(n), *mine = (uint8_t *)malloc(n);
        if (!src || !mine) { free(src); free(mine); return -1; }
        uint32_t r = 0x12345678u + (uint32_t)d;
        for (size_t i = 0; i < n; i++) { r = r * 1664525u + 1013904223u; src[i] = (uint8_t)(r >> 24); }
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, dxt1 ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT,
                               w, h, 0, (GLsizei)n, src);
        sceGxmTransferFinish();
        glFinish();
        const uint8_t *vgl = (const uint8_t *)vglGetTexDataPointer(GL_TEXTURE_2D);
        total++;
        for (int v = 0; v < 2; v++) {
            pk_swizzle_blocks(mine, src, bw, bh, (unsigned)bs, v);
            int ok = vgl && memcmp(mine, vgl, n) == 0;
            pass[v] += ok;
            pk_logf("[TEX] autoteste swizzle %dx%d %s variante %d: %s", w, h, dxt1 ? "DXT1" : "DXT5", v,
                    ok ? "IGUAL" : "diferente");
        }
        glDeleteTextures(1, &t);
        free(src);
        free(mine);
    }
    g_swz_ok = pass[0] == total ? 0 : (pass[1] == total ? 1 : -1);
    if (g_swz_ok >= 0) g_swz_yfirst = g_swz_ok;
    pk_logf("[TEX] autoteste swizzle: variante0 %d/%d, variante1 %d/%d -> %s", pass[0], total, pass[1], total,
            g_swz_ok >= 0 ? "ok" : "NENHUMA bate (no Vita real pode ser a transferencia assincrona)");
    return g_swz_ok;
}

/* Monta a cadeia DXT inteira na CPU (swizzle proprio, igual ao do vitaGL) num buffer do vitaGL e aponta a textura
 * para ela. O vitaGL so criou o objeto com um dummy 4x4. NAO copia nada da memoria das texturas do vitaGL: o swizzle
 * dele roda na GPU (sceGxmTransferCopy) sem esperar, e copiar/liberar essa memoria dava lixo no Vita real.
 * vglOverloadTexDataPointer: o vitaGL passa a ser dono da cadeia (glDeleteTextures libera). O dummy (8/16 B) vaza
 * de proposito: a transferencia dele pode estar pendente. */
static int attach_chain(GLuint tex, uint8_t *chain, int n, int w, int h, PkTexture *out)
{
    glBindTexture(GL_TEXTURE_2D, tex);
    SceGxmTexture *gxm = vglGetGxmTexture(GL_TEXTURE_2D);
    if (!gxm) { vglFree(chain); return -1; }
    SceGxmTextureFormat fmt = sceGxmTextureGetFormat(gxm);
    if (sceGxmTextureInitSwizzled(gxm, chain, fmt, (unsigned)w, (unsigned)h, (unsigned)n) < 0) { vglFree(chain); return -4; }
    sceGxmTextureSetMinFilter(gxm, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(gxm, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMipFilter(gxm, SCE_GXM_TEXTURE_MIP_FILTER_DISABLED);   /* = LINEAR_MIPMAP_NEAREST */
    vglOverloadTexDataPointer(GL_TEXTURE_2D, chain);
    out->chain = chain;
    return 0;
}

static int build_chain(GLuint tex, int dxt1, uint8_t **host, const size_t *sz, int n, int w, int h, PkTexture *out)
{
    unsigned bs = dxt1 ? 8 : 16;
    size_t total = 0;
    for (int i = 0; i < n; i++) total += sz[i];
    uint8_t *chain = (uint8_t *)vglMemalign(256, (uint32_t)total);
    if (!chain) return -2;
    size_t off = 0;
    unsigned lw = (unsigned)w, lh = (unsigned)h;
    for (int i = 0; i < n; i++) {
        unsigned bw = (lw + 3) / 4, bh = (lh + 3) / 4;
        if ((size_t)bw * bh * bs != sz[i]) { vglFree(chain); return -3; }
        pk_swizzle_blocks(chain + off, host[i], bw, bh, bs, g_swz_yfirst);
        off += sz[i];
        lw = lw > 1 ? lw / 2 : 1;
        lh = lh > 1 ? lh / 2 : 1;
    }
    return attach_chain(tex, chain, n, w, h, out);
}

/* DXT de um nivel, na textura ja criada; px pode ser liberado na volta. Com os 2 lados potencia de 2 o vitaGL reordena na GPU lendo de px sem
 * esperar: liberar px logo depois dava lixo ou imagem vazia no Vita real (almas do menu de pausa, 25/12), nunca no Vita3K. Aqui a CPU reordena. */
static void dxt_upload(GLuint tex, int dxt1, int w, int h, const uint8_t *px, size_t n, PkTexture *out)
{
    const GLenum f = dxt1 ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
    const int pot = is_pot(w) && is_pot(h);
    glBindTexture(GL_TEXTURE_2D, tex);
    if (pot && w >= 4 && h >= 4) {
        static const uint8_t dummy[16];
        uint8_t *host = (uint8_t *)px;
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, f, 4, 4, 0, dxt1 ? 8 : 16, dummy);
        int rc = build_chain(tex, dxt1, &host, &n, 1, w, h, out);
        if (rc == 0) return;
        pk_logf("[TEX] textura %dx%d: reordenar na CPU falhou (%d), vai pela GPU", w, h, rc);
    }
    glCompressedTexImage2D(GL_TEXTURE_2D, 0, f, w, h, 0, (GLsizei)n, px);
    if (pot) sceGxmTransferFinish();
}

int pk_texture_load(PkIoStore *ios, const char *path, int max_dim, PkTexture *out) {
    return pk_texture_load_ex(ios, path, max_dim, 0, out);
}

/* Pacotes de texturas prontas (pk_texpack.h): 0 = worldtex.bin, 1 = smalltex.bin */
typedef struct {
    PkFile         *f;
    PkTexPackEntry *e;
    PkTexPackMat   *m;
    uint32_t        n, dim, nm;
} TexPack;
static TexPack g_pack, g_small;
static int g_lz_on;

static void pack_close(TexPack *p)
{
    if (p->f) pk_file_close(p->f);
    free(p->e);
    free(p->m);
    memset(p, 0, sizeof(*p));
}

static void pack_open(TexPack *p, const char *path, const char *mode)
{
    uint32_t h[PK_TEXPACK_HEADER / 4];
    pack_close(p);
    p->f = pk_file_open(path);
    if (!p->f) { pk_logf("[TEX] sem %s: texturas lidas do jogo (carga mais lenta)", path); return; }
    if (pk_file_read_at(p->f, 0, h, sizeof(h)) != 0 || h[0] != PK_TEXPACK_MAGIC || h[1] != PK_TEXPACK_VERSION || !h[3] || h[3] > 4096 ||
        h[4] > 4096 || h[5] != sizeof(*p->m) || !(p->m = malloc((h[4] + 1) * sizeof(*p->m))) ||
        pk_file_read_at(p->f, (int64_t)(sizeof(h) + h[3] * sizeof(*p->e)), p->m, h[4] * sizeof(*p->m)) != 0 ||
        !(p->e = malloc(h[3] * sizeof(*p->e))) || pk_file_read_at(p->f, sizeof(h), p->e, h[3] * sizeof(*p->e)) != 0) {
        pk_logf("[TEX] %s recusado: rodar o light_bake %s de novo", path, mode);
        pack_close(p);
        return;
    }
    p->dim = h[2];
    p->n = h[3];
    p->nm = h[4];
    pk_logf("[TEX] %s: %u texturas e %u materiais prontos", path, (unsigned)p->n, (unsigned)p->nm);
}

void pk_texture_pack_open(const char *path) { pack_open(&g_pack, path, "TEXPACK"); }
void pk_texture_pack_close(void) { pack_close(&g_pack); }
void pk_texture_small_open(const char *path) { pack_open(&g_small, path, "TEXSMALL"); }
int pk_texture_lz_on(void) { return g_lz_on; }
void pk_texture_lz_open(const char *path)
{
    int rc = pk_texlz_open(path);
    g_lz_on = rc == 0;
    pk_logf(rc == 0 ? "[TEX] %s: texturas comprimidas" : rc == -1 ? "[TEX] sem %s: texturas lidas dos outros arquivos (carga mais lenta)"
                                                                 : "[TEX] %s recusado: rodar o light_bake TEXLZ de novo", path);
}

const PkMaterial *pk_texture_pack_mat(const char *game_path)
{
    uint32_t hash = pk_light_hash(game_path);
    for (uint32_t i = 0; i < g_pack.nm; i++) if (g_pack.m[i].hash == hash) return &g_pack.m[i].m;
    return NULL;
}

/* onde esta a textura: no pacote (e) e/ou comprimida no texlz.bin (z) */
typedef struct { PkTexPackEntry e; const PkTexLzEntry *z; int raw; } TexSrc;

static int pack_find(const TexPack *p, const char *path, TexSrc *s)
{
    uint32_t hash = pk_light_hash(path);
    s->raw = 0;
    for (uint32_t i = 0; i < p->n && !s->raw; i++) if (p->e[i].hash == hash) { s->e = p->e[i]; s->raw = 1; }
    const PkTexLzEntry *z = s->z = pk_texlz_find(p == &g_small ? PK_LZ_SMALL : PK_LZ_WORLD, hash);
    if (!z) return s->raw;
    if (s->raw) {   /* arquivos de geracoes diferentes: vale o pacote */
        if (z->size != s->e.size || z->w != s->e.w || z->h != s->e.h || z->levels != s->e.levels || z->dxt1 != s->e.dxt1) s->z = NULL;
        return 1;
    }
    s->e = (PkTexPackEntry){ .hash = hash, .size = z->size, .w = z->w, .h = z->h, .levels = z->levels, .dxt1 = z->dxt1 };
    memcpy(s->e.fmt, z->fmt, sizeof(s->e.fmt));
    return 1;
}

static int small_on(void) { return g_small.f || g_lz_on; }

/* bytes da textura (malloc) ou NULL */
static uint8_t *src_read(const TexPack *p, const TexSrc *s, int sliced)
{
    uint8_t *d = s->z ? pk_texlz_read(s->z, sliced) : NULL;
    if (d || !s->raw || !(d = (uint8_t *)malloc(s->e.size))) return d;
    if ((sliced ? pk_pf_read_file(p->f, s->e.offset, d, s->e.size) : pk_file_read_at(p->f, s->e.offset, d, s->e.size)) == 0) return d;
    free(d);
    return NULL;
}

/* ---- leitura adiantada (pk_prefetch.h): so le do cartao para a RAM; quem sobe a textura continua sendo a thread do jogo */
#define KIND_SMALL 1
#define KIND_PKTX  2
static PkIoStore *g_pf_ios;

static void small_job(const char *key, int arg)
{
    (void)arg;
    TexSrc s;
    uint8_t *d = pack_find(&g_small, key, &s) ? src_read(&g_small, &s, 1) : NULL;
    if (d) pk_pf_put(pk_pf_key(key, KIND_SMALL), d, s.e.size, 0);
}

static void tex_job(const char *path, int arg)
{
    (void)arg;
    uint8_t *b;
    size_t n;
    const PkTexLzEntry *z = pktx_lz(path);
    if (z) {
        if ((b = pk_texlz_read(z, 1))) pk_pf_put(pk_pf_key(path, KIND_PKTX), b, z->size, 0);
        return;
    }
    int idx = pk_ios_find(g_pf_ios, path);
    if (idx < 0 || g_pf_ios->chunks[idx].length > (12u << 20)) return;
    if (g_pf_ios->chunks[idx].length > 2 * PKG_HEAD) pk_pf_head((uint32_t)idx, PKG_HEAD);
    int rc = read_pkg(g_pf_ios, idx, &b, &n);
    if (rc == 0) free(b);   /* nativa: o que e pequeno ficou guardado pelo pk_ios_read */
    if (rc != 1) return;
    char fn[512];
    pktx_name(path, fn, sizeof(fn));
    if (read_pktx(fn, &b, &n, 1) == 0) pk_pf_put(pk_pf_key(path, KIND_PKTX), b, n, 0);
}

void pk_texture_prefetch(PkIoStore *ios, const char *path, int max_dim)
{
    char key[400];
    TexSrc s;
    g_pf_ios = ios;
    snprintf(key, sizeof(key), "%s@%d", path, max_dim);
    if (small_on() && pack_find(&g_small, key, &s)) pk_pf_job(pk_pf_key(key, KIND_SMALL), small_job, key, 0);
    else pk_pf_job(pk_pf_key(path, KIND_PKTX), tex_job, path, 0);
}

int pk_texture_ready(const char *path, int max_dim)
{
    char key[400];
    snprintf(key, sizeof(key), "%s@%d", path, max_dim);
    return pk_pf_has(pk_pf_key(key, KIND_SMALL)) || pk_pf_has(pk_pf_key(path, KIND_PKTX));
}

static void head_job(const char *path, int arg)
{
    int idx = pk_ios_find(g_pf_ios, path);
    if (idx >= 0) pk_pf_head((uint32_t)idx, (uint32_t)arg);
}

void pk_texture_prefetch_array(PkIoStore *ios, const char *path, int max_dim, int max_slices)
{
    char key[400];
    TexSrc s;
    g_pf_ios = ios;
    pk_pf_job(pk_pf_key(path, 3), head_job, path, PKG_HEAD);   /* mapa quadro -> fatia */
    for (int i = 0; small_on() && i < max_slices; i++) {
        snprintf(key, sizeof(key), "%s#%d@%d", path, i, max_dim);
        if (!pack_find(&g_small, key, &s)) return;
        pk_pf_job(pk_pf_key(key, KIND_SMALL), small_job, key, 0);
    }
}

/* 0 ok; -1 nao esta no pacote; outro <0 = falhou (ja logado) */
static int pack_load(const TexPack *p, const char *path, PkTexture *out)
{
    TexSrc s;
    if (!pack_find(p, path, &s) || (s.e.levels && !g_swz_yfirst)) return -1;
    const PkTexPackEntry *e = &s.e;
    size_t rn = 0;
    uint8_t *ram = p == &g_small ? (uint8_t *)pk_pf_take(pk_pf_key(path, KIND_SMALL), &rn) : NULL;
    if (ram && rn != e->size) { free(ram); ram = NULL; }
    if (!ram && s.z) ram = src_read(p, &s, 0);
    if (!ram && !s.raw) { pk_logf("[TEX] %s: leitura do texlz.bin falhou, vai pelo jogo", path); return -3; }
    uint8_t *d = e->levels ? (uint8_t *)vglMemalign(256, e->size) : ram ? ram : (uint8_t *)malloc(e->size);
    if (!d) { free(ram); return -2; }
    if (ram && e->levels) { memcpy(d, ram, e->size); free(ram); }
    if (!ram && pk_file_read_at(p->f, e->offset, d, e->size) != 0) {
        pk_logf("[TEX] %s: leitura do pacote falhou, vai pelo jogo", path);
        if (e->levels) vglFree(d); else free(d);
        return -3;
    }
    GLuint tex = 0;
    GLenum f = e->dxt1 ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
    static const uint8_t dummy[16];
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (e->levels) {
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, f, 4, 4, 0, e->dxt1 ? 8 : 16, dummy);
        if (attach_chain(tex, d, e->levels, e->w, e->h, out) != 0) {   /* ja liberou d */
            pk_logf("[TEX] %s: cadeia do pacote falhou, vai pelo jogo", path);
            glDeleteTextures(1, &tex);
            return -4;
        }
    } else {
        if (e->dxt1 == 2) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, e->w, e->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, d);
        else dxt_upload(tex, e->dxt1 == 1, e->w, e->h, d, e->size, out);
        free(d);
    }
    out->gl_id = tex;
    out->levels = e->levels ? e->levels : 1;
    out->w = e->w;
    out->h = e->h;
    snprintf(out->pixel_format, sizeof(out->pixel_format), "%s", e->fmt);
    return 0;
}

int pk_texture_load_ex(PkIoStore *ios, const char *path, int max_dim, int mips, PkTexture *out) {
    memset(out, 0, sizeof(*out));
    if (g_pack.f && mips && max_dim == (int)g_pack.dim && pack_load(&g_pack, path, out) == 0) return 0;
    if (small_on()) {
        char key[400];
        snprintf(key, sizeof(key), "%s@%d", path, max_dim);
        if (pack_load(&g_small, key, out) == 0) return 0;
    }
    int idx = pk_ios_find(ios, path);
    if (idx < 0) { pk_logf("[TEX] nao achei %s", path); return -1; }

    uint8_t *pkgbuf = NULL;
    size_t pkgsize = 0;
    uint8_t *ram = (uint8_t *)pk_pf_take(pk_pf_key(path, KIND_PKTX), &pkgsize);
    if (ram) return upload_pktx(path, ram, pkgsize, out);
    if (pktx_lz(path)) return load_pktx(path, out);   /* sem abrir o pacote do jogo so para ver o formato */
    int rc = read_pkg(ios, idx, &pkgbuf, &pkgsize);
    if (rc == 1) return load_pktx(path, out);
    if (rc != 0) { pk_logf("[TEX] %s: leitura falhou", path); return -2; }

    PkZenPackage z;
    PkTexInfo t;
    rc = pk_zen_parse(&z, pkgbuf, pkgsize);
    if (rc == 0) rc = pk_zen_texture_info(&z, 0, &t) == 0 ? 0 : -3;
    if (rc != 0) {
        pk_logf("[TEX] %s: nao e textura (%d)", path, rc);
        pk_zen_free(&z);
        free(pkgbuf);
        return rc;
    }

    size_t expect;
    if (mip_bytes(t.pixel_format, 4, 4, &expect) != 0) {
        /* formato que o Vita nao le (BC7/BC5/...): usa a versao do conversor PC */
        pk_zen_free(&z);
        free(pkgbuf);
        return load_pktx(path, out);
    }

    /* primeiro mip que cabe em max_dim */
    int m = 0;
    while (m + 1 < t.mip_count && (t.mips[m].w > max_dim || t.mips[m].h > max_dim)) m++;
    /* DXT com lado nao multiplo de 4 (ex. 480x270) sai embaralhado no vitaGL: volta para o mip maior que seja */
    if (!strncmp(t.pixel_format, "PF_DXT", 6))
        while (m > 0 && (t.mips[m].w % 4 || t.mips[m].h % 4)) m--;
    const PkTexMip *mp = &t.mips[m];
    if (mip_bytes(t.pixel_format, mp->w, mp->h, &expect) != 0 || (int64_t)expect != mp->size) {
        pk_logf("[TEX] %s: tamanho do mip%d inesperado (%lld != %u)", path, m, (long long)mp->size, (unsigned)expect);
        pk_zen_free(&z);
        free(pkgbuf);
        return -5;
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    int is_dxt = !strcmp(t.pixel_format, "PF_DXT1") || !strcmp(t.pixel_format, "PF_DXT5");
    int want = 1;   /* niveis esperados (filtro tem que estar certo ANTES do upload no vitaGL) */
    if (mp->w <= max_dim && mp->h <= max_dim)   /* base reduzida por amostragem nao tem cadeia coerente */
        while (mips && m + want < t.mip_count && t.mips[m + want].w >= 4 && t.mips[m + want].h >= 4) want++;
    /* Mips: o vitaGL cresce o buffer com vgl_realloc a cada nivel (isso corrompia a memoria e travava o Vita3K).
     * Para DXT com lados potencia de 2 a cadeia e montada a parte (build_chain); nos outros casos, sem mips. */
    int chain_mode = is_dxt && want > 1 && is_pot(mp->w) && is_pot(mp->h);
    if (!chain_mode) want = 1;
    uint8_t *hostmip[PK_TEX_MAX_MIPS] = { 0 };
    size_t hostsz[PK_TEX_MAX_MIPS] = { 0 };
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    int levels = 0, out_w = mp->w, out_h = mp->h;
    char ub[512];
    size_t pl = strlen(path);
    snprintf(ub, sizeof(ub), "%.*s.ubulk", (int)(pl - 7), path);
    int bi = -2;
    /* ordem: nivel 0, o MENOR, depois os intermediarios. O vitaGL faz vgl_realloc a cada nivel que passa do fim
     * do buffer (nivel a nivel isso travava o Vita3K); assim ha um realloc so e o resto e escrito no lugar. */
    for (int oi = 0; oi < want; oi++) {
        int lv = oi == 0 ? 0 : (oi == 1 ? want - 1 : oi - 1);
        int mi = m + lv;
        const PkTexMip *q = &t.mips[mi];
        size_t qbytes;
        if (mip_bytes(t.pixel_format, q->w, q->h, &qbytes) != 0 || (int64_t)qbytes != q->size) break;
        const uint8_t *pixels;
        uint8_t *bulkbuf = NULL;
        if (q->inline_offset >= 0) {
            pixels = pkgbuf + q->inline_offset;
        } else {
            if (bi == -2) bi = pk_ios_find(ios, ub);
            bulkbuf = (uint8_t *)malloc((size_t)q->size + PK_OODLE_SAFE_SPACE);
            if (bi < 0 || !bulkbuf || pk_ios_read(ios, (uint32_t)bi, (uint64_t)q->bulk_offset, bulkbuf, (size_t)q->size) != 0) {
                pk_logf("[TEX] %s: falha lendo %s (mip %d)", path, ub, mi);
                free(bulkbuf);
                break;
            }
            pixels = bulkbuf;
        }
        if (is_dxt) {
            GLenum f = !strcmp(t.pixel_format, "PF_DXT1") ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
            int qw = q->w, qh = q->h;
            uint8_t *small = NULL;
            if (levels == 0 && (qw > max_dim || qh > max_dim)) {
                /* sem mip pequeno (ex. T_Frost 3840x2160, sprites 1200x1200): media de caixa (pk_dxt.h) */
                int nw, nh, dxt1 = !strcmp(t.pixel_format, "PF_DXT1");
                size_t nbytes;
                small = pk_dxt_reduce(pixels, qw, qh, dxt1, pk_dxt_reduce_factor(qw, qh, max_dim), &nw, &nh, &nbytes);
                if (small) {
                    pk_logf("[TEX] %s: %dx%d sem mip menor, reduzida para %dx%d (media)", path, qw, qh, nw, nh);
                    qw = nw;
                    qh = nh;
                    qbytes = nbytes;
                    pixels = small;
                    out_w = qw;
                    out_h = qh;
                } else {
                    pk_logf("[TEX] %s: sem memoria para reduzir, sobe em %dx%d", path, qw, qh);
                }
            }
            if (lv == 0 && !chain_mode) {
                dxt_upload(tex, f == GL_COMPRESSED_RGB_S3TC_DXT1_EXT, qw, qh, pixels, qbytes, out);
            } else {   /* chain_mode: guarda e monta depois (nivel 0 inclusive) */
                hostmip[lv] = (uint8_t *)malloc(qbytes);
                if (!hostmip[lv]) { free(small); free(bulkbuf); break; }
                memcpy(hostmip[lv], pixels, qbytes);
                hostsz[lv] = qbytes;
            }
            free(small);
        } else if (!strcmp(t.pixel_format, "PF_B8G8R8A8")) {
            /* BGRA -> RGBA (copia se o payload esta dentro do pacote: o buffer e nosso de qualquer jeito) */
            uint8_t *px = (uint8_t *)pixels;
            for (size_t i = 0; i < qbytes; i += 4) { uint8_t tmp = px[i]; px[i] = px[i + 2]; px[i + 2] = tmp; }
            glTexImage2D(GL_TEXTURE_2D, lv, GL_RGBA, q->w, q->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        } else { /* PF_G8 */
            glTexImage2D(GL_TEXTURE_2D, lv, GL_LUMINANCE, q->w, q->h, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, pixels);
        }
        free(bulkbuf);
        levels++;
    }
    if (levels == 0) {
        glDeleteTextures(1, &tex);
        pk_zen_free(&z);
        free(pkgbuf);
        return -6;
    }
    if (chain_mode) {
        int dxt1 = !strcmp(t.pixel_format, "PF_DXT1");
        static const uint8_t dummy[16];
        glBindTexture(GL_TEXTURE_2D, tex);
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, dxt1 ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT,
                               4, 4, 0, dxt1 ? 8 : 16, dummy);
        int rc = levels == want ? build_chain(tex, dxt1, hostmip, hostsz, want, mp->w, mp->h, out) : -9;
        if (rc == 0) levels = want;
        else {
            /* sem cadeia: sobe so o nivel 0 pelo caminho normal do vitaGL */
            pk_logf("[TEX] %s: cadeia de mips falhou (%d, %d de %d niveis), sem mipmap", path, rc, levels, want);
            if (hostmip[0])
                dxt_upload(tex, dxt1, mp->w, mp->h, hostmip[0], hostsz[0], out);
            levels = 1;
        }
        glBindTexture(GL_TEXTURE_2D, tex);
        for (int i = 0; i < PK_TEX_MAX_MIPS; i++) free(hostmip[i]);
    }

    out->gl_id = tex;
    out->levels = levels;
    out->w = out_w;
    out->h = out_h;
    memcpy(out->pixel_format, t.pixel_format, sizeof(out->pixel_format));
    pk_logf("[TEX] %s: %s %dx%d (mip %d/%d, %d niveis, %s)", path, t.pixel_format, mp->w, mp->h, m, t.mip_count, levels,
            mp->inline_offset >= 0 ? "inline" : "ubulk");

    pk_zen_free(&z);
    free(pkgbuf);
    return 0;
}

unsigned int g_pk_texture_gen;

void pk_texture_free(PkTexture *t) {
    if (t->gl_id) g_pk_texture_gen++;
    /* com cadeia propria o vitaGL e dono dela (vglOverloadTexDataPointer): glDeleteTextures libera */
    if (t->gl_id) glDeleteTextures(1, &t->gl_id);
    memset(t, 0, sizeof(*t));
}

int pk_texture_load_array(PkIoStore *ios, const char *path, int max_dim, PkTexture *out, int max_slices)
{
    if (small_on()) {
        int got = 0, rs = 0;
        for (; got < max_slices; got++) {
            char key[400];
            snprintf(key, sizeof(key), "%s#%d@%d", path, got, max_dim);
            memset(&out[got], 0, sizeof(out[got]));
            if ((rs = pack_load(&g_small, key, &out[got])) != 0) break;
        }
        if (got && (!rs || rs == -1)) { pk_logf("[TEX] %s: %d fatias prontas %dx%d", path, got, (int)out[0].w, (int)out[0].h); return got; }
        while (got > 0) pk_texture_free(&out[--got]);
    }
    int idx = pk_ios_find(ios, path);
    if (idx < 0) { pk_logf("[TEX] nao achei %s", path); return -1; }
    uint8_t *pkgbuf = NULL;
    size_t pkgsize = 0;
    if (pk_ios_read_all(ios, (uint32_t)idx, &pkgbuf, &pkgsize) != 0) return -2;
    PkZenPackage z;
    PkTexInfo t;
    int rc = pk_zen_parse(&z, pkgbuf, pkgsize) == 0 ? -3 : -4;
    if (rc == -3)   /* export 0 e o BCS_TextureArrayFrameMap (AssetUserData); a textura vem depois */
        for (uint32_t e = 0; e < z.export_count; e++)
            if (pk_zen_texture_info(&z, e, &t) == 0) { rc = 0; break; }
    int n = 0;
    if (rc == 0) {
        int dxt1 = !strcmp(t.pixel_format, "PF_DXT1"), dxt5 = !strcmp(t.pixel_format, "PF_DXT5");
        const PkTexMip *mp = &t.mips[0];
        int slices = (int)(t.packed & 0x3FFFFFFFu), bs = dxt1 ? 8 : 16;
        if (!strcmp(t.pixel_format, "PF_B8G8R8A8") && slices > 0 && mp->inline_offset >= 0 &&
            (int64_t)mp->w * mp->h * 4 * slices == mp->size) {
            /* BGRA8 (ex. T2DA_Number): media de caixa k x k ate caber em max_dim, sobe como RGBA */
            int nw = 0, nh = 0;
            for (int sl = 0; sl < slices && sl < max_slices; sl++) {
                uint8_t *rgba = pk_bgra_reduce(pkgbuf + mp->inline_offset + (size_t)mp->w * mp->h * 4 * (size_t)sl, mp->w, mp->h, max_dim, &nw, &nh);
                if (!rgba) { pk_logf("[TEX] %s: sem memoria na fatia %d", path, sl); break; }
                PkTexture *o = &out[sl];
                memset(o, 0, sizeof(*o));
                glGenTextures(1, &o->gl_id);
                glBindTexture(GL_TEXTURE_2D, o->gl_id);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, nw, nh, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
                free(rgba);
                o->w = nw;
                o->h = nh;
                o->levels = 1;
                memcpy(o->pixel_format, t.pixel_format, sizeof(o->pixel_format));
                n++;
            }
            pk_logf("[TEX] %s: Texture2DArray BGRA8 %dx%d, %d fatias -> %dx%d", path, mp->w, mp->h, n, nw, nh);
            pk_zen_free(&z);
            free(pkgbuf);
            return n;
        }
        int bw = (mp->w + 3) / 4, bh = (mp->h + 3) / 4;
        size_t slice_bytes = (size_t)bw * bh * bs;
        if (!(dxt1 || dxt5) || slices < 1 || mp->inline_offset < 0 || (int64_t)(slice_bytes * slices) != mp->size) {
            pk_logf("[UNIMPLEMENTED] %s: Texture2DArray %s %dx%d x%d (mip %lld B, %s) nao suportada", path, t.pixel_format,
                    mp->w, mp->h, slices, (long long)mp->size, mp->inline_offset >= 0 ? "inline" : "ubulk");
            rc = -5;
        } else {
            int k = pk_dxt_reduce_factor(mp->w, mp->h, max_dim), nw = 0, nh = 0;
            for (int sl = 0; sl < slices && sl < max_slices; sl++) {
                size_t nbytes;
                uint8_t *small = pk_dxt_reduce(pkgbuf + mp->inline_offset + slice_bytes * (size_t)sl, mp->w, mp->h, dxt1, k,
                                               &nw, &nh, &nbytes);
                if (!small) { pk_logf("[TEX] %s: sem memoria na fatia %d", path, sl); break; }
                PkTexture *o = &out[sl];
                memset(o, 0, sizeof(*o));
                glGenTextures(1, &o->gl_id);
                glBindTexture(GL_TEXTURE_2D, o->gl_id);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                dxt_upload(o->gl_id, dxt1, nw, nh, small, nbytes, o);
                free(small);
                o->w = nw;
                o->h = nh;
                o->levels = 1;
                memcpy(o->pixel_format, t.pixel_format, sizeof(o->pixel_format));
                n++;
            }
            pk_logf("[TEX] %s: Texture2DArray %s %dx%d, %d fatias -> %dx%d", path, t.pixel_format, mp->w, mp->h, n, nw, nh);
        }
    }
    if (rc != -4) pk_zen_free(&z);
    free(pkgbuf);
    return rc == 0 ? n : rc;
}

/* um canal BC4 (8 B) em dst[passo 4], linhas de 'pitch' bytes */
static void bc4_block(const uint8_t *b, uint8_t *dst, int pitch)
{
    int p[8] = { b[0], b[1] };
    for (int i = 1; i < 7; i++)
        if (b[0] > b[1]) p[i + 1] = ((7 - i) * b[0] + i * b[1] + 3) / 7;
        else p[i + 1] = i < 5 ? ((5 - i) * b[0] + i * b[1] + 2) / 5 : i == 5 ? 0 : 255;
    uint64_t bits = 0;
    for (int i = 0; i < 6; i++) bits |= (uint64_t)b[2 + i] << (8 * i);
    for (int i = 0; i < 16; i++) dst[(i / 4) * pitch + (i % 4) * 4] = (uint8_t)p[(bits >> (3 * i)) & 7];
}

int pk_texture_load_bc5(PkIoStore *ios, const char *path, PkTexture *out)
{
    memset(out, 0, sizeof(*out));
    int idx = pk_ios_find(ios, path), rc = -1;
    uint8_t *pkg = NULL, *raw = NULL, *px = NULL;
    size_t size = 0;
    PkZenPackage z;
    PkTexInfo t;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &pkg, &size) != 0) { pk_logf("[TEX] nao li %s", path); return -1; }
    if (pk_zen_parse(&z, pkg, size) != 0) { free(pkg); return -2; }
    if (pk_zen_texture_info(&z, 0, &t) != 0 || strcmp(t.pixel_format, "PF_BC5")) goto end;
    const PkTexMip *m = &t.mips[0];
    if (m->w % 4 || m->h % 4 || m->size != (int64_t)m->w * m->h) goto end;
    px = malloc((size_t)m->w * (size_t)m->h * 4);
    raw = malloc((size_t)m->size + PK_OODLE_SAFE_SPACE);
    if (!px || !raw) goto end;
    if (m->inline_offset >= 0) memcpy(raw, pkg + m->inline_offset, (size_t)m->size);
    else {
        char ub[512];
        snprintf(ub, sizeof(ub), "%.*s.ubulk", (int)(strlen(path) - 7), path);
        int bi = pk_ios_find(ios, ub);
        if (bi < 0 || pk_ios_read(ios, (uint32_t)bi, (uint64_t)m->bulk_offset, raw, (size_t)m->size) != 0) goto end;
    }
    memset(px, 255, (size_t)m->w * (size_t)m->h * 4);
    for (int y = 0; y < m->h / 4; y++)
        for (int x = 0; x < m->w / 4; x++) {
            const uint8_t *b = raw + (size_t)(y * (m->w / 4) + x) * 16;
            uint8_t *d = px + ((size_t)y * 4 * (size_t)m->w + (size_t)x * 4) * 4;
            bc4_block(b, d, m->w * 4);
            bc4_block(b + 8, d + 1, m->w * 4);
        }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, m->w, m->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    out->gl_id = tex;
    out->w = m->w;
    out->h = m->h;
    out->levels = 1;
    snprintf(out->pixel_format, sizeof(out->pixel_format), "PF_BC5");
    pk_logf("[TEX] %s: BC5 %dx%d aberta em RGBA8", path, m->w, m->h);
    rc = 0;
end:
    if (rc) pk_logf("[TEX] %s: BC5 ilegivel", path);
    free(px);
    free(raw);
    pk_zen_free(&z);
    free(pkg);
    return rc;
}
