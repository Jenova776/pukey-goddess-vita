/* ChooserTable: ver pk_chooser.h. */
#include "pk_chooser.h"

#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_smesh.h"   /* pk_game_path_to_ios */
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define CT_LOG pk_logf
#else
#define CT_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

static int32_t rd32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }

static const char *zname(const PkZenPackage *z, const uint8_t *p)
{
    uint32_t i = (uint32_t)rd32(p);
    return i < z->name_count ? z->names[i] : "";
}

/* InstancedStruct (i32 FPackageIndex do struct, i32 tamanho, dados) -> nome do struct e propriedades */
typedef struct {
    const char    *sname;
    const uint8_t *data, *end;
    PkPropVal      v[16];
    int            n;
} Inst;

static const uint8_t *inst_read(const PkSchema *s, const PkZenPackage *z, const uint8_t *p, const uint8_t *end, Inst *o)
{
    memset(o, 0, sizeof(*o));
    if (p + 8 > end) return NULL;
    int32_t si = rd32(p), sz = rd32(p + 4);
    if (sz < 0 || sz > end - p - 8) return NULL;
    o->data = p + 8;
    o->end = p + 8 + sz;
    if (si < 0 && (uint32_t)(-si - 1) < z->import_count) o->sname = pk_schema_script_name(s, z->imports[-si - 1]);
    if (o->sname && sz > 0) {
        int st = pk_schema_find(s, o->sname, 1);
        const char *err = NULL;
        if (st < 0 || !pk_uprops_read(s, st, o->data, o->end, o->v, 16, &o->n, &err)) {
            CT_LOG("[CHOOSER] %s ilegivel: %s", o->sname, err ? err : "sem schema");
            o->n = 0;
        }
    }
    return o->end;
}

static void res_read(const PkSchema *s, const PkZenPackage *z, const uint8_t *p, const uint8_t *end, PkChooserRes *r)
{
    Inst in;
    r->path[0] = 0;
    r->nested = -1;
    if (!inst_read(s, z, p, end, &in) || !in.sname) return;
    const PkPropVal *a;
    if (!strcmp(in.sname, "AssetChooser") && (a = pk_uprops_find(in.v, in.n, "Asset"))) {
        if (pk_zen_import_package(z, pk_prop_i32(a), r->path, sizeof(r->path)) != 0) r->path[0] = 0;
    } else if (!strcmp(in.sname, "SoftAssetChooser") && (a = pk_uprops_find(in.v, in.n, "Asset")) && !a->zero && a->size >= 8) {
        snprintf(r->path, sizeof(r->path), "%s", zname(z, a->data));
    } else if (!strcmp(in.sname, "NestedChooser") && (a = pk_uprops_find(in.v, in.n, "Chooser"))) {
        int32_t e = pk_prop_i32(a);
        r->nested = e > 0 ? e - 1 : -1;   /* export; vira indice de tabela depois */
    } else {
        CT_LOG("[UNIMPLEMENTED] ChooserTable: resultado %s", in.sname);
    }
}

/* InputValue {Binding {PropertyBindingChain, ContextIndex}} -> ultimo nome da cadeia e contexto */
static void binding_read(const PkSchema *s, const PkZenPackage *z, const PkPropVal *iv, PkChooserCol *col)
{
    Inst in;
    col->ctx = 0;
    col->prop[0] = 0;
    if (!iv || iv->zero || !inst_read(s, z, iv->data, iv->data + iv->size, &in)) return;
    const PkPropVal *b = pk_uprops_find(in.v, in.n, "Binding");
    if (!b || b->zero || b->p->stype < 0) return;
    PkPropVal bv[8];
    int bn = 0;
    const char *err = NULL;
    if (!pk_uprops_read(s, b->p->stype, b->data, b->data + b->size, bv, 8, &bn, &err)) return;
    const PkPropVal *ch = pk_uprops_find(bv, bn, "PropertyBindingChain"), *ci = pk_uprops_find(bv, bn, "ContextIndex");
    col->ctx = (int8_t)(ci ? pk_prop_i32(ci) : 0);
    if (ch && !ch->zero && ch->size >= 4) {
        int32_t n = rd32(ch->data);
        if (n > 0 && (uint32_t)(4 + 8 * n) <= ch->size) snprintf(col->prop, sizeof(col->prop), "%s", zname(z, ch->data + 4 + 8 * (n - 1)));
    }
}

static int col_read(const PkSchema *s, const PkZenPackage *z, const uint8_t *p, const uint8_t *end, PkChooserCol *col)
{
    Inst in;
    memset(col, 0, sizeof(*col));
    col->type = PKCH_COL_OTHER;
    if (!inst_read(s, z, p, end, &in) || !in.sname) return -1;
    const char *rows_name = "RowValues";
    if (!strcmp(in.sname, "GameplayTagColumn")) col->type = PKCH_COL_TAG;
    else if (!strcmp(in.sname, "FloatRangeColumn")) col->type = PKCH_COL_FLOAT_RANGE;
    else if (!strcmp(in.sname, "BoolColumn")) { col->type = PKCH_COL_BOOL; rows_name = "RowValuesWithAny"; }
    else if (!strcmp(in.sname, "OutputFloatColumn")) col->type = PKCH_COL_OUT_FLOAT;
    else { CT_LOG("[UNIMPLEMENTED] ChooserTable: coluna %s (ignorada)", in.sname); return 0; }
    binding_read(s, z, pk_uprops_find(in.v, in.n, "InputValue"), col);
    const PkPropVal *x;
    if (col->type == PKCH_COL_TAG) {
        col->match_all = (x = pk_uprops_find(in.v, in.n, "TagMatchType")) && !x->zero ? x->data[0] : 0;
        col->dir = (x = pk_uprops_find(in.v, in.n, "TagMatchDirection")) && !x->zero ? x->data[0] : 0;
        col->exact = (x = pk_uprops_find(in.v, in.n, "bMatchExact")) ? (uint8_t)pk_prop_bool(x) : 0;
        col->invert = (x = pk_uprops_find(in.v, in.n, "bInvertMatchingLogic")) ? (uint8_t)pk_prop_bool(x) : 0;
    }
    const PkPropVal *rv = pk_uprops_find(in.v, in.n, rows_name);
    if (!rv || rv->zero || rv->size < 4) return 0;
    const uint8_t *q = rv->data + 4, *qe = rv->data + rv->size;
    int32_t n = rd32(rv->data);
    if (n <= 0 || n > 4096) return 0;
    col->nrows = n;
    switch (col->type) {
    case PKCH_COL_TAG:
        col->tags = (char **)calloc((size_t)n, sizeof(char *));
        for (int32_t i = 0; i < n && q && q + 4 <= qe; i++) {
            int32_t k = rd32(q);
            q += 4;
            if (k < 0 || (int64_t)k * 8 > qe - q) { q = NULL; break; }
            size_t len = 1;
            for (int32_t j = 0; j < k; j++) len += strlen(zname(z, q + 8 * j)) + 1;
            char *t = (char *)malloc(len);
            t[0] = 0;
            for (int32_t j = 0; j < k; j++) { strcat(t, zname(z, q + 8 * j)); if (j + 1 < k) strcat(t, "\n"); }
            col->tags[i] = t;
            q += 8 * k;
        }
        break;
    case PKCH_COL_FLOAT_RANGE: {
        col->fmin = (float *)calloc((size_t)n, sizeof(float));
        col->fmax = (float *)calloc((size_t)n, sizeof(float));
        int st = rv->p->nkids ? rv->p->kids[0].stype : -1;
        for (int32_t i = 0; i < n && q; i++) {
            PkPropVal v[8];
            int c = 0;
            const char *err = NULL;
            q = st >= 0 ? pk_uprops_read(s, st, q, qe, v, 8, &c, &err) : NULL;
            if (!q) break;
            const PkPropVal *mn = pk_uprops_find(v, c, "Min"), *mx = pk_uprops_find(v, c, "Max");
            const PkPropVal *nmn = pk_uprops_find(v, c, "bNoMin"), *nmx = pk_uprops_find(v, c, "bNoMax");
            col->fmin[i] = nmn && pk_prop_bool(nmn) ? -FLT_MAX : (mn ? pk_prop_f32(mn) : 0.0f);
            col->fmax[i] = nmx && pk_prop_bool(nmx) ? FLT_MAX : (mx ? pk_prop_f32(mx) : 0.0f);
        }
        break;
    }
    case PKCH_COL_BOOL:
        col->bval = (uint8_t *)calloc((size_t)n, 1);
        for (int32_t i = 0; i < n && q + 8 <= qe; i++, q += 8) {
            const char *v = zname(z, q);
            col->bval[i] = strstr(v, "MatchTrue") ? 2 : strstr(v, "MatchFalse") ? 1 : 0;
        }
        break;
    case PKCH_COL_OUT_FLOAT:
        col->out = (double *)calloc((size_t)n, sizeof(double));
        for (int32_t i = 0; i < n && q + 8 <= qe; i++, q += 8) memcpy(&col->out[i], q, 8);
        break;
    default: break;
    }
    if (!q) CT_LOG("[CHOOSER] coluna %s: linhas ilegiveis", in.sname);
    return 0;
}

int pk_chooser_load(PkChooser *c, const PkSchema *s, PkIoStore *ios, const char *game_path)
{
    memset(c, 0, sizeof(*c));
    snprintf(c->path, sizeof(c->path), "%s", game_path);
    char ip[320];
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    int idx = pk_ios_find(ios, ip);
    uint8_t *b = NULL;
    size_t n = 0;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) {
        CT_LOG("[CHOOSER] nao encontrado: %s", ip);
        return -1;
    }
    PkZenPackage z;
    if (pk_zen_parse(&z, b, n) != 0) { free(b); return -2; }
    int *map = (int *)malloc(sizeof(int) * (z.export_count + 1));
    c->t = (PkChooserTable *)calloc(z.export_count + 1, sizeof(PkChooserTable));
    int ct = pk_schema_find(s, "ChooserTable", 0);
    static PkPropVal v[16];
    for (uint32_t e = 0; e < z.export_count; e++) {
        map[e] = -1;
        const PkZenExport *x = &z.exports[e];
        const char *cls = pk_schema_script_name(s, x->class_index);
        if (!cls || strcmp(cls, "ChooserTable") || ct < 0) continue;
        const uint8_t *p = b + z.header_size + x->serial_offset, *pe = p + x->serial_size;
        int cnt = 0;
        const char *err = NULL;
        if (!pk_uprops_read(s, ct, p, pe, v, 16, &cnt, &err)) { CT_LOG("[CHOOSER] export %u ilegivel: %s", e, err ? err : "?"); continue; }
        PkChooserTable *t = &c->t[c->nt];
        map[e] = c->nt++;
        snprintf(t->name, sizeof(t->name), "%s", x->name < z.name_count ? z.names[x->name] : "?");
        t->fallback.nested = -1;
        const PkPropVal *f = pk_uprops_find(v, cnt, "FallbackResult");
        if (f && !f->zero) res_read(s, &z, f->data, f->data + f->size, &t->fallback);
        const PkPropVal *r = pk_uprops_find(v, cnt, "CookedResults");
        if (r && !r->zero && r->size >= 4) {
            int32_t k = rd32(r->data);
            const uint8_t *q = r->data + 4, *qe = r->data + r->size;
            if (k > 0 && k < 4096) {
                t->res = (PkChooserRes *)calloc((size_t)k, sizeof(PkChooserRes));
                for (int32_t i = 0; i < k && q && q + 8 <= qe; i++) {
                    int32_t sz = rd32(q + 4);
                    res_read(s, &z, q, qe, &t->res[i]);
                    t->nres++;
                    q += 8 + (sz > 0 ? sz : 0);
                }
            }
        }
        const PkPropVal *cs = pk_uprops_find(v, cnt, "ColumnsStructs");
        if (cs && !cs->zero && cs->size >= 4) {
            int32_t k = rd32(cs->data);
            const uint8_t *q = cs->data + 4, *qe = cs->data + cs->size;
            if (k > 0 && k < 64) {
                t->cols = (PkChooserCol *)calloc((size_t)k, sizeof(PkChooserCol));
                for (int32_t i = 0; i < k && q + 8 <= qe; i++) {
                    int32_t sz = rd32(q + 4);
                    col_read(s, &z, q, qe, &t->cols[t->ncols++]);
                    q += 8 + (sz > 0 ? sz : 0);
                }
            }
        }
    }
    /* aninhadas: export -> indice de tabela */
    for (int i = 0; i < c->nt; i++) {
        PkChooserTable *t = &c->t[i];
        for (int j = 0; j < t->nres; j++)
            if (t->res[j].nested >= 0) t->res[j].nested = (uint32_t)t->res[j].nested < z.export_count ? map[t->res[j].nested] : -1;
        if (t->fallback.nested >= 0) t->fallback.nested = (uint32_t)t->fallback.nested < z.export_count ? map[t->fallback.nested] : -1;
    }
    free(map);
    pk_zen_free(&z);
    free(b);
    CT_LOG("[CHOOSER] %s: %d tabelas", game_path, c->nt);
    return c->nt > 0 ? 0 : -3;
}

void pk_chooser_free(PkChooser *c)
{
    for (int i = 0; i < c->nt; i++) {
        PkChooserTable *t = &c->t[i];
        for (int j = 0; j < t->ncols; j++) {
            PkChooserCol *col = &t->cols[j];
            for (int r = 0; col->tags && r < col->nrows; r++) free(col->tags[r]);
            free(col->tags);
            free(col->fmin);
            free(col->fmax);
            free(col->bval);
            free(col->out);
        }
        free(t->cols);
        free(t->res);
    }
    free(c->t);
    memset(c, 0, sizeof(*c));
}

/* FGameplayTagContainer::HasTag: igual ou (nao exato) 'q' e pai de uma tag do conjunto */
static int set_has(const char *set, const char *q, int exact)
{
    size_t ql = strlen(q);
    for (const char *p = set; p && *p;) {
        const char *e = strchr(p, '\n');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        if (l == ql && !strncmp(p, q, ql)) return 1;
        if (!exact && l > ql && !strncmp(p, q, ql) && p[ql] == '.') return 1;
        p = e ? e + 1 : NULL;
    }
    return 0;
}

/* Entrada com uma tag so (PlayFamAnim por tag). dir 0: as tags da linha no contexto; 1: o contexto nas tags da linha.
 * Any (0) / All (1) sobre o conjunto consultado; linha vazia passa. */
static int tag_match(const PkChooserCol *col, const char *row, const char *in)
{
    if (!row || !row[0]) return 1;
    int r;
    if (col->dir == 1) {
        r = in && in[0] && set_has(row, in, col->exact);
    } else {
        int any = 0, all = 1;
        for (const char *p = row; p && *p;) {
            const char *e = strchr(p, '\n');
            char one[128];
            size_t l = e ? (size_t)(e - p) : strlen(p);
            snprintf(one, sizeof(one), "%.*s", (int)(l < 127 ? l : 127), p);
            int h = in && in[0] && set_has(in, one, col->exact);
            any |= h;
            all &= h;
            p = e ? e + 1 : NULL;
        }
        r = col->match_all ? all : any;
    }
    return col->invert ? !r : r;
}

static const char *eval_table(const PkChooser *c, int ti, const PkChooserCtx *ctx, int depth)
{
    if (ti < 0 || ti >= c->nt || depth > 8) return NULL;
    const PkChooserTable *t = &c->t[ti];
    for (int r = 0; r < t->nres; r++) {
        int ok = 1;
        for (int k = 0; k < t->ncols && ok; k++) {
            const PkChooserCol *col = &t->cols[k];
            if (r >= col->nrows) continue;
            double v = 0.0;
            switch (col->type) {
            case PKCH_COL_TAG: ok = tag_match(col, col->tags ? col->tags[r] : NULL, ctx->tag); break;
            case PKCH_COL_FLOAT_RANGE:
                if (!ctx->get || ctx->get(ctx->user, col->ctx, col->prop, &v) != 0) {
                    CT_LOG("[UNIMPLEMENTED] ChooserTable: contexto %d.%s sem valor (0)", col->ctx, col->prop);
                    v = 0.0;
                }
                ok = v >= col->fmin[r] && v <= col->fmax[r];
                break;
            case PKCH_COL_BOOL:
                if (col->bval[r] == 0) break;
                if (!ctx->get || ctx->get(ctx->user, col->ctx, col->prop, &v) != 0) {
                    CT_LOG("[UNIMPLEMENTED] ChooserTable: contexto %d.%s sem valor (falso)", col->ctx, col->prop);
                    v = 0.0;
                }
                ok = (col->bval[r] == 2) == (v != 0.0);
                break;
            default: break;
            }
        }
        if (!ok) continue;
        const char *res = t->res[r].nested >= 0 ? eval_table(c, t->res[r].nested, ctx, depth + 1)
                                               : (t->res[r].path[0] ? t->res[r].path : NULL);
        if (!res) continue;
        for (int k = 0; k < t->ncols; k++) {
            const PkChooserCol *col = &t->cols[k];
            if (col->type == PKCH_COL_OUT_FLOAT && r < col->nrows && ctx->set) ctx->set(ctx->user, col->ctx, col->prop, col->out[r]);
        }
        return res;
    }
    if (t->fallback.nested >= 0) return eval_table(c, t->fallback.nested, ctx, depth + 1);
    return t->fallback.path[0] ? t->fallback.path : NULL;
}

const char *pk_chooser_eval(const PkChooser *c, const PkChooserCtx *ctx)
{
    return eval_table(c, 0, ctx, 0);
}
