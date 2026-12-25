#include "pk_widget.h"
#include "pk_cardburn.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_bpclass.h"
#include "pk_oodle.h"
#include "pk_linebreak.h"
#include "pk_smesh.h"   /* pk_game_path_to_ios */

#ifdef __vita__
#include "pk_log.h"
#define W_LOG pk_logf
#else
#define W_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define W_MAX_DEPTH 24

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* ------------------------------------------------------------------ memoria */

static void *own(PkWidgetSys *ws, void *b)
{
    if (!b) return NULL;
    if (ws->nblocks == ws->blocks_cap) {
        int nc = ws->blocks_cap ? ws->blocks_cap * 2 : 256;
        void **nb = (void **)realloc(ws->blocks, sizeof(void *) * (size_t)nc);
        if (!nb) { free(b); return NULL; }
        ws->blocks = nb;
        ws->blocks_cap = nc;
    }
    ws->blocks[ws->nblocks++] = b;
    return b;
}

static const char *intern(PkWidgetSys *ws, const char *s)
{
    size_t n = strlen(s);
    char *d = (char *)own(ws, malloc(n + 1));
    if (!d) return "";
    memcpy(d, s, n + 1);
    return d;
}

static void unimpl(PkWidgetSys *ws, const char *what, const char *detail)
{
    ws->nunimpl++;
    W_LOG("[UNIMPLEMENTED] UI: %s %s", what, detail ? detail : "");
}

/* ------------------------------------------------------------------ pacotes */

#define PKW_HEAD_BYTES 4096

/* Pacotes ja descomprimidos, comuns a todas as telas: as mesmas telas sao montadas e desmontadas a cada turno, e quase todo
 * o tempo de montagem era descomprimir de novo os mesmos blocos de 64 KiB. So a thread principal usa. */
#define RAW_ENTRIES 256
#define RAW_BYTES   (3u << 20)
#define RAW_BIGGEST (256u << 10)
static struct { int toc; uint32_t used; size_t size; uint8_t *data; const PkIoStore *ios; } g_raw[RAW_ENTRIES];
static size_t   g_raw_bytes;
static uint32_t g_raw_clock;

static int raw_read(PkIoStore *ios, int toc, size_t len, uint8_t **out, size_t *size)
{
    size_t full = (size_t)ios->chunks[toc].length;
    if (len > full) len = full;
    int slot = -1;
    for (int i = 0; i < RAW_ENTRIES; i++) {
        if (!g_raw[i].data) { if (slot < 0) slot = i; continue; }
        if (g_raw[i].toc != toc || g_raw[i].size < len || g_raw[i].ios != ios) continue;
        g_raw[i].used = ++g_raw_clock;
        uint8_t *b = (uint8_t *)malloc(len + PK_OODLE_SAFE_SPACE);
        if (!b) return -1;
        memcpy(b, g_raw[i].data, len);
        *out = b;
        *size = len;
        return 0;
    }
    uint8_t *b = (uint8_t *)malloc(len + PK_OODLE_SAFE_SPACE);
    if (!b || pk_ios_read(ios, (uint32_t)toc, 0, b, len) != 0) { free(b); return -1; }
    *out = b;
    *size = len;
    if (len > RAW_BIGGEST) return 0;
    while (slot < 0 || g_raw_bytes + len > RAW_BYTES) {
        int old = -1;
        for (int i = 0; i < RAW_ENTRIES; i++)
            if (g_raw[i].data && (old < 0 || g_raw[i].used < g_raw[old].used)) old = i;
        if (old < 0) return 0;
        g_raw_bytes -= g_raw[old].size;
        free(g_raw[old].data);
        g_raw[old].data = NULL;
        slot = old;
    }
    uint8_t *k = (uint8_t *)malloc(len);
    if (!k) return 0;
    memcpy(k, b, len);
    g_raw[slot].data = k;
    g_raw[slot].size = len;
    g_raw[slot].toc = toc;
    g_raw[slot].ios = ios;
    g_raw[slot].used = ++g_raw_clock;
    g_raw_bytes += len;
    return 0;
}

static PkWPkg *get_pkg(PkWidgetSys *ws, const char *game_path)
{
    for (int i = 0; i < ws->npkgs; i++)
        if (!strcmp(ws->pkgs[i].path, game_path)) return ws->pkgs[i].ok ? &ws->pkgs[i] : NULL;
    if (ws->npkgs >= PKW_MAX_PKGS) { W_LOG("[UI] cache de pacotes cheio (%s)", game_path); return NULL; }
    PkWPkg *p = &ws->pkgs[ws->npkgs++];
    memset(p, 0, sizeof(*p));
    snprintf(p->path, sizeof(p->path), "%s", game_path);
    char ip[320];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    int idx = pk_ios_find(ws->ios, ip);
    /* textura num brush: aqui so interessam a classe e o tamanho -> le o comeco, sem descomprimir os pixels (cada tela
     * aberta no meio da partida lia de novo varios MB de texturas que ja estavam na VRAM) */
    if (idx >= 0 && ws->ios->chunks[idx].length > 2 * PKW_HEAD_BYTES) {
        if (raw_read(ws->ios, idx, PKW_HEAD_BYTES, &p->data, &p->size) == 0 &&
            pk_zen_parse_partial(&p->z, p->data, p->size) == 0) {
            for (uint32_t i = 0; i < p->z.export_count && !p->partial; i++) {
                const char *cls = pk_schema_script_name(ws->s, p->z.exports[i].class_index);
                p->partial = cls && !strncmp(cls, "Texture2D", 9);
            }
            if (p->partial) { p->ok = 1; return p; }
        }
        pk_zen_free(&p->z);
        free(p->data);
        p->data = NULL;
    }
    if (idx < 0 || raw_read(ws->ios, idx, (size_t)ws->ios->chunks[idx].length, &p->data, &p->size) != 0) {
        W_LOG("[UI] pacote nao encontrado: %s", ip);
        return NULL;
    }
    if (pk_zen_parse(&p->z, p->data, p->size) != 0) {
        W_LOG("[UI] pk_zen_parse falhou: %s", ip);
        free(p->data);
        p->data = NULL;
        return NULL;
    }
    p->ok = 1;
    return p;
}

static const char *export_name(const PkZenPackage *z, uint32_t ei, char *buf, size_t cap)
{
    const PkZenExport *e = &z->exports[ei];
    const char *n = e->name < z->name_count ? z->names[e->name] : "?";
    if (e->name_num) snprintf(buf, cap, "%s_%u", n, e->name_num - 1);
    else snprintf(buf, cap, "%s", n);
    return buf;
}

/* FPackageObjectIndex de import tipo 2 -> (pacote carregado, export) */
static int resolve_pkg_object(PkWidgetSys *ws, const PkZenPackage *z, uint64_t v, PkWPkg **out_pkg)
{
    char path[256];
    uint64_t hash;
    if (pk_zen_resolve_object(z, v, path, sizeof(path), &hash) != 0) return -1;
    PkWPkg *p = get_pkg(ws, path);
    if (!p) return -1;
    *out_pkg = p;
    return pk_zen_find_public(&p->z, hash);
}

/* ------------------------------------------------------------------ propriedades achatadas */

typedef struct {
    char               path[88];
    PkPropVal          v;
    const PkZenPackage *z;
} PEnt;

typedef struct {
    PEnt *e;
    int   n, cap;
} PSet;

static void pset_free(PSet *ps) { free(ps->e); memset(ps, 0, sizeof(*ps)); }

static void pset_put(PSet *ps, const char *path, const PkPropVal *v, const PkZenPackage *z)
{
    size_t pl = strlen(path);
    /* um valor novo para "a" substitui "a" e "a.*" */
    for (int i = 0; i < ps->n;) {
        const char *q = ps->e[i].path;
        if (!strncmp(q, path, pl) && (q[pl] == 0 || q[pl] == '.' || q[pl] == '[')) ps->e[i] = ps->e[--ps->n];
        else i++;
    }
    if (ps->n == ps->cap) {
        int nc = ps->cap ? ps->cap * 2 : 64;
        PEnt *ne = (PEnt *)realloc(ps->e, sizeof(PEnt) * (size_t)nc);
        if (!ne) return;
        ps->e = ne;
        ps->cap = nc;
    }
    PEnt *d = &ps->e[ps->n++];
    snprintf(d->path, sizeof(d->path), "%s", path);
    d->v = *v;
    d->z = z;
}

/* le um bloco de propriedades e achata structs (nao binarios) em "a.b.c" */
static int pset_add_block(PSet *ps, const PkSchema *s, int type, const uint8_t *p, const uint8_t *end,
                          const PkZenPackage *z, const char *prefix, int depth)
{
    PkPropVal vals[192];
    int cnt;
    const char *err;
    if (depth > 8) return -1;
    if (!pk_uprops_read(s, type, p, end, vals, 192, &cnt, &err)) return -1;
    if (cnt > 192) cnt = 192;
    for (int i = 0; i < cnt; i++) {
        const PkPropVal *v = &vals[i];
        char path[88];
        if (v->p->dim > 1) snprintf(path, sizeof(path), "%s%s[%u]", prefix, v->p->name, v->elem);
        else snprintf(path, sizeof(path), "%s%s", prefix, v->p->name);
        if (v->p->type == PKP_STRUCT && v->p->stype >= 0 && !s->types[v->p->stype].binary && !v->zero) {
            /* struct nao zero = delta: campos ausentes continuam com o valor do arquetipo */
            char pre[90];
            snprintf(pre, sizeof(pre), "%s.", path);
            pset_add_block(ps, s, v->p->stype, v->data, v->data + v->size, z, pre, depth + 1);
        } else {
            pset_put(ps, path, v, z);
        }
    }
    return 0;
}

static const PEnt *pset_get(const PSet *ps, const char *path)
{
    for (int i = ps->n - 1; i >= 0; i--)
        if (!strcmp(ps->e[i].path, path)) return &ps->e[i];
    /* prefixo zerado ("a.b" zero -> "a.b.c" = 0) */
    char tmp[88];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *c = tmp + strlen(tmp); c > tmp; c--) {
        if (*c != '.') continue;
        *c = 0;
        for (int i = ps->n - 1; i >= 0; i--)
            if (ps->e[i].v.zero && !strcmp(ps->e[i].path, tmp)) return &ps->e[i];
    }
    return NULL;
}

static int pset_has(const PSet *ps, const char *path) { return pset_get(ps, path) != NULL; }

static float pf(const PSet *ps, const char *path, float def)
{
    const PEnt *e = pset_get(ps, path);
    if (!e) return def;
    if (e->v.zero || e->v.p->type == PKP_STRUCT) return e->v.zero ? 0.0f : def;
    return pk_prop_f32(&e->v);
}

static int pi(const PSet *ps, const char *path, int def)
{
    const PEnt *e = pset_get(ps, path);
    if (!e) return def;
    if (e->v.p->type == PKP_BOOL) return pk_prop_bool(&e->v);
    return pk_prop_i32(&e->v);
}

/* struct binario de 2 componentes (Vector2D = doubles, DeprecateSlateVector2D/Vector2f = floats) */
static void pv2(const PSet *ps, const char *path, float dx, float dy, float out[2])
{
    out[0] = dx;
    out[1] = dy;
    const PEnt *e = pset_get(ps, path);
    if (!e) return;
    if (e->v.zero) { out[0] = out[1] = 0.0f; return; }
    if (e->v.size == 16) {
        double d[2];
        memcpy(d, e->v.data, 16);
        out[0] = (float)d[0];
        out[1] = (float)d[1];
    } else if (e->v.size == 8) {
        memcpy(out, e->v.data, 8);
    }
}

/* LinearColor (4 floats) */
static void pcol(const PSet *ps, const char *path, const float def[4], float out[4])
{
    memcpy(out, def, sizeof(float) * 4);
    const PEnt *e = pset_get(ps, path);
    if (!e) return;
    if (e->v.zero) { memset(out, 0, sizeof(float) * 4); return; }
    if (e->v.size == 16) memcpy(out, e->v.data, 16);
}

static const float k_white[4] = { 1, 1, 1, 1 };
static const float k_clear[4] = { 0, 0, 0, 0 };

/* SlateColor: SpecifiedColor + ColorUseRule (1 = cor do foreground herdada: branco aqui) */
static void pslatecol(const PSet *ps, const char *prefix, const float def[4], float out[4])
{
    char p[96];
    snprintf(p, sizeof(p), "%s.SpecifiedColor", prefix);
    pcol(ps, p, def, out);
    snprintf(p, sizeof(p), "%s.ColorUseRule", prefix);
    if (pi(ps, p, 0) == 1) memcpy(out, k_white, sizeof(k_white));
}

/* FString -> UTF-8 (Latin-1 ou UTF-16) */
static const char *read_fstring(PkWidgetSys *ws, const uint8_t **pp, const uint8_t *end)
{
    const uint8_t *p = *pp;
    if (p + 4 > end) return NULL;
    int32_t len = (int32_t)rd32(p);
    p += 4;
    char *out;
    if (len == 0) { *pp = p; return ""; }
    if (len > 0) {
        if (len > 65536 || p + len > end) return NULL;
        out = (char *)own(ws, malloc((size_t)len * 2 + 1));
        if (!out) return NULL;
        size_t o = 0;
        for (int32_t i = 0; i < len && p[i]; i++) {
            uint8_t c = p[i];
            if (c < 0x80) out[o++] = (char)c;
            else { out[o++] = (char)(0xC0 | c >> 6); out[o++] = (char)(0x80 | (c & 0x3F)); }
        }
        out[o] = 0;
        p += len;
    } else {
        int32_t n = -len;
        if (n > 65536 || p + 2 * (size_t)n > end) return NULL;
        out = (char *)own(ws, malloc((size_t)n * 4 + 1));
        if (!out) return NULL;
        size_t o = 0;
        for (int32_t i = 0; i < n; i++) {
            uint32_t c = (uint32_t)(p[2 * i] | p[2 * i + 1] << 8);
            if (!c) break;
            if (c >= 0xD800 && c < 0xDC00 && i + 1 < n) {
                uint32_t c2 = (uint32_t)(p[2 * i + 2] | p[2 * i + 3] << 8);
                c = 0x10000 + ((c - 0xD800) << 10) + (c2 - 0xDC00);
                i++;
            }
            if (c < 0x80) out[o++] = (char)c;
            else if (c < 0x800) { out[o++] = (char)(0xC0 | c >> 6); out[o++] = (char)(0x80 | (c & 0x3F)); }
            else if (c < 0x10000) {
                out[o++] = (char)(0xE0 | c >> 12); out[o++] = (char)(0x80 | (c >> 6 & 0x3F));
                out[o++] = (char)(0x80 | (c & 0x3F));
            } else {
                out[o++] = (char)(0xF0 | c >> 18); out[o++] = (char)(0x80 | (c >> 12 & 0x3F));
                out[o++] = (char)(0x80 | (c >> 6 & 0x3F)); out[o++] = (char)(0x80 | (c & 0x3F));
            }
        }
        out[o] = 0;
        p += 2 * (size_t)n;
    }
    *pp = p;
    return out;
}

/* FText: u32 flags, i8 historico (-1 nenhum, 0 base, 11 tabela de strings) */
static const char *ptext(PkWidgetSys *ws, const PSet *ps, const char *path)
{
    const PEnt *e = pset_get(ps, path);
    if (!e || e->v.zero) return NULL;
    const uint8_t *p = e->v.data, *end = p + e->v.size;
    if (p + 5 > end) return NULL;
    int8_t hist = (int8_t)p[4];
    p += 5;
    if (hist == -1) {
        if (p + 4 > end) return NULL;
        int has = (int)rd32(p);
        p += 4;
        return has ? read_fstring(ws, &p, end) : "";
    }
    if (hist == 0) {
        read_fstring(ws, &p, end);
        const char *key = read_fstring(ws, &p, end);
        const char *src = read_fstring(ws, &p, end);
        const char *t = key && ws->text ? pk_text_get(ws->text, key) : NULL;
        return t ? t : src;
    }
    if (hist == 11) {
        if (p + 8 > end) return NULL;
        p += 8;   /* FName da tabela (DA_LocalizeTextData_*): o pk_text junta todas */
        const char *key = read_fstring(ws, &p, end);
        if (!key) return NULL;
        const char *t = ws->text ? pk_text_get(ws->text, key) : NULL;
        if (!t) { W_LOG("[UI] texto sem chave no pk_text: %s", key); return intern(ws, key); }
        return t;
    }
    char d[32];
    snprintf(d, sizeof(d), "historico %d", hist);
    unimpl(ws, "FText", d);
    return NULL;
}

/* referencia de objeto -> caminho do pacote (interno) e classe do objeto (nome nativo) */
static const char *pobj(PkWidgetSys *ws, const PSet *ps, const char *path, const char **cls)
{
    if (cls) *cls = NULL;
    const PEnt *e = pset_get(ps, path);
    if (!e || e->v.zero || e->v.size < 4) return NULL;
    int32_t idx = (int32_t)rd32(e->v.data);
    const PkZenPackage *z = e->z;
    if (idx >= 0 || (uint32_t)(-idx - 1) >= z->import_count) return NULL;
    uint64_t v = z->imports[-idx - 1];
    if (PK_ZEN_IMPORT_TYPE(v) == 1) {
        if (cls) *cls = "script";
        return pk_schema_script_name(ws->s, v);
    }
    char pkgp[256];
    uint64_t hash;
    if (pk_zen_resolve_object(z, v, pkgp, sizeof(pkgp), &hash) != 0) return NULL;
    if (cls) {
        PkWPkg *p = get_pkg(ws, pkgp);
        int ei = p ? pk_zen_find_public(&p->z, hash) : -1;
        if (ei >= 0) *cls = pk_schema_script_name(ws->s, p->z.exports[ei].class_index);
    }
    return intern(ws, pkgp);
}

static int pset_for_export(PkWidgetSys *ws, PkWPkg *pkg, uint32_t ei, PSet *ps);

/* PaperSprite no brush: o Slate desenha BakedSourceTexture na regiao BakedSourceUV + BakedSourceDimension
 * (UPaperSprite::GetSlateAtlasData), normalizada pelo tamanho da textura de origem. */
static int sprite_brush(PkWidgetSys *ws, PkWBrush *b)
{
    PkWPkg *sp = get_pkg(ws, b->res);
    if (!sp) return -1;
    int ei = -1;
    for (uint32_t i = 0; i < sp->z.export_count && ei < 0; i++) {
        int t = pk_bp_export_type(ws->s, ws->ios, &sp->z, i);
        if (t >= 0 && !strcmp(ws->s->types[t].name, "PaperSprite")) ei = (int)i;
    }
    if (ei < 0) return -2;
    PSet ps;
    if (pset_for_export(ws, sp, (uint32_t)ei, &ps) != 0) return -3;
    const char *tcls = NULL;
    const char *tex = pobj(ws, &ps, "BakedSourceTexture", &tcls);
    float uv[2], dim[2];
    pv2(&ps, "BakedSourceUV", 0, 0, uv);
    pv2(&ps, "BakedSourceDimension", 0, 0, dim);
    pset_free(&ps);
    if (!tex || !tcls || strcmp(tcls, "Texture2D")) return -4;
    PkWPkg *tp = get_pkg(ws, tex);
    PkTexInfo ti;
    int ok = -5;
    for (uint32_t i = 0; tp && i < tp->z.export_count; i++)
        if (pk_zen_texture_info(&tp->z, i, &ti) == 0 || (tp->partial && ti.w > 0)) { ok = 0; break; }
    if (ok || ti.w <= 0 || ti.h <= 0) return -5;
    b->res = tex;
    b->uv[0] = uv[0] / (float)ti.w;
    b->uv[1] = uv[1] / (float)ti.h;
    b->uv[2] = (uv[0] + (dim[0] > 0 ? dim[0] : (float)ti.w)) / (float)ti.w;
    b->uv[3] = (uv[1] + (dim[1] > 0 ? dim[1] : (float)ti.h)) / (float)ti.h;
    b->has_uv = 1;
    return 0;
}

static void pbrush(PkWidgetSys *ws, const PSet *ps, const char *prefix, PkWBrush *b)
{
    char p[96];
    memset(b, 0, sizeof(*b));
    snprintf(p, sizeof(p), "%s.ImageSize", prefix);
    pv2(ps, p, 32.0f, 32.0f, b->size);
    snprintf(p, sizeof(p), "%s.DrawAs", prefix);
    b->draw_as = (uint8_t)pi(ps, p, 3);
    snprintf(p, sizeof(p), "%s.TintColor", prefix);
    pslatecol(ps, p, k_white, b->tint);
    static const char *mk[4] = { "Left", "Top", "Right", "Bottom" };
    for (int k = 0; k < 4; k++) {
        snprintf(p, sizeof(p), "%s.Margin.%s", prefix, mk[k]);
        b->margin[k] = pf(ps, p, 0.0f);
    }
    const char *cls = NULL;
    snprintf(p, sizeof(p), "%s.ResourceObject", prefix);
    b->res = pobj(ws, ps, p, &cls);
    if (!b->res) b->res_kind = PKW_RES_NONE;
    else if (cls && !strcmp(cls, "Texture2D")) b->res_kind = PKW_RES_TEXTURE;
    else if (cls && !strcmp(cls, "MediaTexture")) b->res_kind = PKW_RES_MEDIA;
    else if (cls && !strcmp(cls, "PaperSprite") && sprite_brush(ws, b) == 0) b->res_kind = PKW_RES_TEXTURE;
    else {
        b->res_kind = PKW_RES_OTHER;
        /* materiais tratados pelo pk_uiw/telas: maos (T2DArray), chroma da Fam, video do truque, video de fundo do titulo, queima da carta */
        static const char *const known[] = { "T2DArrayAnimation", "ChromaKey", "M_EventScript", "Burn", "MP_Logo_Video_Mat" };
        int ok = 0;
        for (size_t k = 0; k < sizeof(known) / sizeof(known[0]); k++) ok |= strstr(b->res, known[k]) != NULL;
        if (!ok) unimpl(ws, "recurso de brush", b->res);
    }
}

static void pmargin(const PSet *ps, const char *prefix, const float def[4], float out[4])
{
    static const char *mk[4] = { "Left", "Top", "Right", "Bottom" };
    char p[96];
    for (int k = 0; k < 4; k++) {
        snprintf(p, sizeof(p), "%s.%s", prefix, mk[k]);
        out[k] = pf(ps, p, def[k]);
    }
}

/* cadeia de arquetipos: do mais profundo (CDO) ate o proprio export */
static int pset_for_export(PkWidgetSys *ws, PkWPkg *pkg, uint32_t ei, PSet *ps)
{
    PkWPkg *cp[8];
    uint32_t ce[8];
    int n = 0;
    cp[n] = pkg;
    ce[n++] = ei;
    uint64_t t = pkg->z.exports[ei].template_index;
    while (n < 8) {
        unsigned ty = PK_ZEN_IMPORT_TYPE(t);
        if (ty == 0) {
            uint32_t x = (uint32_t)(t & 0xFFFFFFFFu);
            if (x >= cp[n - 1]->z.export_count) break;
            cp[n] = cp[n - 1];
            ce[n] = x;
        } else if (ty == 2) {
            PkWPkg *p2;
            int x = resolve_pkg_object(ws, &cp[n - 1]->z, t, &p2);
            if (x < 0) break;
            cp[n] = p2;
            ce[n] = (uint32_t)x;
        } else {
            break;   /* CDO nativo: o resto sao os padroes do construtor C++ */
        }
        t = cp[n]->z.exports[ce[n]].template_index;
        n++;
    }
    memset(ps, 0, sizeof(*ps));
    for (int i = n - 1; i >= 0; i--) {
        const PkZenPackage *z = &cp[i]->z;
        const PkZenExport *x = &z->exports[ce[i]];
        int ty = pk_bp_export_type(ws->s, ws->ios, z, ce[i]);
        if (ty < 0) { if (i == 0) return -1; continue; }
        const uint8_t *d = z->data + z->header_size + x->serial_offset;
        if (pset_add_block(ps, ws->s, ty, d, d + x->serial_size, z, "", 0) != 0 && i == 0) return -2;
    }
    return 0;
}

/* ------------------------------------------------------------------ arvore */

static int is_a(const PkSchema *s, int t, const char *name)
{
    for (int k = 0; t >= 0 && k < 32; k++, t = s->types[t].super)
        if (!strcmp(s->types[t].name, name)) return 1;
    return 0;
}

static int kind_of(PkWidgetSys *ws, int t, const char **native)
{
    const PkSchema *s = ws->s;
    *native = NULL;
    for (int k = 0, u = t; u >= 0 && k < 32; k++, u = s->types[u].super)
        if (strncmp(s->types[u].name, "BP:", 3)) { *native = s->types[u].name; break; }
    static const struct { const char *n; int k; } map[] = {
        { "UserWidget", PKW_USER }, { "CanvasPanel", PKW_CANVAS }, { "Overlay", PKW_OVERLAY },
        { "VerticalBox", PKW_VBOX }, { "ScrollBox", PKW_VBOX }, { "HorizontalBox", PKW_HBOX },
        { "SizeBox", PKW_SIZEBOX }, { "Button", PKW_BUTTON }, { "Border", PKW_BORDER }, { "Image", PKW_IMAGE },
        { "TextBlock", PKW_TEXT }, { "WidgetSwitcher", PKW_SWITCHER }, { "Spacer", PKW_SPACER },
        { "ScaleBox", PKW_SCALEBOX }, { "BackgroundBlur", PKW_CONTENT }, { "ProgressBar", PKW_PROGRESS }, { "Slider", PKW_SLIDER }, { "UniformGridPanel", PKW_UGRID },
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (is_a(s, t, map[i].n)) return map[i].k;
    return PKW_UNKNOWN;
}

static void read_slot(PkWidgetSys *ws, PkWNode *n, const PSet *sl, const char *scls)
{
    (void)ws;
    static const float z4[4] = { 0, 0, 0, 0 }, bpad[4] = { 4, 2, 4, 2 };
    n->off[0] = 0; n->off[1] = 0; n->off[2] = 100; n->off[3] = 30;
    n->ha = n->va = 0;
    n->size_rule = 0;
    n->size_val = 1.0f;
    memset(n->pad, 0, sizeof(n->pad));
    if (!scls) return;
    if (!strcmp(scls, "CanvasPanelSlot")) {
        static const float doff[4] = { 0, 0, 100, 30 };
        pmargin(sl, "LayoutData.Offsets", doff, n->off);
        pv2(sl, "LayoutData.Anchors.Minimum", 0, 0, n->anc);
        pv2(sl, "LayoutData.Anchors.Maximum", 0, 0, n->anc + 2);
        pv2(sl, "LayoutData.Alignment", 0, 0, n->align);
        n->autosize = (uint8_t)pi(sl, "bAutoSize", 0);
        n->zorder = pi(sl, "ZOrder", 0);
        return;
    }
    int dha = 0, dva = 0;
    const float *dpad = z4;
    if (!strcmp(scls, "OverlaySlot")) { dha = 1; dva = 1; }
    else if (!strcmp(scls, "ButtonSlot")) { dha = 2; dva = 2; dpad = bpad; }
    else if (!strcmp(scls, "BorderSlot")) { dpad = bpad; }
    else if (!strcmp(scls, "ScaleBoxSlot")) { dha = 2; dva = 2; }
    if (!strcmp(scls, "UniformGridSlot")) {
        n->grid_row = (uint8_t)pi(sl, "Row", 0);
        n->grid_col = (uint8_t)pi(sl, "Column", 0);
        dha = 1; dva = 1;   /* HAlign_Left / VAlign_Top */
    }
    n->ha = (uint8_t)pi(sl, "HorizontalAlignment", dha);
    n->va = (uint8_t)pi(sl, "VerticalAlignment", dva);
    pmargin(sl, "Padding", dpad, n->pad);
    n->size_rule = (uint8_t)pi(sl, "Size.SizeRule", 0);
    n->size_val = pf(sl, "Size.Value", 1.0f);
}

static void read_widget(PkWidgetSys *ws, PkWNode *n, const PSet *ps)
{
    n->vis = (uint8_t)pi(ps, "Visibility", 0);
    n->opacity = pf(ps, "RenderOpacity", 1.0f);
    pv2(ps, "RenderTransform.Translation", 0, 0, n->rt_t);
    pv2(ps, "RenderTransform.Scale", 1, 1, n->rt_s);
    pv2(ps, "RenderTransformPivot", 0.5f, 0.5f, n->rt_pivot);
    n->rt_angle = pf(ps, "RenderTransform.Angle", 0.0f);
    pv2(ps, "RenderTransform.Shear", 0, 0, n->rt_shear);
    memcpy(n->color, k_white, sizeof(k_white));
    memcpy(n->disabled_fg, k_white, sizeof(k_white));
    n->disabled = !pi(ps, "bIsEnabled", 1);
    n->wo = n->ho = n->minw = n->minh = n->maxw = n->maxh = -1.0f;
    switch (n->kind) {
    case PKW_USER:
        pcol(ps, "ColorAndOpacity", k_white, n->color);
        break;
    case PKW_IMAGE:
        pbrush(ws, ps, "Brush", &n->brush);
        pcol(ps, "ColorAndOpacity", k_white, n->color);
        break;
    case PKW_BORDER: {
        static const float bpad[4] = { 4, 2, 4, 2 };
        pbrush(ws, ps, "Background", &n->brush);
        pcol(ps, "BrushColor", k_white, n->color);
        pmargin(ps, "Padding", bpad, n->bpad);
        break;
    }
    case PKW_TEXT: {
        n->text = ptext(ws, ps, "Text");
        pslatecol(ps, "ColorAndOpacity", k_white, n->color);
        n->font = pobj(ws, ps, "Font.FontObject", NULL);
        n->font_size = pf(ps, "Font.Size", 24.0f);
        n->letter = (float)pi(ps, "Font.LetterSpacing", 0);
        n->justify = (uint8_t)pi(ps, "Justification", 0);
        pv2(ps, "ShadowOffset", 1, 1, n->shadow);
        pcol(ps, "ShadowColorAndOpacity", k_clear, n->shadow_col);
        n->skew = pf(ps, "Font.SkewAmount", 0.0f);
        const char *fm = pobj(ws, ps, "Font.FontMaterial", NULL);
        if (fm && strstr(fm, "/MI_FontGlow_Outline")) {
            /* M_FontGlow = campo de distancia da letra: "Glow Color" com alfa smoothstep(GlowMin, GlowMax, distancia) por baixo da
             * cor. APROXIMACAO: copias da letra a OutlineSettings.OutlineSize de distancia (pk_uiw.c) */
            static const float k_black[4] = { 0, 0, 0, 1 }, k_belt[4] = { 0.182451f, 0.237936f, 0.248958f, 1 };
            n->glow = (float)pi(ps, "Font.OutlineSettings.OutlineSize", 0);   /* int32: como float virava ~1e-45 (sem contorno; 0 no Vita) */
            memcpy(n->glow_col, strstr(fm, "_BlackBelt") ? k_belt : k_black, sizeof(n->glow_col));
        }
        n->fit = strstr(n->cls, "FitTextBlock") != NULL && pi(ps, "bFitToBox", 1);
        n->fit_nowrap = pf(ps, "NoWrapMinScale", 0.8f);   /* ctor 0x144e8f0e0 */
        n->fit_min = pf(ps, "MinScale", 0.6f);
        n->fit_va = (uint8_t)pi(ps, "FitVerticalAlignment", 2);
        pmargin(ps, "Margin", k_clear, n->tmargin);
        n->autowrap = (uint8_t)pi(ps, "AutoWrapText", 0);
        n->line_pct = pf(ps, "LineHeightPercentage", 1.0f);
        n->wrap_at = pf(ps, "WrapTextAt", 0.0f);
        break;
    }
    case PKW_SIZEBOX:
        if (pi(ps, "bOverride_WidthOverride", 0)) n->wo = pf(ps, "WidthOverride", 0);
        if (pi(ps, "bOverride_HeightOverride", 0)) n->ho = pf(ps, "HeightOverride", 0);
        if (pi(ps, "bOverride_MinDesiredWidth", 0)) n->minw = pf(ps, "MinDesiredWidth", 0);
        if (pi(ps, "bOverride_MinDesiredHeight", 0)) n->minh = pf(ps, "MinDesiredHeight", 0);
        if (pi(ps, "bOverride_MaxDesiredWidth", 0)) n->maxw = pf(ps, "MaxDesiredWidth", 0);
        if (pi(ps, "bOverride_MaxDesiredHeight", 0)) n->maxh = pf(ps, "MaxDesiredHeight", 0);
        break;
    case PKW_BUTTON: {
        static const char *st[4] = { "WidgetStyle.Normal", "WidgetStyle.Hovered", "WidgetStyle.Pressed",
                                     "WidgetStyle.Disabled" };
        /* sem TintColor no asset vale o CDO do UButton = estilo "Button" do UMGCoreStyle (0x1416b2745 Normal,
         * 0x1416b2783 Hovered, 0x1416b27d7 Pressed; constantes em 0x148655c28/b68/b20) */
        static const float def[3] = { 0.495466f, 0.724268f, 0.384266f };
        for (int k = 0; k < 4; k++) {
            char tk[64];
            pbrush(ws, ps, st[k], &n->bstyle[k]);
            snprintf(tk, sizeof(tk), "%s.TintColor.SpecifiedColor", st[k]);
            if (k < 3 && n->bstyle[k].res && !pset_has(ps, tk))
                for (int q = 0; q < 3; q++) n->bstyle[k].tint[q] = def[k];
        }
        pmargin(ps, "WidgetStyle.NormalPadding", k_clear, n->bpad);
        pslatecol(ps, "WidgetStyle.DisabledForeground", k_white, n->disabled_fg);
        pcol(ps, "ColorAndOpacity", k_white, n->color);
        break;
    }
    case PKW_SWITCHER:
        n->active = pi(ps, "ActiveWidgetIndex", 0);
        break;
    case PKW_PROGRESS:   /* SProgressBar: fundo + preenchimento (percentual) */
        pbrush(ws, ps, "WidgetStyle.BackgroundImage", &n->bstyle[0]);
        pbrush(ws, ps, "WidgetStyle.FillImage", &n->bstyle[1]);
        pcol(ps, "FillColorAndOpacity", k_white, n->hover_col);
        n->percent = pf(ps, "Percent", 0.0f);
        n->fill_type = (uint8_t)pi(ps, "BarFillType", 0);
        if (n->fill_type != 0) unimpl(ws, "ProgressBar BarFillType != LeftToRight em", n->name);
        break;
    case PKW_SLIDER: {   /* USlider (sem estilo no asset: barra de 2 px, polegar 8x14) */
        float mn = pf(ps, "MinValue", 0.0f), mx = pf(ps, "MaxValue", 1.0f);
        n->percent = mx > mn ? (pf(ps, "Value", 0.0f) - mn) / (mx - mn) : 0.0f;
        pcol(ps, "SliderBarColor", k_white, n->color);
        pcol(ps, "SliderHandleColor", k_white, n->hover_col);
        /* WidgetStyle: BarThickness e NormalThumbImage.ImageSize; polegar RoundedBox com raio 2 = 1 pixel no Vita: APROXIMACAO, retangulo */
        n->bpad[0] = pf(ps, "WidgetStyle.BarThickness", 2.0f);
        pv2(ps, "WidgetStyle.NormalThumbImage.ImageSize", 8.0f, 14.0f, n->brush.size);
        break;
    }
    case PKW_SPACER:
        pv2(ps, "Size", 1, 1, n->brush.size);
        break;
    case PKW_CONTENT:
        if (strstr(n->cls, "BackgroundBlur")) n->blur = pf(ps, "BlurStrength", 0.0f);   /* desenhado pelo pk_uiw */
        break;
    case PKW_SCALEBOX:
        n->stretch = (uint8_t)pi(ps, "Stretch", 2);
        n->user_scale = pf(ps, "UserSpecifiedScale", 1.0f);
        break;
    default:
        break;
    }
}

static PkWNode *build(PkWidgetSys *ws, PkWPkg *pkg, uint32_t ei, int depth);

/* raiz da WidgetTree de uma classe BP (export *_C em pkg); sobe pelos supers BP se a classe nao tem arvore */
static PkWNode *build_class_tree(PkWidgetSys *ws, PkWPkg *pkg, uint32_t class_ei, int depth)
{
    for (int lvl = 0; lvl < 6 && pkg; lvl++) {
        const PkZenPackage *z = &pkg->z;
        for (uint32_t e = 0; e < z->export_count; e++) {
            char nm[64];
            if (z->exports[e].outer != class_ei || strcmp(export_name(z, e, nm, sizeof(nm)), "WidgetTree")) continue;
            PSet ps;
            if (pset_for_export(ws, pkg, e, &ps) != 0) return NULL;
            const PEnt *r = pset_get(&ps, "RootWidget");
            int32_t ri = r && !r->v.zero ? (int32_t)rd32(r->v.data) : 0;
            pset_free(&ps);
            return ri > 0 ? build(ws, pkg, (uint32_t)(ri - 1), depth + 1) : NULL;
        }
        /* sem WidgetTree: super BP */
        const PkZenExport *ce = &z->exports[class_ei];
        uint64_t sup = ce->super_index;
        if (PK_ZEN_IMPORT_TYPE(sup) != 2) return NULL;
        PkWPkg *p2;
        int x = resolve_pkg_object(ws, z, sup, &p2);
        if (x < 0) return NULL;
        pkg = p2;
        class_ei = (uint32_t)x;
    }
    return NULL;
}

/* script de Blueprint emulado (o bytecode Kismet nao e executado): so o que a classe faz no PreConstruct */
static void bp_hooks(PkWidgetSys *ws, PkWNode *n, const PSet *ps);

static PkWNode *build(PkWidgetSys *ws, PkWPkg *pkg, uint32_t ei, int depth)
{
    if (depth > W_MAX_DEPTH || ei >= pkg->z.export_count) return NULL;
    const PkZenPackage *z = &pkg->z;
    int t = pk_bp_export_type(ws->s, ws->ios, z, ei);
    if (t < 0) return NULL;
    PSet ps;
    if (pset_for_export(ws, pkg, ei, &ps) != 0) { W_LOG("[UI] propriedades ilegiveis no export %u", ei); return NULL; }
    PkWNode *n = (PkWNode *)own(ws, calloc(1, sizeof(PkWNode)));
    if (!n) { pset_free(&ps); return NULL; }
    ws->nnodes++;
    export_name(z, ei, n->name, sizeof(n->name));
#ifndef __vita__
    {   /* diagnostico no PC: PKW_DUMP=<nome do widget> lista as propriedades achatadas */
        const char *dn = getenv("PKW_DUMP");
        if (dn && !strcmp(dn, n->name))
            for (int i = 0; i < ps.n; i++)
                fprintf(stderr, "  [%s] %s (tipo %d, %u B%s)\n", n->name, ps.e[i].path, ps.e[i].v.p->type,
                        ps.e[i].v.size, ps.e[i].v.zero ? ", zero" : "");
    }
#endif
    const char *native;
    n->kind = (uint8_t)kind_of(ws, t, &native);
    n->cls = ws->s->types[t].name;
    if (n->kind == PKW_UNKNOWN) unimpl(ws, "widget", native ? native : n->cls);
    read_widget(ws, n, &ps);

    /* slot (o pai le os campos; aqui so o tipo do slot) */
    const PEnt *se = pset_get(&ps, "Slot");
    int32_t si = se && !se->v.zero ? (int32_t)rd32(se->v.data) : 0;
    if (si > 0 && (uint32_t)si <= z->export_count) {
        PSet sl;
        int st = pk_bp_export_type(ws->s, ws->ios, z, (uint32_t)(si - 1));
        if (st >= 0 && pset_for_export(ws, pkg, (uint32_t)(si - 1), &sl) == 0) {
            read_slot(ws, n, &sl, ws->s->types[st].name);
            pset_free(&sl);
        }
    } else {
        read_slot(ws, n, NULL, NULL);
    }

    if (n->kind == PKW_USER) {
        /* instancia: arvore da classe */
        uint64_t c = z->exports[ei].class_index;
        PkWPkg *cp = NULL;
        int cei = -1;
        if (PK_ZEN_IMPORT_TYPE(c) == 2) cei = resolve_pkg_object(ws, z, c, &cp);
        else if (PK_ZEN_IMPORT_TYPE(c) == 0) { cp = pkg; cei = (int)(c & 0xFFFFFFFFu); }
        PkWNode *r = cei >= 0 ? build_class_tree(ws, cp, (uint32_t)cei, depth) : NULL;
        if (r) {
            n->kids = (PkWNode **)own(ws, malloc(sizeof(PkWNode *)));
            if (n->kids) { n->kids[0] = r; n->nkids = 1; }
        }
        bp_hooks(ws, n, &ps);
    } else {
        /* painel: Slots[] -> slot.Content */
        const PEnt *sa = pset_get(&ps, "Slots");
        if (sa && !sa->v.zero) {
            const uint8_t *el[128];
            int ns = pk_prop_array(ws->s, &sa->v, el, 128);
            if (ns > 128) ns = 128;
            if (ns > 0) {
                n->kids = (PkWNode **)own(ws, calloc((size_t)ns, sizeof(PkWNode *)));
                for (int k = 0; n->kids && k < ns; k++) {
                    int32_t sidx = (int32_t)rd32(el[k]);
                    if (sidx <= 0 || (uint32_t)sidx > z->export_count) continue;
                    PSet sl;
                    if (pset_for_export(ws, pkg, (uint32_t)(sidx - 1), &sl) != 0) continue;
                    const PEnt *ce = pset_get(&sl, "Content");
                    int32_t ci = ce && !ce->v.zero ? (int32_t)rd32(ce->v.data) : 0;
                    pset_free(&sl);
                    if (ci <= 0) continue;
                    PkWNode *kid = build(ws, pkg, (uint32_t)(ci - 1), depth + 1);
                    if (kid) n->kids[n->nkids++] = kid;
                }
            }
        }
    }
    pset_free(&ps);
    return n;
}

PkWNode *pk_widget_find_in(PkWNode *n, const char *name)
{
    if (!n) return NULL;
    if (!strcmp(n->name, name)) return n;
    for (int i = 0; i < n->nkids; i++) {
        PkWNode *r = pk_widget_find_in(n->kids[i], name);
        if (r) return r;
    }
    return NULL;
}

PkWNode *pk_widget_find(PkWidgetSys *ws, const char *name) { return pk_widget_find_in(ws->root, name); }

static void bp_hooks(PkWidgetSys *ws, PkWNode *n, const PSet *ps)
{
    if (strstr(n->cls, "/WB_UINavButton_UseImage#") || strstr(n->cls, "/WB_UINavButton_Text#") ||
        strstr(n->cls, "/WB_UINavButton_NoImage#") || strstr(n->cls, "/WB_TutorialDialogButton#") ||
        strstr(n->cls, "/WB_ChoiseSimpleButton#")) {   /* idem (kismet 10..133); StyleOverride = Button Style */
        /* PreConstruct (WB_TutorialDialogButton tem o mesmo script)  (bytecode conferido: SetStyle(Button Style), SizeBox_0.SetWidth/HeightOverride); o texto
         * (ComponentText, cores, fonte) vem do componente C++ UINavButton -> NavText */
        PkWNode *sb = n->nkids ? pk_widget_find_in(n->kids[0], "SizeBox_0") : NULL;
        PkWNode *bt = n->nkids ? pk_widget_find_in(n->kids[0], "NavButton") : NULL;
        PkWNode *tx = n->nkids ? pk_widget_find_in(n->kids[0], "NavText") : NULL;
        if (sb) {
            if (pset_has(ps, "In Width Override")) sb->wo = pf(ps, "In Width Override", 200);
            if (pset_has(ps, "In Height Override")) sb->ho = pf(ps, "In Height Override", 200);
        }
        if (bt && pset_has(ps, "Button Style.Normal.ImageSize")) {
            static const char *st[4] = { "Button Style.Normal", "Button Style.Hovered", "Button Style.Pressed",
                                         "Button Style.Disabled" };
            for (int k = 0; k < 4; k++) pbrush(ws, ps, st[k], &bt->bstyle[k]);
            pmargin(ps, "Button Style.NormalPadding", k_clear, bt->bpad);
            pslatecol(ps, "Button Style.DisabledForeground", k_white, bt->disabled_fg);
        }
        if (tx) {
            const char *t = ptext(ws, ps, "ComponentText");
            if (t) tx->text = t;
            if (pi(ps, "bUseTextColor", 0)) {
                pcol(ps, "TextDefaultColor", k_white, tx->color);
                pcol(ps, "TextNavigatedColor", k_white, tx->hover_col);
                tx->has_hover_col = 1;
            }
            if (pi(ps, "bOverride_Font", 0)) {
                const char *f = pobj(ws, ps, "FontOverride.FontObject", NULL);
                if (f) tx->font = f;
                tx->font_size = pf(ps, "FontOverride.Size", 24.0f);
            }
        }
        return;
    }
    if (strstr(n->cls, "/WB_Title#")) {
        /* versao: a arvore tem SYS_VERSION_DEMO_000 ("DEMO"); a versao completa mostra SYS_VERSION_000 */
        PkWNode *v = n->nkids ? pk_widget_find_in(n->kids[0], "Version") : NULL;
        const char *t = ws->text ? pk_text_get(ws->text, "SYS_VERSION_000") : NULL;
        if (v && t) v->text = t;
        return;
    }
    if (strstr(n->cls, "/WB_Setting_Confirm#")) return;   /* Construct so toca FadeIn (pk_confirm) */
    if (strstr(n->cls, "/WB_Setting_OptionRow#") || strstr(n->cls, "/WB_Setting_ChoiceButtonLang#")) {
        /* BCS_SettingOptionRow (UINavHorizontalComponent): ComponentText -> NavText, cores do texto, StyleOverride no
         * NavButton; o valor (ValueText) e preenchido pelo pk_settings */
        PkWNode *bt = n->nkids ? pk_widget_find_in(n->kids[0], "NavButton") : NULL;
        PkWNode *tx = n->nkids ? pk_widget_find_in(n->kids[0], "NavText") : NULL;
        if (bt && pi(ps, "bOverride_Style", 0)) {
            static const char *st[4] = { "StyleOverride.Normal", "StyleOverride.Hovered", "StyleOverride.Pressed",
                                         "StyleOverride.Disabled" };
            for (int k = 0; k < 4; k++) pbrush(ws, ps, st[k], &bt->bstyle[k]);
            pmargin(ps, "StyleOverride.NormalPadding", k_clear, bt->bpad);
        }
        if (tx) {
            const char *t = ptext(ws, ps, "ComponentText");
            if (t) tx->text = t;
            if (pi(ps, "bUseTextColor", 0)) {
                pcol(ps, "TextDefaultColor", k_white, tx->color);
                pcol(ps, "TextNavigatedColor", k_white, tx->hover_col);
                tx->has_hover_col = 1;
            }
        }
        return;
    }
    if (strstr(n->cls, "/WB_Setting_VolumeRow#") || strstr(n->cls, "/WB_Setting_TabButton#")) {
        /* BCS_SettingVolumeRow / BCS_SettingTabButton: LabelText -> Label (valor e selecao: pk_settings) */
        PkWNode *l = n->nkids ? pk_widget_find_in(n->kids[0], "Label") : NULL;
        const char *t = ptext(ws, ps, "LabelText");
        if (l && t) l->text = t;
        return;
    }
    if (strstr(n->cls, "/WB_Common_Frame#")) {
        /* SynchronizeProperties 0x144e375c0 -> 0x144e37470: HeadingText vazio = HeadingRoot Collapsed (como na arvore); com
         * HeadingSerifText a faixa e o 2o texto mudam (texturas do CDO; 0x143d9cb70 troca so o recurso, fica 883x226) */
        PkWNode *root = n->nkids ? n->kids[0] : NULL;
        PkWNode *hr = pk_widget_find_in(root, "HeadingRoot"), *ht = pk_widget_find_in(root, "HeadingTextBlock");
        PkWNode *hs = pk_widget_find_in(root, "HeadingSerifTextBlock"), *hi = pk_widget_find_in(root, "HeadingFrameImage");
        const char *t = ptext(ws, ps, "HeadingText"), *s = ptext(ws, ps, "HeadingSerifText");
        int serif = s && s[0];
        if (!hr || !ht || !t || !t[0]) return;
        hr->vis = 3;
        ht->text = t;
        if (hs) { hs->text = serif ? s : ""; hs->vis = serif ? 3 : 1; }
        if (hi) pk_widget_set_brush_texture(ws, hi, serif ? "/Game/Bacchus/Art/UI/Common/Texture/FRAME_HEADING_SERIF"
                                                          : "/Game/Bacchus/Art/UI/Common/Texture/FRAME_HEADING_NORMAL", 0.0f, 0.0f);
        return;
    }
    if (strstr(n->cls, "/WB_Setting#") ||
        strstr(n->cls, "/WB_MainGame_BeforeStart_V2#") || strstr(n->cls, "/WB_CommonDialogue#") ||
        strstr(n->cls, "/WB_MainGame_RunSkill#") || strstr(n->cls, "/WB_PlayerAnimation#")) return;
    if (strstr(n->cls, "/WB_ChoiseHandItem_Right#")) {
        /* PreConstruct/Construct (kismet 190..350): TextBox_Right = Text_Right; vazio -> Root_Hand_Right e Hand_R
         * Collapsed; Hand_R (WB_PlayerAnimation): Use Reverse falso -> Image_Reverse escondido */
        PkWNode *root = n->nkids ? n->kids[0] : NULL;
        PkWNode *tb = pk_widget_find_in(root, "TextBox_Right");
        PkWNode *rh = pk_widget_find_in(root, "Root_Hand_Right");
        PkWNode *hr = pk_widget_find_in(root, "Hand_R");
        PkWNode *rev = hr ? pk_widget_find_in(hr, "Image_Reverse") : NULL;
        const char *t = ptext(ws, ps, "Text_Right");
        if (tb) tb->text = t ? t : "";
        if (rev) rev->vis = 1;
        if (!t || !t[0]) {
            if (rh) rh->vis = 1;
            if (hr) hr->vis = 1;
        }
        return;
    }
    if (strstr(n->cls, "/WB_MainGame_SkillCard#")) {
        /* PreConstruct/Construct (kismet 1267..1390): Overlay_13.SetRenderTranslation(Init Translation),
         * Image/NavButton.SetRenderTransformAngle(Angle) */
        PkWNode *root = n->nkids ? n->kids[0] : NULL;
        PkWNode *ov = pk_widget_find_in(root, "Overlay_13");
        PkWNode *im = pk_widget_find_in(root, "Image");
        PkWNode *nb = pk_widget_find_in(root, "NavButton");
        float ang = pf(ps, "Angle", 0.0f);
        if (ov) pv2(ps, "Init Translation", 0.0f, 0.0f, ov->rt_t);
        if (im) im->rt_angle = ang;
        if (nb) nb->rt_angle = ang;
        return;
    }
    if (strstr(n->cls, "/WB_Common_SkipButton#")) {
        /* rotulo fixo na arvore e "スキップ" (FText sem tabela); traducao do jogo: SYS_05BTN_EVT_000 */
        PkWNode *l = n->nkids ? pk_widget_find_in(n->kids[0], "LabelText") : NULL;
        const char *t = ws->text ? pk_text_get(ws->text, "SYS_05BTN_EVT_000") : NULL;
        if (l && t) l->text = t;
        return;
    }
    static const char *s_warned[32];
    static int s_nw;
    for (int i = 0; i < s_nw; i++)
        if (s_warned[i] == n->cls) return;
    if (s_nw < 32) s_warned[s_nw++] = n->cls;
    W_LOG("[UI] widget BP sem script emulado (so a arvore): %s", n->cls);
}

/* ------------------------------------------------------------------ layout */

static int shown(const PkWNode *n) { return n->vis != 1; }   /* Collapsed nao ocupa espaco */

/* linhas de um TextBlock: paragrafos por '\n'; com wrap > 0, quebra gulosa nos pontos de lb_can.
 * Altura de linha * LineHeightPercentage (o extra fica acima). */
typedef void (*LineFn)(void *u, const char *line, float lw, float lh, float bl);

float pk_widget_letter(float spacing, float size_pt) { return truncf(spacing * size_pt * 0.001f); }

int pk_widget_letters(const char *s)
{
    int n = 0;
    for (; *s; s++) n += ((uint8_t)*s & 0xC0) != 0x80;
    return n;
}

static void meas(PkWidgetSys *ws, const PkWNode *n, float size, const char *s, float *lw, float *lh, float *bl)
{
    ws->host.measure(ws->host.user, n->font, size, s, lw, lh, bl);
    if (n->letter == 0.0f) return;
    int k = pk_widget_letters(s);
    if (k > 1) *lw += (float)(k - 1) * pk_widget_letter(n->letter, size);
}

static void text_lines(PkWidgetSys *ws, const PkWNode *n, float size, float wrap, LineFn fn, void *u)
{
    const char *s = n->text;
    float pct = n->line_pct > 0 ? n->line_pct : 1.0f;
    for (;;) {
        const char *e = strchr(s, '\n');
        size_t pl = e ? (size_t)(e - s) : strlen(s);
        char par[3072], line[3072];
        if (pl >= sizeof(par)) {
            pl = sizeof(par) - 1;
            while (pl && ((uint8_t)s[pl] & 0xC0) == 0x80) pl--;   /* nao corta um caractere no meio */
        }
        memcpy(par, s, pl);
        par[pl] = 0;
        if (pl && par[pl - 1] == '\r') par[--pl] = 0;
        float lw, lh, bl;
        if (wrap <= 0 || !pl) {
            meas(ws, n, size, par, &lw, &lh, &bl);
            fn(u, par, lw, lh * pct, bl + lh * (pct - 1.0f));
        } else {
            size_t st = 0, end = 0, i = 0;   /* linha = [st, end); end = fim visivel */
            while (i < pl) {
                size_t vis, seg = pk_lb_segment(par + i, &vis);
                if (!seg) break;
                memcpy(line, par + st, i + vis - st);
                line[i + vis - st] = 0;
                meas(ws, n, size, line, &lw, &lh, &bl);
                if (lw > wrap && end > st) {
                    memcpy(line, par + st, end - st);
                    line[end - st] = 0;
                    meas(ws, n, size, line, &lw, &lh, &bl);
                    fn(u, line, lw, lh * pct, bl + lh * (pct - 1.0f));
                    st = i;
                }
                if (vis) end = i + vis;
                i += seg;
            }
            if (end < st) end = st;
            memcpy(line, par + st, end - st);
            line[end - st] = 0;
            meas(ws, n, size, line, &lw, &lh, &bl);
            fn(u, line, lw, lh * pct, bl + lh * (pct - 1.0f));
        }
        if (!e) break;
        s = e + 1;
    }
}

typedef struct { float w, h; } TextSize;

static void line_size(void *u, const char *line, float lw, float lh, float bl)
{
    (void)line; (void)bl;
    TextSize *t = (TextSize *)u;
    if (lw > t->w) t->w = lw;
    t->h += lh;
}

/* STextBlock: WrapTextAt e, com AutoWrapText, a largura do arrange (a menor das duas); 0 = sem quebra */
static float wrap_of(const PkWNode *n, float w)
{
    if (!n->autowrap) return n->wrap_at;
    return n->wrap_at > 0.0f && (w <= 0.0f || n->wrap_at < w) ? n->wrap_at : w;
}

static void desired(PkWidgetSys *ws, PkWNode *n)
{
    for (int i = 0; i < n->nkids; i++) desired(ws, n->kids[i]);
    float w = 0, h = 0;
    switch (n->kind) {
    case PKW_IMAGE:
        w = n->brush.size[0];
        h = n->brush.size[1];
        break;
    case PKW_SPACER:
        w = n->brush.size[0];
        h = n->brush.size[1];
        break;
    case PKW_SLIDER:
        w = 16.0f;   /* SSlider::ComputeDesiredSize */
        h = fmaxf(n->bpad[0], n->brush.size[1]);
        break;
    case PKW_PROGRESS:
        w = fmaxf(n->bstyle[0].size[0], n->bstyle[1].size[0]);
        h = fmaxf(n->bstyle[0].size[1], n->bstyle[1].size[1]);
        break;
    case PKW_TEXT:
        if (n->text && ws->host.measure) {
            TextSize ts = { 0, 0 };
            text_lines(ws, n, n->font_size, wrap_of(n, n->wrap_w), line_size, &ts);
            w = ts.w + n->tmargin[0] + n->tmargin[2];
            h = ts.h + n->tmargin[1] + n->tmargin[3];
            w += fabsf(n->shadow[0]);
            h += fabsf(n->shadow[1]);
        }
        break;
    case PKW_SWITCHER:
        if (n->active >= 0 && n->active < n->nkids) { w = n->kids[n->active]->dw; h = n->kids[n->active]->dh; }
        break;
    case PKW_VBOX: case PKW_HBOX:
        for (int i = 0; i < n->nkids; i++) {
            const PkWNode *k = n->kids[i];
            if (!shown(k)) continue;
            float kw = k->dw + k->pad[0] + k->pad[2], kh = k->dh + k->pad[1] + k->pad[3];
            if (n->kind == PKW_VBOX) { if (kw > w) w = kw; h += kh; }
            else { w += kw; if (kh > h) h = kh; }
        }
        break;
    case PKW_CANVAS:
        break;   /* SConstraintCanvas: tamanho vem do pai */
    case PKW_UGRID: {   /* SUniformGridPanel: celulas iguais = maior filho; linhas x colunas */
        int rows = 0, cols = 0;
        float cw = 0, ch = 0;
        for (int i = 0; i < n->nkids; i++) {
            const PkWNode *k = n->kids[i];
            if (!shown(k)) continue;
            if (k->grid_row + 1 > rows) rows = k->grid_row + 1;
            if (k->grid_col + 1 > cols) cols = k->grid_col + 1;
            cw = fmaxf(cw, k->dw + k->pad[0] + k->pad[2]);
            ch = fmaxf(ch, k->dh + k->pad[1] + k->pad[3]);
        }
        w = cw * (float)cols;
        h = ch * (float)rows;
        break;
    }
    default:     /* Overlay, SizeBox, Button, Border, User, ScaleBox, conteudo */
        for (int i = 0; i < n->nkids; i++) {
            const PkWNode *k = n->kids[i];
            if (!shown(k)) continue;
            float kw = k->dw + k->pad[0] + k->pad[2], kh = k->dh + k->pad[1] + k->pad[3];
            if (kw > w) w = kw;
            if (kh > h) h = kh;
        }
        if (n->kind == PKW_BUTTON || n->kind == PKW_BORDER) { w += n->bpad[0] + n->bpad[2]; h += n->bpad[1] + n->bpad[3]; }
        if (n->kind == PKW_SIZEBOX) {
            if (n->wo >= 0) w = n->wo;
            if (n->ho >= 0) h = n->ho;
            if (n->minw >= 0 && w < n->minw) w = n->minw;
            if (n->minh >= 0 && h < n->minh) h = n->minh;
            if (n->maxw >= 0 && w > n->maxw) w = n->maxw;
            if (n->maxh >= 0 && h > n->maxh) h = n->maxh;
        }
        break;
    }
    n->dw = w;
    n->dh = h;
}

/* tela = local * s + t, depois a rotacao rot (c, s, tx, ty) se has_rot; fg = texto; tint = UserWidget */
typedef struct { float s[2], t[2], op, fg[4], tint[4]; int has_rot; float rot[6]; } Xf;

static uint8_t to_srgb8(float c)
{
    if (c <= 0) return 0;
    if (c >= 1) return 255;
    float s = c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
    return (uint8_t)(s * 255.0f + 0.5f);
}

static PkWDraw *push_draw(PkWidgetSys *ws)
{
    if (ws->ndraws == ws->draws_cap) {
        int nc = ws->draws_cap ? ws->draws_cap * 2 : 256;
        PkWDraw *nd = (PkWDraw *)realloc(ws->draws, sizeof(PkWDraw) * (size_t)nc);
        if (!nd) return NULL;
        ws->draws = nd;
        ws->draws_cap = nc;
    }
    PkWDraw *d = &ws->draws[ws->ndraws++];
    memset(d, 0, sizeof(*d));
    return d;
}

static void set_rot(PkWDraw *d, const Xf *x)
{
    d->has_rot = x->has_rot ? 2 : 0;
    memcpy(d->rot, x->rot, sizeof(d->rot));
}

static void set_rgba(uint8_t out[4], const float c[4], float op)
{
    out[0] = to_srgb8(c[0]);
    out[1] = to_srgb8(c[1]);
    out[2] = to_srgb8(c[2]);
    float a = c[3] * op;
    out[3] = (uint8_t)(a <= 0 ? 0 : a >= 1 ? 255 : a * 255.0f + 0.5f);
}

static void draw_brush(PkWidgetSys *ws, const PkWBrush *b, const float col[4], const Xf *x, float px, float py,
                       float pw, float ph)
{
    if (b->draw_as == 0) return;
    float c[4] = { b->tint[0] * col[0] * x->tint[0], b->tint[1] * col[1] * x->tint[1],
                   b->tint[2] * col[2] * x->tint[2], b->tint[3] * col[3] * x->tint[3] };
    if (c[3] * x->op <= 0.0f) return;
    PkWDraw *d = push_draw(ws);
    if (!d) return;
    d->kind = 0;
    d->res_kind = b->res_kind;
    d->draw_as = b->draw_as;
    d->res = b->res;
    d->x = px * x->s[0] + x->t[0];
    d->y = py * x->s[1] + x->t[1];
    d->w = pw * x->s[0];
    d->h = ph * x->s[1];
    d->img[0] = b->size[0] * x->s[0];
    d->img[1] = b->size[1] * x->s[1];
    memcpy(d->margin, b->margin, sizeof(d->margin));
    if (b->has_uv) memcpy(d->uv, b->uv, sizeof(d->uv));
    else { d->uv[0] = d->uv[1] = 0.0f; d->uv[2] = d->uv[3] = 1.0f; }
    set_rgba(d->rgba, c, x->op);
    set_rot(d, x);
}

typedef struct {
    PkWidgetSys   *ws;
    const PkWNode *n;
    const Xf      *x;
    float          px, y, pw, scale;
    int            hover;
} TextDraw;

/* linhas do layout atual num buffer unico, refeito a cada layout (antes cada linha era um malloc guardado ate o fim) */
static const char *line_store(PkWidgetSys *ws, const char *s)
{
    size_t n = strlen(s) + 1;
    if (ws->lines_used + n > ws->lines_cap) {
        size_t nc = (ws->lines_used + n) * 2 + 256;
        char *nb = (char *)malloc(nc);
        if (!nb) return "";
        if (ws->lines_used) memcpy(nb, ws->lines, ws->lines_used);
        for (int i = 0; i < ws->ndraws; i++)
            if (ws->draws[i].kind == 1 && ws->draws[i].text >= ws->lines && ws->draws[i].text < ws->lines + ws->lines_used)
                ws->draws[i].text = nb + (ws->draws[i].text - ws->lines);
        free(ws->lines);
        ws->lines = nb;
        ws->lines_cap = nc;
    }
    char *d = ws->lines + ws->lines_used;
    memcpy(d, s, n);
    ws->lines_used += n;
    return d;
}

static void line_draw(void *u, const char *line, float lw, float lh, float bl)
{
    TextDraw *t = (TextDraw *)u;
    const PkWNode *n = t->n;
    const Xf *x = t->x;
    if (line[0]) {
        float tx = t->px;
        if (n->justify == 1) tx = t->px + (t->pw - lw - fabsf(n->shadow[0])) * 0.5f;
        else if (n->justify == 2) tx = t->px + t->pw - lw - fabsf(n->shadow[0]);
        PkWDraw *d = push_draw(t->ws);
        if (!d) return;
        d->kind = 1;
        set_rot(d, x);
        d->text = line_store(t->ws, line);
        d->native = fabsf(x->s[1] - 1.0f) < 1e-4f;
        d->font = n->font;
        d->size_pt = n->font_size * t->scale * x->s[1];
        d->x = tx * x->s[0] + x->t[0];
        d->y = t->y * x->s[1] + x->t[1];
        d->ls = pk_widget_letter(n->letter, n->font_size * t->scale) * x->s[0];
        d->w = lw * x->s[0];
        d->h = lh * x->s[1];
        d->baseline = bl * x->s[1];
        d->justify = n->justify;
        const float *bc = t->hover && n->has_hover_col ? n->hover_col : n->color;
        float tc[4] = { bc[0] * x->fg[0] * x->tint[0], bc[1] * x->fg[1] * x->tint[1],
                        bc[2] * x->fg[2] * x->tint[2], bc[3] * x->fg[3] * x->tint[3] };
        set_rgba(d->rgba, tc, x->op);
        d->shadow[0] = n->shadow[0] * x->s[0];
        d->shadow[1] = n->shadow[1] * x->s[1];
        set_rgba(d->shadow_rgba, n->shadow_col, x->op);
        if (n->glow > 0.0f) {
            d->glow = n->glow * x->s[1];
            set_rgba(d->glow_rgba, n->glow_col, x->op);
        }
        if (n->skew != 0.0f && !d->has_rot) {   /* SkewAmount: x' = x + k (linha de base - y) */
            d->has_rot = 2;
            d->rot[0] = d->rot[5] = 1.0f;
            d->rot[1] = d->rot[3] = 0.0f;
            d->rot[4] = -n->skew;
            d->rot[2] = n->skew * (d->y + d->baseline);
        }
    }
    t->y += lh;
}

/* BCS_FitTextBlock (SFitTextBlock, 0x144e901a0): procura o maior tamanho que cabe em (largura - 1, altura - 1), de 0,5 em
 * 0,5 pt: 1) sem quebra, ate NoWrapMinScale (em ja/zh, ate MinScale); 2) com quebra, ate MinScale; 3) com quebra, ate 4 pt.
 * Devolve o tamanho e a largura de quebra (0 = sem). */
static float fit_size(PkWidgetSys *ws, const PkWNode *n, float pw, float ph, float *wrap)
{
    float full = n->font_size, mw = fmaxf(pw - 1.0f, 0.0f), mh = fmaxf(ph - 1.0f, 0.0f), least = fminf(full, 4.0f);
    *wrap = 0.0f;
    if (full <= 0.0f || pw <= 0.0f || ph <= 0.0f) return full;
    const char *lang = ws->text ? ws->text->lang : "";
    int prefer = !strncmp(lang, "ja", 2) || !strncmp(lang, "zh", 2);   /* NoWrapPreferredLanguages do ctor */
    float lo_wrap = fmaxf(fminf(fmaxf(n->fit_min, 0.0f), 1.0f) * full, least);
    float lo_nowrap = fmaxf(fminf(fmaxf(prefer ? n->fit_min : n->fit_nowrap, 0.0f), 1.0f) * full, least);
    TextSize ts = { 0, 0 };
    text_lines(ws, n, full, 0.0f, line_size, &ts);   /* sem quebra o tamanho e proporcional a fonte */
    float mx = n->tmargin[0] + n->tmargin[2], my = n->tmargin[1] + n->tmargin[3];
    for (float s = full;; s -= 0.5f) {
        if (s < lo_nowrap) s = lo_nowrap;
        if (ts.w * s / full + mx <= mw && ts.h * s / full + my <= mh) return s;
        if (s <= lo_nowrap) break;
    }
    *wrap = fmaxf(mw - mx, 1.0f);
    float hi = full, lo = lo_wrap;
    for (int pass = 0; pass < 2; pass++) {
        int cnt = (int)ceilf((hi - lo) * 2.0f - 1e-3f), a = 0, b = cnt + 1;   /* candidatos hi - 0,5 k; o ultimo = lo */
        while (a < b) {
            int k = (a + b) / 2;
            float s = k >= cnt ? lo : hi - 0.5f * (float)k;
            ts.w = ts.h = 0.0f;
            text_lines(ws, n, s, *wrap, line_size, &ts);
            if (ts.w + mx <= mw && ts.h + my <= mh) b = k; else a = k + 1;
        }
        if (a <= cnt) return a >= cnt ? lo : hi - 0.5f * (float)a;
        hi = lo;
        lo = least;
    }
    return least;
}

static void draw_text(PkWidgetSys *ws, PkWNode *n, const Xf *x, float px, float py, float pw, float ph, int hover)
{
    if (!n->text || !n->text[0] || !ws->host.measure) return;
    float scale = 1.0f, wrap = -1.0f;
    float bw = pw, bh = ph;
    px += n->tmargin[0];
    py += n->tmargin[1];
    pw -= n->tmargin[0] + n->tmargin[2];
    if (n->autowrap && fabsf(n->wrap_w - pw) > 0.5f) {   /* desired usa a largura do arrange anterior */
        n->wrap_w = pw;
        ws->wrap_changed = 1;
    }
    if (n->fit) {
        /* o ajuste so e refeito quando muda o texto, o idioma, a fonte ou a caixa */
        uint32_t k = 2166136261u;
        for (const char *c = n->text; *c; c++) k = (k ^ (uint8_t)*c) * 16777619u;
        if (ws->text) for (const char *c = ws->text->lang; *c; c++) k = (k ^ (uint8_t)*c) * 16777619u;
        if (n->fit_key != k || n->fit_box[0] != bw || n->fit_box[1] != bh || n->fit_box[2] != n->font_size) {
            n->fit_sz = fit_size(ws, n, bw, bh, &n->fit_wrap);
            n->fit_key = k;
            n->fit_box[0] = bw;
            n->fit_box[1] = bh;
            n->fit_box[2] = n->font_size;
        }
        float sz = n->fit_sz;
        wrap = n->fit_wrap;
        if (n->font_size > 0.0f) scale = sz / n->font_size;
        if (n->fit_va >= 2) {   /* EVerticalAlignment: 2 centro, 3 embaixo */
            TextSize ts = { 0, 0 };
            text_lines(ws, n, sz, wrap, line_size, &ts);
            float rest = bh - n->tmargin[1] - n->tmargin[3] - ts.h;
            py += n->fit_va == 2 ? rest * 0.5f : rest;
        }
    }
    TextDraw td = { ws, n, x, px, py, pw, scale, hover };
    text_lines(ws, n, n->font_size * scale, wrap >= 0.0f ? wrap : wrap_of(n, pw), line_draw, &td);
}

/* alinha um filho de tamanho desejado (dw,dh) numa area (com padding do slot) = AlignChild do Slate, conferido no
 * SOverlay::OnArrangeChildren 0x1416f1940: Center (0x1416f1ad9) = (area - filho) * 0,5 + antes - depois, com a area SEM
 * descontar o padding (o padding desloca inteiro, nao pela metade); Right = area - filho - depois */
static void align_in(const PkWNode *k, float ax, float ay, float aw, float ah, float *ox, float *oy, float *ow,
                     float *oh)
{
    ax += k->pad[0];
    ay += k->pad[1];
    aw = fmaxf(aw - k->pad[0] - k->pad[2], 0.0f);
    ah = fmaxf(ah - k->pad[1] - k->pad[3], 0.0f);
    float w = k->dw < aw ? k->dw : aw, h = k->dh < ah ? k->dh : ah;
    float cx = (k->pad[0] - k->pad[2]) * 0.5f, cy = (k->pad[1] - k->pad[3]) * 0.5f;
    switch (k->ha) {
    case 0: *ox = ax; *ow = aw; break;                       /* Fill */
    case 2: *ox = ax + (aw - w) * 0.5f + cx; *ow = w; break; /* Center */
    case 3: *ox = ax + aw - w; *ow = w; break;               /* Right */
    default: *ox = ax; *ow = w; break;                       /* Left */
    }
    switch (k->va) {
    case 0: *oy = ay; *oh = ah; break;
    case 2: *oy = ay + (ah - h) * 0.5f + cy; *oh = h; break;
    case 3: *oy = ay + ah - h; *oh = h; break;
    default: *oy = ay; *oh = h; break;
    }
}

static void arrange(PkWidgetSys *ws, PkWNode *n, float x, float y, float w, float h, Xf xf, int depth, int hover);

static void clear_rects(PkWNode *n, int depth)
{
    if (!n || depth > W_MAX_DEPTH) return;
    n->aw = n->ah = 0;
    for (int i = 0; i < n->nkids; i++) clear_rects(n->kids[i], depth + 1);
}

static void arrange_kids(PkWidgetSys *ws, PkWNode *n, float x, float y, float w, float h, const Xf *xf, int depth,
                         int hover)
{
    switch (n->kind) {
    case PKW_CANVAS: {
        /* ordem de pintura: ZOrder, depois a ordem dos filhos */
        int order[256], cnt = n->nkids < 256 ? n->nkids : 256;
        for (int i = 0; i < cnt; i++) order[i] = i;
        for (int i = 1; i < cnt; i++)
            for (int j = i; j > 0 && n->kids[order[j - 1]]->zorder > n->kids[order[j]]->zorder; j--) {
                int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
            }
        for (int oi = 0; oi < cnt; oi++) {
            PkWNode *k = n->kids[order[oi]];
            if (!shown(k)) continue;
            /* SConstraintCanvas::ArrangeLayeredChildren */
            float sw = k->autosize ? k->dw : k->off[2], sh = k->autosize ? k->dh : k->off[3];
            float px, py, pw, ph;
            if (k->anc[0] != k->anc[2]) {
                px = w * k->anc[0] + k->off[0];
                pw = w * k->anc[2] - px - k->off[2];
            } else {
                px = w * k->anc[0] + k->off[0] - sw * k->align[0];
                pw = sw;
            }
            if (k->anc[1] != k->anc[3]) {
                py = h * k->anc[1] + k->off[1];
                ph = h * k->anc[3] - py - k->off[3];
            } else {
                py = h * k->anc[1] + k->off[1] - sh * k->align[1];
                ph = sh;
            }
            arrange(ws, k, x + px, y + py, pw, ph, *xf, depth + 1, hover);
        }
        break;
    }
    case PKW_VBOX: case PKW_HBOX: {
        int v = n->kind == PKW_VBOX;
        float fixed = 0, fills = 0;
        for (int i = 0; i < n->nkids; i++) {
            const PkWNode *k = n->kids[i];
            if (!shown(k)) continue;
            float pad = v ? k->pad[1] + k->pad[3] : k->pad[0] + k->pad[2];
            if (k->size_rule == 1) { fills += k->size_val; fixed += pad; }
            else fixed += (v ? k->dh : k->dw) + pad;
        }
        float rest = (v ? h : w) - fixed;
        if (rest < 0) rest = 0;
        float cur = v ? y : x;
        for (int i = 0; i < n->nkids; i++) {
            PkWNode *k = n->kids[i];
            if (!shown(k)) continue;
            float pad = v ? k->pad[1] + k->pad[3] : k->pad[0] + k->pad[2];
            float len = (k->size_rule == 1 ? (fills > 0 ? rest * k->size_val / fills : 0) : (v ? k->dh : k->dw)) + pad;
            float ox, oy, ow, oh;
            if (v) align_in(k, x, cur, w, len, &ox, &oy, &ow, &oh);
            else align_in(k, cur, y, len, h, &ox, &oy, &ow, &oh);
            arrange(ws, k, ox, oy, ow, oh, *xf, depth + 1, hover);
            cur += len;
        }
        break;
    }
    case PKW_UGRID: {
        int rows = 0, cols = 0;
        for (int i = 0; i < n->nkids; i++) {
            const PkWNode *k = n->kids[i];
            if (!shown(k)) continue;
            if (k->grid_row + 1 > rows) rows = k->grid_row + 1;
            if (k->grid_col + 1 > cols) cols = k->grid_col + 1;
        }
        if (!rows || !cols) break;
        float cw = w / (float)cols, ch = h / (float)rows;
        for (int i = 0; i < n->nkids; i++) {
            PkWNode *k = n->kids[i];
            if (!shown(k)) continue;
            float ox, oy, ow, oh;
            align_in(k, x + cw * k->grid_col, y + ch * k->grid_row, cw, ch, &ox, &oy, &ow, &oh);
            arrange(ws, k, ox, oy, ow, oh, *xf, depth + 1, hover);
        }
        break;
    }
    case PKW_SWITCHER:
        if (n->active >= 0 && n->active < n->nkids) {
            PkWNode *k = n->kids[n->active];
            float ox, oy, ow, oh;
            align_in(k, x, y, w, h, &ox, &oy, &ow, &oh);
            arrange(ws, k, ox, oy, ow, oh, *xf, depth + 1, hover);
        }
        break;
    case PKW_SCALEBOX:
        if (n->nkids) {
            PkWNode *k = n->kids[0];
            float sc = 1.0f, sx = k->dw > 0 ? w / k->dw : 1.0f, sy = k->dh > 0 ? h / k->dh : 1.0f;
            switch (n->stretch) {
            case 1: unimpl(ws, "ScaleBox Stretch=Fill em", n->name); break;
            case 2: sc = sx < sy ? sx : sy; break;
            case 3: sc = sx; break;
            case 4: sc = sy; break;
            case 5: sc = sx > sy ? sx : sy; break;
            case 6: sc = n->user_scale; break;
            default: break;
            }
            float cw = k->dw * sc, ch = k->dh * sc, cx = x + (w - cw) * 0.5f, cy = y + (h - ch) * 0.5f;
            Xf x2 = *xf;
            /* filho desenhado no tamanho desejado e escalado em torno de (cx, cy) */
            x2.t[0] = xf->t[0] + cx * xf->s[0] * (1.0f - sc);
            x2.t[1] = xf->t[1] + cy * xf->s[1] * (1.0f - sc);
            x2.s[0] = xf->s[0] * sc;
            x2.s[1] = xf->s[1] * sc;
            arrange(ws, k, cx, cy, k->dw, k->dh, x2, depth + 1, hover);
        }
        break;
    default: {
        float ix = x, iy = y, iw = w, ih = h;
        if (n->kind == PKW_BUTTON || n->kind == PKW_BORDER) {
            ix += n->bpad[0]; iy += n->bpad[1];
            iw -= n->bpad[0] + n->bpad[2]; ih -= n->bpad[1] + n->bpad[3];
        }
        for (int i = 0; i < n->nkids; i++) {
            PkWNode *k = n->kids[i];
            if (!shown(k)) continue;
            float ox, oy, ow, oh;
            if (n->kind == PKW_USER) { ox = ix; oy = iy; ow = iw; oh = ih; }   /* raiz da arvore ocupa tudo */
            else align_in(k, ix, iy, iw, ih, &ox, &oy, &ow, &oh);
            arrange(ws, k, ox, oy, ow, oh, *xf, depth + 1, hover);
        }
        break;
    }
    }
}

static void arrange(PkWidgetSys *ws, PkWNode *n, float x, float y, float w, float h, Xf xf, int depth, int hover)
{
    if (depth > W_MAX_DEPTH || !shown(n)) return;
    hover |= n->hovered;
    if (n->disabled) hover |= 2;
    if ((hover & 2) && n->kind == PKW_BUTTON) memcpy(xf.fg, n->disabled_fg, sizeof(xf.fg));
    if (n->kind == PKW_USER)
        for (int k = 0; k < 4; k++) xf.tint[k] *= n->color[k];
    /* render transform em torno do pivo (nao muda o layout) */
    if (n->rt_s[0] != 1 || n->rt_s[1] != 1 || n->rt_t[0] != 0 || n->rt_t[1] != 0) {
        float pvx = x + n->rt_pivot[0] * w, pvy = y + n->rt_pivot[1] * h;
        Xf o = xf;
        xf.s[0] = o.s[0] * n->rt_s[0];
        xf.s[1] = o.s[1] * n->rt_s[1];
        xf.t[0] = o.s[0] * (pvx - pvx * n->rt_s[0] + n->rt_t[0]) + o.t[0];
        xf.t[1] = o.s[1] * (pvy - pvy * n->rt_s[1] + n->rt_t[1]) + o.t[1];
    }
    if (n->rt_angle != 0.0f || n->rt_shear[0] != 0.0f || n->rt_shear[1] != 0.0f) {
        /* FWidgetTransform::ToSlateRenderTransform: Concatenate(FScale2D, FShear2D::FromShearAngles, FQuat2D(Angle)),
         * Translation, em torno do pivo. FShear2D: x += y tan(ShearX), y += x tan(ShearY), angulos limitados a +-89 graus.
         * A escala do pai (sx, sy) vem depois: A = S R C S^-1 (pai espelhado inverte o giro) */
        float sx = xf.s[0] / (n->rt_s[0] != 0.0f ? n->rt_s[0] : 1.0f), sy = xf.s[1] / (n->rt_s[1] != 0.0f ? n->rt_s[1] : 1.0f);
        const float dr = 3.14159265358979f / 180.0f;
        float cc = cosf(n->rt_angle * dr), ss = sinf(n->rt_angle * dr);
        float shx = tanf(fmaxf(-89.0f, fminf(89.0f, n->rt_shear[0])) * dr), shy = tanf(fmaxf(-89.0f, fminf(89.0f, n->rt_shear[1])) * dr);
        /* A = { a, b, c, d }: x' = a x + c y; y' = b x + d y */
        float rel = sx != 0.0f && sy != 0.0f ? sy / sx : 1.0f;
        float a = cc - ss * shy, b = (ss + cc * shy) * rel, c = (cc * shx - ss) / rel, d = ss * shx + cc;
        float px = (x + n->rt_pivot[0] * w) * xf.s[0] + xf.t[0], py = (y + n->rt_pivot[1] * h) * xf.s[1] + xf.t[1];
        float q[6] = { a, b, px - (a * px + c * py), py - (b * px + d * py), c, d };
        if (xf.has_rot) {
            const float *o = xf.rot;
            float t[6] = { o[0] * q[0] + o[4] * q[1], o[1] * q[0] + o[5] * q[1], o[0] * q[2] + o[4] * q[3] + o[2],
                           o[1] * q[2] + o[5] * q[3] + o[3], o[0] * q[4] + o[4] * q[5], o[1] * q[4] + o[5] * q[5] };
            memcpy(q, t, sizeof(q));
        }
        memcpy(xf.rot, q, sizeof(q));
        xf.has_rot = 1;
    }
    xf.op *= n->opacity;
    if (xf.op <= 0.0f) return;
    n->ax = x * xf.s[0] + xf.t[0];
    n->ay = y * xf.s[1] + xf.t[1];
    n->aw = w * xf.s[0];
    n->ah = h * xf.s[1];
    int vis = n->vis != 2;   /* Hidden: ocupa espaco, nao desenha */
    if (vis && n->blur * xf.op > ws->blur) ws->blur = n->blur * xf.op;
    if (vis) {
        if (n->kind == PKW_IMAGE) {
            int nd = ws->ndraws;
            draw_brush(ws, &n->brush, n->color, &xf, x, y, w, h);
            if (n->burn_px && ws->ndraws > nd) {
                PkWDraw *d = &ws->draws[nd];
                d->px = n->burn_px;
                d->px_w = PK_BURN_W;
                d->px_h = PK_BURN_H;
                d->burn_on = 1;
                memcpy(d->burn, n->burn, sizeof(d->burn));
            }
        }
        else if (n->kind == PKW_BORDER) draw_brush(ws, &n->brush, n->color, &xf, x, y, w, h);
        else if (n->kind == PKW_PROGRESS) {
            float p = n->percent < 0 ? 0 : n->percent > 1 ? 1 : n->percent;
            draw_brush(ws, &n->bstyle[0], k_white, &xf, x, y, w, h);
            if (p > 0) draw_brush(ws, &n->bstyle[1], n->hover_col, &xf, x, y, w * p, h);
        }
        else if (n->kind == PKW_SLIDER) {
            /* SSlider::OnPaint: barra centrada com recuo de meio polegar; IndentHandle recua o polegar mais meio de cada lado */
            float p = n->percent < 0 ? 0 : n->percent > 1 ? 1 : n->percent;
            PkWBrush rb;
            memset(&rb, 0, sizeof(rb));
            rb.draw_as = 3;
            rb.tint[0] = rb.tint[1] = rb.tint[2] = rb.tint[3] = 1.0f;
            rb.uv[2] = rb.uv[3] = 1.0f;
            float tw = n->brush.size[0], th = n->brush.size[1], bt = n->bpad[0];
            draw_brush(ws, &rb, n->color, &xf, x + tw * 0.5f, y + (h - bt) * 0.5f, w - tw, bt);
            draw_brush(ws, &rb, n->hover_col, &xf, x + tw * 0.5f + (w - 2.0f * tw) * p, y + (h - th) * 0.5f, tw, th);
        }
        else if (n->kind == PKW_BUTTON) draw_brush(ws, &n->bstyle[(hover & 2) ? 3 : (hover & 1) ? 1 : 0], n->color, &xf, x, y, w, h);
        else if (n->kind == PKW_TEXT) draw_text(ws, n, &xf, x, y, w, h, (hover & 1) && !(hover & 2));
    }
    if (vis) arrange_kids(ws, n, x, y, w, h, &xf, depth, hover);
}

/* ------------------------------------------------------------------ API */

int pk_widget_init(PkWidgetSys *ws, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host)
{
    memset(ws, 0, sizeof(*ws));
    ws->s = s;
    ws->ios = ios;
    ws->text = text;
    if (host) ws->host = *host;
    return 0;
}

void pk_widget_free(PkWidgetSys *ws)
{
    for (int i = 0; i < ws->npkgs; i++)
        if (ws->pkgs[i].ok) { pk_zen_free(&ws->pkgs[i].z); free(ws->pkgs[i].data); }
    for (int i = 0; i < ws->nblocks; i++) free(ws->blocks[i]);
    free(ws->blocks);
    free(ws->draws);
    free(ws->lines);
    memset(ws, 0, sizeof(*ws));
}

static PkWNode *instantiate(PkWidgetSys *ws, const char *game_path, PkWPkg **out_pkg)
{
    PkWPkg *p = get_pkg(ws, game_path);
    if (!p) return NULL;
    if (out_pkg) *out_pkg = p;
    const char *base = strrchr(game_path, '/');
    base = base ? base + 1 : game_path;
    char cname[128], dname[140];
    snprintf(cname, sizeof(cname), "%s_C", base);
    snprintf(dname, sizeof(dname), "Default__%s_C", base);
    int cls = -1, cdo = -1;
    for (uint32_t e = 0; e < p->z.export_count; e++) {
        char nm[160];
        export_name(&p->z, e, nm, sizeof(nm));
        if (!strcmp(nm, cname)) cls = (int)e;
        else if (!strcmp(nm, dname)) cdo = (int)e;
    }
    if (cls < 0 || cdo < 0) { W_LOG("[UI] %s: classe/CDO nao encontrados", game_path); return NULL; }
    /* a raiz e a propria instancia (CDO) com a arvore da classe */
    PkWNode *root = build(ws, p, (uint32_t)cdo, 0);
    if (root && !root->nkids) {
        PkWNode *r = build_class_tree(ws, p, (uint32_t)cls, 0);
        if (r) {
            root->kids = (PkWNode **)own(ws, malloc(sizeof(PkWNode *)));
            if (root->kids) { root->kids[0] = r; root->nkids = 1; }
        }
    }
    return root;
}

PkWNode *pk_widget_instantiate(PkWidgetSys *ws, const char *game_path)
{
    PkWNode *n = instantiate(ws, game_path, NULL);
    if (n) read_slot(ws, n, NULL, NULL);
    return n;
}

int pk_widget_add_child(PkWidgetSys *ws, PkWNode *parent, PkWNode *kid, int row, int col)
{
    if (!parent || !kid) return -1;
    PkWNode **k = (PkWNode **)own(ws, malloc(sizeof(PkWNode *) * (size_t)(parent->nkids + 1)));
    if (!k) return -1;
    if (parent->nkids) memcpy(k, parent->kids, sizeof(PkWNode *) * (size_t)parent->nkids);
    k[parent->nkids] = kid;
    parent->kids = k;   /* o array antigo continua em ws->blocks ate o pk_widget_free */
    parent->nkids++;
    if (parent->kind == PKW_UGRID) {
        kid->grid_row = (uint8_t)row;
        kid->grid_col = (uint8_t)col;
        kid->ha = kid->va = 1;
    } else if (parent->kind == PKW_OVERLAY) {
        kid->ha = kid->va = 1;
    }
    return 0;
}

void pk_widget_precache(PkSchema *s, PkIoStore *ios, const PkText *text, const char *const *paths, int n)
{
    PkWidgetSys *ws = (PkWidgetSys *)malloc(sizeof(*ws));
    for (int i = 0; ws && i < n; i++) {
        if (pk_widget_init(ws, s, ios, text, NULL) == 0) pk_widget_load(ws, paths[i]);
        pk_widget_free(ws);
    }
    free(ws);
}

int pk_widget_load(PkWidgetSys *ws, const char *game_path)
{
    PkWPkg *p = NULL;
    ws->root = instantiate(ws, game_path, &p);
    if (!p) return -1;
    ws->root_pkg = (int)(p - ws->pkgs);
    if (!ws->root) return -3;
    W_LOG("[UI] %s: %d widgets, %d pacotes, %d nao implementados", game_path, ws->nnodes, ws->npkgs, ws->nunimpl);
    return 0;
}

void pk_widget_layout(PkWidgetSys *ws, float w, float h)
{
    ws->lay_w = w;
    ws->lay_h = h;
    ws->ndraws = 0;
    if (!ws->root) return;
    for (int pass = 0; pass < 3; pass++) {   /* AutoWrapText: a largura de quebra vem do arrange */
        ws->ndraws = 0;
        ws->blur = 0.0f;
        ws->lines_used = 0;
        ws->wrap_changed = 0;
        clear_rects(ws->root, 0);
        desired(ws, ws->root);
        Xf xf = { { 1, 1 }, { 0, 0 }, 1.0f, { 1, 1, 1, 1 }, { 1, 1, 1, 1 }, 0, { 1, 0, 0, 0, 0, 1 } };
        arrange(ws, ws->root, 0, 0, w, h, xf, 0, 0);
        if (!ws->wrap_changed) break;
    }
}

/* ------------------------------------------------------------------ animacoes (UMG / Sequencer) */

/* elementos de um TArray<struct> -> props de cada um */
static int array_structs(PkWidgetSys *ws, const PkPropVal *v, const uint8_t **el, int max)
{
    if (!v || v->zero || v->p->type != PKP_ARRAY) return 0;
    int n = pk_prop_array(ws->s, v, el, max);
    return n < 0 ? 0 : n > max ? max : n;
}

static int read_export_props(PkWidgetSys *ws, const PkZenPackage *z, uint32_t ei, PkPropVal *vals, int max)
{
    if (ei >= z->export_count) return -1;
    int t = pk_bp_export_type(ws->s, ws->ios, z, ei);
    if (t < 0) return -1;
    const PkZenExport *x = &z->exports[ei];
    const uint8_t *d = z->data + z->header_size + x->serial_offset;
    int cnt;
    const char *err;
    if (!pk_uprops_read(ws->s, t, d, d + x->serial_size, vals, max, &cnt, &err)) return -1;
    return cnt > max ? max : cnt;
}

static int read_elem_props(PkWidgetSys *ws, const PkSProp *kid, const uint8_t *p, const uint8_t *end, PkPropVal *vals,
                           int max)
{
    int cnt;
    const char *err;
    if (!pk_uprops_read(ws->s, kid->stype, p, end, vals, max, &cnt, &err)) return -1;
    return cnt > max ? max : cnt;
}

static int parse_curve(const PkPropVal *v, PkWChan *c)
{
    if (!v || v->zero || v->size < 10) return -1;
    const uint8_t *p = v->data, *end = p + v->size;
    c->pre = p[0];
    c->post = p[1];
    int32_t n = (int32_t)rd32(p + 6);
    if (n < 0 || n > 16) return -2;
    p += 10;
    for (int i = 0; i < n; i++) c->t[i] = (int32_t)rd32(p + 4 * i);
    p += 4 * (size_t)n;
    int32_t es = (int32_t)rd32(p), m = (int32_t)rd32(p + 4);
    p += 8;
    if (m != n || es < 24) return -3;
    int dbl = es >= 32;   /* MovieSceneDoubleValue */
    for (int i = 0; i < n; i++, p += es) {
        const uint8_t *k = p;
        if (dbl) { double d; memcpy(&d, k, 8); c->v[i] = (float)d; k += 8; }
        else { memcpy(&c->v[i], k, 4); k += 4; }
        memcpy(&c->at[i], k, 4);
        memcpy(&c->lt[i], k + 4, 4);
        if (k[16]) W_LOG("[UNIMPLEMENTED] UI: tangente com peso (curva de animacao); usando sem peso");
        c->interp[i] = k[20];
    }
    p += dbl ? 8 : 4;   /* valor padrao */
    p += 4;             /* bHasDefaultValue */
    if (p + 8 > end) return -4;
    int32_t num = (int32_t)rd32(p), den = (int32_t)rd32(p + 4);
    c->tick = den ? (float)num / (float)den : 60000.0f;
    c->n = n;
    return 0;
}

static float eval_curve(const PkWChan *c, float sec)
{
    if (c->n <= 0) return 0.0f;
    float f = sec * c->tick;   /* em ticks */
    if (f <= (float)c->t[0]) return c->v[0];               /* extrapolacao Constant */
    if (f >= (float)c->t[c->n - 1]) return c->v[c->n - 1];
    int i = 0;
    while (i + 1 < c->n && (float)c->t[i + 1] <= f) i++;
    float t0 = (float)c->t[i], t1 = (float)c->t[i + 1], dt = t1 - t0;
    float u = dt > 0 ? (f - t0) / dt : 0.0f;
    float a = c->v[i], b = c->v[i + 1];
    switch (c->interp[i]) {
    case 1: return a;                       /* constante */
    case 0: return a + (b - a) * u;         /* linear */
    default: {                              /* cubica: Bezier com tangentes (valor por tick) */
        float p1 = a + c->lt[i] * dt / 3.0f, p2 = b - c->at[i + 1] * dt / 3.0f, w = 1.0f - u;
        return w * w * w * a + 3 * w * w * u * p1 + 3 * w * u * u * p2 + u * u * u * b;
    }
    }
}

static PkWChan *new_chan(PkWAnim *a, PkWNode *n, int target)
{
    if (a->nch >= PKW_MAX_CHANNELS) {
        W_LOG("[UI] animacao %s: mais de %d canais (resto ignorado)", a->name, PKW_MAX_CHANNELS);
        return NULL;
    }
    PkWChan *c = &a->ch[a->nch];
    memset(c, 0, sizeof(*c));
    c->node = n;
    c->target = (uint8_t)target;
    return c;
}

static int anim_load(PkWidgetSys *ws, const PkZenPackage *z, PkWNode *scope, const char *name, PkWAnim *a);

int pk_widget_anim_load(PkWidgetSys *ws, const char *name, PkWAnim *a)
{
    memset(a, 0, sizeof(*a));
    snprintf(a->name, sizeof(a->name), "%s", name);
    if (ws->root_pkg < 0 || ws->root_pkg >= ws->npkgs || !ws->pkgs[ws->root_pkg].ok) return -1;
    return anim_load(ws, &ws->pkgs[ws->root_pkg].z, NULL, name, a);
}

int pk_widget_anim_load_in(PkWidgetSys *ws, const char *game_path, PkWNode *scope, const char *name, PkWAnim *a)
{
    memset(a, 0, sizeof(*a));
    snprintf(a->name, sizeof(a->name), "%s", name);
    PkWPkg *p = get_pkg(ws, game_path);
    if (!p || !p->ok) return -1;
    return anim_load(ws, &p->z, scope, name, a);
}

static int anim_load(PkWidgetSys *ws, const PkZenPackage *z, PkWNode *scope, const char *name, PkWAnim *a)
{
    char inst[80];
    snprintf(inst, sizeof(inst), "%s_INST", name);
    int ai = -1;
    for (uint32_t e = 0; e < z->export_count; e++) {
        char nm[96];
        if (!strcmp(export_name(z, e, nm, sizeof(nm)), inst)) { ai = (int)e; break; }
    }
    if (ai < 0) { W_LOG("[UI] animacao %s nao encontrada", name); return -2; }
    static PkPropVal va[64], vm[64], vb[16], vt[64], vs[64];
    int na = read_export_props(ws, z, (uint32_t)ai, va, 64);
    const PkPropVal *pms = na > 0 ? pk_uprops_find(va, na, "MovieScene") : NULL;
    const PkPropVal *pbind = na > 0 ? pk_uprops_find(va, na, "AnimationBindings") : NULL;
    int32_t msi = pms ? pk_prop_i32(pms) : 0;
    if (msi <= 0) return -3;
    int nm = read_export_props(ws, z, (uint32_t)(msi - 1), vm, 64);
    if (nm < 0) { W_LOG("[UI] MovieScene de %s ilegivel", name); return -4; }
    const PkPropVal *pr = pk_uprops_find(vm, nm, "PlaybackRange");
    const PkPropVal *pob = pk_uprops_find(vm, nm, "ObjectBindings");
    /* guid -> widget pelos AnimationBindings (WidgetName) */
    const uint8_t *be[32], *oe[32];
    int nb = array_structs(ws, pbind, be, 32), no = array_structs(ws, pob, oe, 32);
    int32_t upper = 0;
    if (pr && !pr->zero && pr->size >= 10) upper = (int32_t)rd32(pr->data + 6);
    float tick = 0;
    for (int o = 0; o < no; o++) {
        const uint8_t *oend = o + 1 < no ? oe[o + 1] : pob->data + pob->size;
        int nv = read_elem_props(ws, pob->p->kids, oe[o], oend, vb, 16);
        const PkPropVal *g = nv > 0 ? pk_uprops_find(vb, nv, "ObjectGuid") : NULL;
        const PkPropVal *tr = nv > 0 ? pk_uprops_find(vb, nv, "Tracks") : NULL;
        if (!g || g->size < 16) continue;
        PkWNode *node = NULL;
        for (int b = 0; b < nb && !node; b++) {
            const uint8_t *bend = b + 1 < nb ? be[b + 1] : pbind->data + pbind->size;
            static PkPropVal vw[16];
            int nw = read_elem_props(ws, pbind->p->kids, be[b], bend, vw, 16);
            const PkPropVal *ag = nw > 0 ? pk_uprops_find(vw, nw, "AnimationGuid") : NULL;
            const PkPropVal *wn = nw > 0 ? pk_uprops_find(vw, nw, "WidgetName") : NULL;
            if (ag && ag->size >= 16 && !memcmp(ag->data, g->data, 16) && wn) {
                char wbuf[64];
                pk_prop_name(wn, z, wbuf, sizeof(wbuf));
                const PkPropVal *rw = pk_uprops_find(vw, nw, "bIsRootWidget");
                if (rw && pk_prop_bool(rw)) node = scope ? scope : ws->root;   /* o proprio UserWidget */
                else node = scope ? pk_widget_find_in(scope, wbuf) : pk_widget_find(ws, wbuf);
                if (!node) W_LOG("[UI] animacao %s: widget %s nao existe", name, wbuf);
            }
        }
        if (!node) continue;
        const uint8_t *te[16];
        int ntr = tr ? pk_prop_array(ws->s, tr, te, 16) : 0;
        for (int k = 0; k < ntr && k < 16; k++) {
            int32_t ti = (int32_t)rd32(te[k]);
            if (ti <= 0) continue;
            const char *tcls = pk_schema_script_name(ws->s, z->exports[ti - 1].class_index);
            int nt = read_export_props(ws, z, (uint32_t)(ti - 1), vt, 64);
            const PkPropVal *secs = nt > 0 ? pk_uprops_find(vt, nt, "Sections") : NULL;
            const uint8_t *se[8];
            int nsec = secs ? pk_prop_array(ws->s, secs, se, 8) : 0;
            char prop[64] = "";
            /* PropertyBinding.PropertyName (struct aninhado) */
            const PkPropVal *pb = nt > 0 ? pk_uprops_find(vt, nt, "PropertyBinding") : NULL;
            if (pb && !pb->zero) {
                static PkPropVal vp[8];
                int np = read_elem_props(ws, pb->p, pb->data, pb->data + pb->size, vp, 8);
                const PkPropVal *pn = np > 0 ? pk_uprops_find(vp, np, "PropertyName") : NULL;
                if (pn) pk_prop_name(pn, z, prop, sizeof(prop));
            }
            for (int si = 0; si < nsec && si < 8; si++) {
                int32_t sx = (int32_t)rd32(se[si]);
                if (sx <= 0) continue;
                int ns = read_export_props(ws, z, (uint32_t)(sx - 1), vs, 64);
                if (ns < 0) { W_LOG("[UI] secao de animacao ilegivel (%s)", tcls ? tcls : "?"); continue; }
                if (tcls && !strcmp(tcls, "MovieSceneFloatTrack") && !strcmp(prop, "RenderOpacity")) {
                    PkWChan *c = new_chan(a, node, PKW_AT_OPACITY);
                    if (c && parse_curve(pk_uprops_find(vs, ns, "FloatCurve"), c) == 0) { a->nch++; tick = c->tick; }
                } else if (tcls && !strcmp(tcls, "MovieSceneFloatTrack") && !strcmp(prop, "BlurStrength")) {
                    PkWChan *c = new_chan(a, node, PKW_AT_BLUR);
                    if (c && parse_curve(pk_uprops_find(vs, ns, "FloatCurve"), c) == 0) { a->nch++; tick = c->tick; }
                } else if (tcls && !strcmp(tcls, "MovieScene2DTransformTrack")) {
                    /* EMovieScene2DTransformChannel (MovieScene2DTransformSection.h):
                     * bit 0=TX, 1=TY, 2=Rot, 3=SX, 4=SY, 5=ShX, 6=ShY; default AllTransform (0x7F) */
                    uint32_t tmask = 0x7Fu;
                    const PkPropVal *ptm = pk_uprops_find(vs, ns, "TransformMask");
                    if (ptm && !ptm->zero) {
                        static PkPropVal vm2[4];
                        int nm2 = read_elem_props(ws, ptm->p, ptm->data, ptm->data + ptm->size, vm2, 4);
                        const PkPropVal *pmk = nm2 > 0 ? pk_uprops_find(vm2, nm2, "Mask") : NULL;
                        if (pmk) tmask = (uint32_t)pk_prop_i32(pmk);
                    }
                    static const struct { const char *n; uint16_t e; int t; uint32_t bit; } m[] = {
                        { "Translation", 0, PKW_AT_TX, 1u << 0 }, { "Translation", 1, PKW_AT_TY, 1u << 1 },
                        { "Rotation", 0, PKW_AT_ANGLE, 1u << 2 }, { "Scale", 0, PKW_AT_SX, 1u << 3 },
                        { "Scale", 1, PKW_AT_SY, 1u << 4 }, { "Shear", 0, PKW_AT_SHX, 1u << 5 },
                        { "Shear", 1, PKW_AT_SHY, 1u << 6 } };
                    for (size_t q = 0; q < sizeof(m) / sizeof(m[0]); q++) {
                        if (!(tmask & m[q].bit)) continue;
                        for (int i = 0; i < ns; i++)
                            if (!strcmp(vs[i].p->name, m[q].n) && vs[i].elem == m[q].e) {
                                PkWChan *c = new_chan(a, node, m[q].t);
                                if (c && parse_curve(&vs[i], c) == 0) { a->nch++; tick = c->tick; }
                            }
                    }
                } else if (tcls && (!strcmp(tcls, "MovieSceneByteTrack") || !strcmp(tcls, "MovieSceneEnumTrack")) &&
                           !strcmp(prop, "Visibility")) {
                    const PkPropVal *bc = pk_uprops_find(vs, ns, "ByteCurve");
                    if (bc && !bc->zero) {
                        static PkPropVal vb2[8];
                        int nb2 = read_elem_props(ws, bc->p, bc->data, bc->data + bc->size, vb2, 8);
                        const PkPropVal *pt = nb2 > 0 ? pk_uprops_find(vb2, nb2, "Times") : NULL;
                        const PkPropVal *pv = nb2 > 0 ? pk_uprops_find(vb2, nb2, "Values") : NULL;
                        const uint8_t *te2[16], *ve2[16];
                        int nt2 = pt ? pk_prop_array(ws->s, pt, te2, 16) : 0;
                        int nv2 = pv ? pk_prop_array(ws->s, pv, ve2, 16) : 0;
                        int nk = nt2 < nv2 ? nt2 : nv2;
                        if (nk > 0) {
                            PkWChan *c = new_chan(a, node, PKW_AT_VIS);
                            if (c) {
                                c->n = nk;
                                c->tick = tick > 0.0f ? tick : 60000.0f;
                                for (int i = 0; i < nk; i++) {
                                    c->t[i] = (int32_t)rd32(te2[i]);
                                    c->v[i] = (float)ve2[i][0];
                                    c->interp[i] = 1;   /* constante (step) */
                                }
                                a->nch++;
                                if (tick <= 0.0f) tick = c->tick;
                            }
                        }
                    }
                } else {
                    char d[128];
                    snprintf(d, sizeof(d), "%s.%s", tcls ? tcls : "?", prop);
                    unimpl(ws, "trilha de animacao", d);
                }
            }
        }
    }
    a->length = tick > 0 && upper > 0 ? (float)upper / tick : 0.0f;
    W_LOG("[UI] animacao %s: %d canais, %.3f s", name, a->nch, (double)a->length);
    return a->nch > 0 ? 0 : -5;
}

void pk_widget_anim_apply(const PkWAnim *a, float t)
{
    for (int i = 0; i < a->nch; i++) {
        const PkWChan *c = &a->ch[i];
        float v = eval_curve(c, t);
        PkWNode *n = c->node;
        switch (c->target) {
        case PKW_AT_OPACITY: n->opacity = v; break;
        case PKW_AT_TX: n->rt_t[0] = v; break;
        case PKW_AT_TY: n->rt_t[1] = v; break;
        case PKW_AT_ANGLE:
            n->rt_angle = v;
            break;
        case PKW_AT_SX: n->rt_s[0] = v; break;
        case PKW_AT_SY: n->rt_s[1] = v; break;
        case PKW_AT_BLUR: n->blur = v; break;
        case PKW_AT_VIS: n->vis = (uint8_t)v; break;
        case PKW_AT_SHX: n->rt_shear[0] = v; break;
        case PKW_AT_SHY: n->rt_shear[1] = v; break;
        default: break;
        }
    }
}

int pk_widget_hit(PkWidgetSys *ws, const char *name, float x, float y)
{
    PkWNode *n = pk_widget_find(ws, name);
    if (!n || n->aw <= 0 || n->ah <= 0) return 0;
    return x >= n->ax && x < n->ax + n->aw && y >= n->ay && y < n->ay + n->ah;
}

static int translate_node(PkWidgetSys *ws, PkWNode *n, const PkText *from, const PkText *to)
{
    int k = 0;
    char b[1024];
    if (n->kind == PKW_TEXT && n->text && n->text[0] && pk_text_translate(from, to, n->text, b, sizeof(b))) { pk_widget_set_text(ws, n, b); k = 1; }
    for (int i = 0; i < n->nkids; i++) k += translate_node(ws, n->kids[i], from, to);
    return k;
}

int pk_widget_translate(PkWidgetSys *ws, const PkText *from, const PkText *to)
{
    int k = ws->root ? translate_node(ws, ws->root, from, to) : 0;
    if (ws->root) pk_widget_layout(ws, ws->lay_w > 0.0f ? ws->lay_w : PK_W_LAYOUT_W, ws->lay_w > 0.0f ? ws->lay_h : PK_W_LAYOUT_H);
    return k;
}

void pk_widget_set_text(PkWidgetSys *ws, PkWNode *n, const char *utf8)
{
    if (!n) return;
    if (!utf8) utf8 = "";
    if (n->text && !strcmp(n->text, utf8)) return;
    size_t len = strlen(utf8) + 1;
    if (n->tbuf && (size_t)n->tcap >= len) memmove(n->tbuf, utf8, len);
    else {
        size_t cap = len * 2 < 32 ? 32 : len * 2;
        char *b = (char *)own(ws, malloc(cap));
        if (!b) { n->text = ""; return; }
        memcpy(b, utf8, len);
        n->tbuf = b;
        n->tcap = (int)cap;
    }
    n->text = n->tbuf;
}

PkWNode *pk_widget_new_box(PkWidgetSys *ws, const char *name, int kind, float w, float h)
{
    PkWNode *n = pk_widget_new_image(ws, name);
    if (!n) return NULL;
    n->kind = (uint8_t)kind;
    n->cls = kind == PKW_SIZEBOX ? "SizeBox" : "Overlay";
    n->brush.draw_as = 0;
    n->wo = w;
    n->ho = h;
    return n;
}

PkWNode *pk_widget_new_image(PkWidgetSys *ws, const char *name)
{
    PkWNode *n = (PkWNode *)own(ws, calloc(1, sizeof(PkWNode)));
    if (!n) return NULL;
    ws->nnodes++;
    n->kind = PKW_IMAGE;
    snprintf(n->name, sizeof(n->name), "%s", name);
    n->cls = "Image";
    n->opacity = 1.0f;
    n->rt_s[0] = n->rt_s[1] = 1.0f;
    n->rt_pivot[0] = n->rt_pivot[1] = 0.5f;
    memcpy(n->color, k_white, sizeof(k_white));
    memcpy(n->disabled_fg, k_white, sizeof(k_white));
    n->wo = n->ho = n->minw = n->minh = n->maxw = n->maxh = -1.0f;
    n->brush.draw_as = 3;
    n->brush.size[0] = n->brush.size[1] = 32.0f;
    memcpy(n->brush.tint, k_white, sizeof(k_white));
    n->off[2] = 100.0f;
    n->off[3] = 30.0f;
    return n;
}

void pk_widget_set_brush_texture(PkWidgetSys *ws, PkWNode *n, const char *game_path, float w, float h)
{
    if (!n) return;
    if (!game_path) n->brush.res = NULL;
    else if (!n->brush.res || strcmp(n->brush.res, game_path)) n->brush.res = intern(ws, game_path);
    n->brush.res_kind = game_path ? PKW_RES_TEXTURE : PKW_RES_NONE;
    n->brush.has_uv = 0;
    if (w > 0.0f && h > 0.0f) {   /* SetBrushFromTexture(bMatchSize = true) */
        n->brush.size[0] = w;
        n->brush.size[1] = h;
    }
}
