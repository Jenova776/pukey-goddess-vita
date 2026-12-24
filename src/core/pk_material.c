#include "pk_material.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_smesh.h"
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define MT_LOG pk_logf
#else
#define MT_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

/* le as propriedades de um valor struct */
static int read_struct(const PkSchema *s, const PkPropVal *v, PkPropVal *out, int max)
{
    if (!v || v->zero || v->p->type != PKP_STRUCT) return 0;
    int cnt = 0;
    const char *err = NULL;
    if (!pk_uprops_read(s, v->p->stype, v->data, v->data + v->size, out, max, &cnt, &err)) return -1;
    return cnt;
}

/* elemento i de um array de structs -> propriedades */
static int read_elem(const PkSchema *s, const PkPropVal *arr, const uint8_t *el, PkPropVal *out, int max)
{
    const PkSProp *kid = &arr->p->kids[0];
    const uint8_t *end = arr->data + arr->size;
    const uint8_t *e = pk_uprops_skip(s, kid, el, end);
    if (!e) return -1;
    int cnt = 0;
    const char *err = NULL;
    if (!pk_uprops_read(s, kid->stype, el, e, out, max, &cnt, &err)) return -1;
    return cnt;
}

/* ParameterInfo.Name */
static void param_name(const PkSchema *s, const PkZenPackage *z, const PkPropVal *pv, int n, char *out, size_t cap)
{
    PkPropVal info[8];
    out[0] = 0;
    int k = read_struct(s, pk_uprops_find(pv, n, "ParameterInfo"), info, 8);
    if (k > 0) pk_prop_name(pk_uprops_find(info, k, "Name"), z, out, cap);
}

int pk_mat_read_level(PkIoStore *ios, const PkSchema *s, const char *game_path, PkMatLevel *L)
{
    memset(L, 0, sizeof(*L));
    L->blend_mode = -1;
    L->two_sided = -1;
    char path[256];
    pk_game_path_to_ios(game_path, path, sizeof(path));
    int idx = pk_ios_find(ios, path);
    if (idx < 0) return -1;
    uint8_t *b;
    size_t n;
    if (pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) return -2;
    PkZenPackage z;
    if (pk_zen_parse(&z, b, n) != 0) { free(b); return -3; }
    int ret = -4;
    for (uint32_t e = 0; e < z.export_count; e++) {
        const PkZenExport *x = &z.exports[e];
        if (PK_ZEN_IMPORT_TYPE(x->class_index) != 1) continue;
        const char *cls = pk_schema_script_name(s, x->class_index);
        if (!cls || (strcmp(cls, "MaterialInstanceConstant") && strcmp(cls, "Material"))) continue;
        snprintf(L->cls, sizeof(L->cls), "%s", cls);
        int t = pk_schema_find(s, cls, 0);
        static PkPropVal vals[512];
        int cnt = 0;
        const char *err = NULL;
        const uint8_t *p = b + z.header_size + x->serial_offset;
        if (!pk_uprops_read(s, t, p, p + x->serial_size, vals, 512, &cnt, &err)) {
            MT_LOG("[MAT] %s: erro em %s", game_path, err ? err : "?");
            ret = -5;
            break;
        }
        const PkPropVal *par = pk_uprops_find(vals, cnt, "Parent");
        if (par) pk_zen_import_package(&z, pk_prop_i32(par), L->parent, sizeof(L->parent));

        const uint8_t *el[PK_MAT_MAX_PARAMS];
        PkPropVal pv[16];
        const PkPropVal *tp = pk_uprops_find(vals, cnt, "TextureParameterValues");
        int nt = pk_prop_array(s, tp, el, PK_MAT_MAX_PARAMS);
        for (int i = 0; i < nt && i < PK_MAT_MAX_PARAMS; i++) {
            int k = read_elem(s, tp, el[i], pv, 16);
            if (k < 0) continue;
            PkMatTexParam *T = &L->tex[L->ntex];
            param_name(s, &z, pv, k, T->name, sizeof(T->name));
            const PkPropVal *val = pk_uprops_find(pv, k, "ParameterValue");
            if (!val || pk_zen_import_package(&z, pk_prop_i32(val), T->tex, sizeof(T->tex)) != 0) T->tex[0] = 0;
            L->ntex++;
        }
        const PkPropVal *vp = pk_uprops_find(vals, cnt, "VectorParameterValues");
        int nv = pk_prop_array(s, vp, el, PK_MAT_MAX_PARAMS);
        for (int i = 0; i < nv && i < PK_MAT_MAX_PARAMS; i++) {
            int k = read_elem(s, vp, el[i], pv, 16);
            if (k < 0) continue;
            PkMatVecParam *V = &L->vec[L->nvec];
            param_name(s, &z, pv, k, V->name, sizeof(V->name));
            const PkPropVal *val = pk_uprops_find(pv, k, "ParameterValue");
            V->rgba[0] = V->rgba[1] = V->rgba[2] = V->rgba[3] = 0.0f;
            if (val && !val->zero && val->size >= 16) memcpy(V->rgba, val->data, 16);
            L->nvec++;
        }
        const PkPropVal *dp = pk_uprops_find(vals, cnt, "ReferencedDefaultTextures");
        int nd = pk_prop_array(s, dp, el, PK_MAT_MAX_PARAMS);
        for (int i = 0; i < nd && i < PK_MAT_MAX_PARAMS; i++) {
            int32_t oi = (int32_t)((uint32_t)el[i][0] | (uint32_t)el[i][1] << 8 | (uint32_t)el[i][2] << 16 | (uint32_t)el[i][3] << 24);
            if (oi < 0 && pk_zen_import_package(&z, oi, L->deftex[L->ndef], sizeof(L->deftex[0])) == 0) L->ndef++;
        }
        PkPropVal ov[32];
        int k = read_struct(s, pk_uprops_find(vals, cnt, "BasePropertyOverrides"), ov, 32);
        if (k > 0) {
            if (pk_prop_bool(pk_uprops_find(ov, k, "bOverride_BlendMode"))) L->blend_mode = pk_prop_i32(pk_uprops_find(ov, k, "BlendMode"));
            if (pk_prop_bool(pk_uprops_find(ov, k, "bOverride_TwoSided"))) L->two_sided = pk_prop_bool(pk_uprops_find(ov, k, "TwoSided"));
        }
        if (!strcmp(cls, "Material")) {
            const PkPropVal *bm = pk_uprops_find(vals, cnt, "BlendMode");
            L->blend_mode = bm ? pk_prop_i32(bm) : 0;
            L->two_sided = pk_prop_bool(pk_uprops_find(vals, cnt, "TwoSided"));
            const PkPropVal *sm = pk_uprops_find(vals, cnt, "ShadingModel");
            L->unlit = sm && (sm->zero || sm->data[0] == 0);
        }
        ret = 0;
        break;
    }
    pk_zen_free(&z);
    free(b);
    return ret;
}

static int strncasecmp_portable(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        int d = tolower((unsigned char)a[i]) - tolower((unsigned char)b[i]);
        if (d || !a[i]) return d;
    }
    return 0;
}

static int ci_contains(const char *h, const char *n)
{
    size_t ln = strlen(n);
    for (; *h; h++) {
        size_t i = 0;
        while (i < ln && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)n[i])) i++;
        if (i == ln) return 1;
    }
    return 0;
}

/* pontuacao de "parece cor base": maior e melhor, <=0 descarta */
static int base_score(const char *name)
{
    static const char *bad[] = { "normal", "rough", "mask", "metal", "spec", "ao", "height", "emiss", "orm", "opacity",
                                 "reflection", "noise", "detail" };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        if (ci_contains(name, bad[i])) return 0;
    if (ci_contains(name, "base") || ci_contains(name, "albedo") || ci_contains(name, "diffuse")) return 3;
    if (ci_contains(name, "color")) return 2;
    if (ci_contains(name, "tex")) return 1;
    return 0;
}

/* nome do arquivo da textura (fallback das texturas das expressoes do Material) */
static int file_score(const char *path)
{
    const char *f = strrchr(path, '/');
    f = f ? f + 1 : path;
    static const char *bad[] = { "normal", "rough", "mask", "metal", "spec", "_ao", "height", "emiss", "orm", "opacity",
                                 "reflection", "noise", "detail", "_n", "_r", "_m", "_h", "_e", "_a", "_orm", "_mra", "_arm" };
    size_t l = strlen(f);
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        size_t lb = strlen(bad[i]);
        if (bad[i][0] == '_' && lb <= 4) {   /* sufixo */
            if (l >= lb && !strncasecmp_portable(f + l - lb, bad[i], lb)) return 0;
        } else if (ci_contains(f, bad[i])) return 0;
    }
    if (ci_contains(f, "basecolor") || ci_contains(f, "albedo") || ci_contains(f, "diffuse")) return 3;
    if (l >= 2 && (!strncasecmp_portable(f + l - 2, "_c", 2) || !strncasecmp_portable(f + l - 2, "_d", 2))) return 3;
    if (ci_contains(f, "color") || ci_contains(f, "_bc")) return 2;
    return 1;
}

int pk_mat_resolve(PkIoStore *ios, const PkSchema *s, const char *game_path, PkMaterial *M)
{
    memset(M, 0, sizeof(*M));
    M->tint[0] = M->tint[1] = M->tint[2] = M->tint[3] = 1.0f;
    M->blend_mode = -1;
    M->two_sided = -1;
    int best = 0, fbest = 0, have_tint = 0;
    char fallback[160] = "";
    char tex_param[48] = "";
    char cur[256];
    snprintf(cur, sizeof(cur), "%s", game_path);
    char *bar = strchr(cur, '|');
    if (bar) {
        *bar = 0;
        snprintf(M->base_tex, sizeof(M->base_tex), "%s", bar + 1);
        best = 1000;
    }
    static PkMatLevel L;
    int depth = 0;
    for (; depth < 8 && cur[0]; depth++) {
        if (pk_mat_read_level(ios, s, cur, &L) != 0) break;
        snprintf(M->root, sizeof(M->root), "%.159s", cur);
        for (int i = 0; i < L.ntex; i++) {
            int sc = base_score(L.tex[i].name);
            if (sc > best && L.tex[i].tex[0]) {
                best = sc;
                snprintf(M->base_tex, sizeof(M->base_tex), "%s", L.tex[i].tex);
                snprintf(tex_param, sizeof(tex_param), "%s", L.tex[i].name);
            }
        }
        if (!best)
            for (int i = 0; i < L.ndef; i++) {
                int sc = file_score(L.deftex[i]);
                if (sc > fbest) { fbest = sc; snprintf(fallback, sizeof(fallback), "%s", L.deftex[i]); }
            }
        if (M->blend_mode < 0) M->blend_mode = L.blend_mode;
        if (M->two_sided < 0) M->two_sided = L.two_sided;
        M->unlit = L.unlit;
        for (int i = 0; i < L.nvec; i++)
            if (!strcmp(L.vec[i].name, "Emissive Color") && !M->emissive_color)
                M->emissive_color = (L.vec[i].rgba[0] + L.vec[i].rgba[1] + L.vec[i].rgba[2]) / 3.0f >= 0.05f;
        for (int i = 0; i < L.nvec && !M->has_emissive; i++)
            if (!strcmp(L.vec[i].name, "Param")) { memcpy(M->emissive, L.vec[i].rgba, 12); M->has_emissive = 1; }
        snprintf(cur, sizeof(cur), "%s", L.parent);
    }
    if (!M->base_tex[0] && fallback[0]) snprintf(M->base_tex, sizeof(M->base_tex), "%s", fallback);
    /* tint: "<param> Tint" ou um vetor de cor (o filho manda, por isso uma segunda passada do topo) */
    snprintf(cur, sizeof(cur), "%s", game_path);
    if ((bar = strchr(cur, '|')) != NULL) *bar = 0;
    for (int d = 0; d < depth && cur[0] && !have_tint; d++) {
        if (pk_mat_read_level(ios, s, cur, &L) != 0) break;
        for (int i = 0; i < L.nvec && !have_tint; i++) {
            const char *nm = L.vec[i].name;
            int ok = ci_contains(nm, "tint") && (!tex_param[0] || !strncmp(nm, tex_param, strlen(tex_param)) || !M->base_tex[0]);
            if (!M->base_tex[0] && (ci_contains(nm, "base") || !strcmp(nm, "Color"))) ok = 1;
            if (ok) { memcpy(M->tint, L.vec[i].rgba, 16); have_tint = 1; }
        }
        snprintf(cur, sizeof(cur), "%s", L.parent);
    }
    size_t rl = strlen(M->root);
    if (rl < 12 || strcmp(M->root + rl - 12, "/bottlelight")) M->has_emissive = 0;
    if (M->blend_mode < 0) M->blend_mode = 0;
    if (M->two_sided < 0) M->two_sided = 0;
    return depth > 0 ? 0 : -1;
}
