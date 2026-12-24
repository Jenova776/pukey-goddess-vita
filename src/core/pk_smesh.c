#include "pk_smesh.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __vita__
#include "pk_log.h"
#define SM_LOG pk_logf
#else
#define SM_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

typedef struct {
    const uint8_t *p, *end;
    int            bad;
} Rd;

static int need(Rd *r, size_t n)
{
    if (r->bad || (size_t)(r->end - r->p) < n) { r->bad = 1; return 0; }
    return 1;
}
static uint32_t ru32(Rd *r)
{
    if (!need(r, 4)) return 0;
    uint32_t v = (uint32_t)r->p[0] | (uint32_t)r->p[1] << 8 | (uint32_t)r->p[2] << 16 | (uint32_t)r->p[3] << 24;
    r->p += 4;
    return v;
}
static int32_t ri32(Rd *r) { return (int32_t)ru32(r); }
static void skip(Rd *r, size_t n) { if (need(r, n)) r->p += n; }
static double rf64(Rd *r)
{
    double d = 0;
    if (need(r, 8)) { memcpy(&d, r->p, 8); r->p += 8; }
    return d;
}

/* bulk: i32 tamanho do elemento, i32 contagem, dados */
static const uint8_t *bulk(Rd *r, int32_t *elsize, int32_t *count)
{
    *elsize = ri32(r);
    *count = ri32(r);
    if (r->bad || *elsize < 0 || *count < 0) { r->bad = 1; return NULL; }
    size_t n = (size_t)*elsize * (size_t)*count;
    if (!need(r, n)) return NULL;
    const uint8_t *d = r->p;
    r->p += n;
    return d;
}

static void skip_index_buffer(Rd *r)
{
    int32_t el, n;
    ri32(r);           /* is32 */
    bulk(r, &el, &n);
    ri32(r);           /* bShouldExpandTo32Bit */
}

static float half_to_float(uint16_t h)
{
    uint32_t s = (uint32_t)(h >> 15) << 31, e = (h >> 10) & 0x1F, m = h & 0x3FF, f;
    if (e == 0) {
        if (m == 0) f = s;
        else {   /* subnormal */
            e = 113;
            while (!(m & 0x400)) { m <<= 1; e--; }
            f = s | e << 23 | (m & 0x3FF) << 13;
        }
    } else if (e == 31) f = s | 0x7F800000u | m << 13;
    else f = s | (e + 112) << 23 | m << 13;
    float out;
    memcpy(&out, &f, 4);
    return out;
}

void pk_game_path_to_ios(const char *gp, char *out, size_t cap)
{
    if (!strncmp(gp, "/Game/", 6)) snprintf(out, cap, "PUKEY_GODDESS_SHOT_TRICK/Content/%s.uasset", gp + 6);
    else if (!strncmp(gp, "/Engine/", 8)) snprintf(out, cap, "Engine/Content/%s.uasset", gp + 8);
    else if (gp[0] == '/') {   /* /<Plugin>/X -> Plugins/<Plugin>/Content/X (ex. /UINavigation/...) */
        const char *sl = strchr(gp + 1, '/');
        if (sl) snprintf(out, cap, "PUKEY_GODDESS_SHOT_TRICK/Plugins/%.*s/Content/%s.uasset", (int)(sl - gp - 1), gp + 1, sl + 1);
        else snprintf(out, cap, "%s.uasset", gp + 1);
    } else snprintf(out, cap, "%s.uasset", gp);
}

/* StaticMaterials[i].MaterialInterface -> pacote importado */
static void read_materials(const PkSchema *s, const PkZenPackage *pkg, const PkPropVal *v, PkMeshData *m)
{
    static const uint8_t *el[PK_SMESH_MAX_MATS + 1];
    int n = pk_prop_array(s, v, el, PK_SMESH_MAX_MATS + 1);
    if (n < 0) { SM_LOG("[MESH] StaticMaterials ilegivel (%d)", n); return; }
    if (n > PK_SMESH_MAX_MATS) { SM_LOG("[MESH] %d materiais, so %d usados", n, PK_SMESH_MAX_MATS); n = PK_SMESH_MAX_MATS; }
    const PkSProp *kid = &v->p->kids[0];
    for (int i = 0; i < n; i++) {
        const uint8_t *end = v->data + v->size;
        const uint8_t *e = pk_uprops_skip(s, kid, el[i], end);
        PkPropVal pv[16];
        int cnt = 0;
        const char *err = NULL;
        m->mats[i][0] = 0;
        if (e && pk_uprops_read(s, kid->stype, el[i], e, pv, 16, &cnt, &err)) {
            const PkPropVal *mi = pk_uprops_find(pv, cnt, "MaterialInterface");
            if (mi) pk_zen_import_package(pkg, pk_prop_i32(mi), m->mats[i], sizeof(m->mats[i]));
        }
    }
    m->nmats = n;
}

int pk_smesh_parse(const PkSchema *s, const PkZenPackage *pkg, uint32_t ei, PkMeshData *m)
{
    memset(m, 0, sizeof(*m));
    if (ei >= pkg->export_count) return -1;
    int t = pk_schema_find(s, "StaticMesh", 0);
    if (t < 0) return -2;
    const uint8_t *start = pkg->data + pkg->header_size + pkg->exports[ei].serial_offset;
    const uint8_t *end = start + pkg->exports[ei].serial_size;
    if (end > pkg->data + pkg->size) return -3;

    static PkPropVal vals[256];
    int cnt;
    const char *err = NULL;
    const uint8_t *q = pk_uprops_read(s, t, start, end, vals, 256, &cnt, &err);
    if (!q) { SM_LOG("[MESH] propriedades: erro em %s", err ? err : "?"); return -4; }
    const PkPropVal *sm = pk_uprops_find(vals, cnt, "StaticMaterials");
    if (sm) read_materials(s, pkg, sm, m);

    Rd r = { q, end, 0 };
    if (ri32(&r)) skip(&r, 16);       /* bHasGuid + guid */
    skip(&r, 2);                      /* strip flags */
    ri32(&r);                         /* bCooked */
    ri32(&r); ri32(&r);               /* BodySetup, NavCollision */
    skip(&r, 16);                     /* LightingGuid */
    int32_t nsock = ri32(&r);
    if (nsock < 0) return -5;
    skip(&r, (size_t)nsock * 4);
    int32_t nlod = ri32(&r);
    if (r.bad || nlod <= 0 || nlod > 16) return -6;

    for (int li = 0; li < nlod; li++) {
        if (!need(&r, 2)) return -7;
        uint8_t gs = r.p[0];
        r.p += 2;
        int32_t ns = ri32(&r);
        if (r.bad || ns < 0 || ns > 256) return -8;
        PkMeshSection *secs = calloc((size_t)(ns ? ns : 1), sizeof(*secs));
        for (int i = 0; i < ns; i++) {
            secs[i].material = ri32(&r);
            secs[i].first_index = ri32(&r);
            secs[i].num_tris = ri32(&r);
            secs[i].min_vertex = ri32(&r);
            secs[i].max_vertex = ri32(&r);
            skip(&r, 20);   /* bEnableCollision, bCastShadow, bForceOpaque, bVisibleInRayTracing, bAffectDistanceFieldLighting */
        }
        float bounds[7];
        for (int i = 0; i < 7; i++) bounds[i] = (float)rf64(&r);
        skip(&r, 4);                  /* MaxDeviation */
        int cooked_out = ri32(&r);
        int inlined = ri32(&r);
        if (r.bad) { free(secs); return -9; }
        if ((gs & 2) || cooked_out) { free(secs); continue; }   /* LOD abaixo do MinLOD: sem buffers */
        ri32(&r);                     /* bHasRayTracingGeometry */
        if (!inlined) {
            free(secs);
            SM_LOG("[UNIMPLEMENTED] mesh: LOD %d em bulk data (streaming)", li);
            return -10;
        }
        uint8_t bcs = need(&r, 2) ? r.p[1] : 0;
        skip(&r, 2);
        /* posicoes */
        int32_t el, n;
        ri32(&r); ri32(&r);           /* stride, nverts */
        const uint8_t *pos = bulk(&r, &el, &n);
        if (!pos || el != 12) { free(secs); return -11; }
        uint32_t nv = (uint32_t)n;
        /* vertex buffer: tangentes + UVs */
        skip(&r, 2);
        int32_t ntc = ri32(&r);
        int32_t nv2 = ri32(&r);
        int full_uv = ri32(&r), high_tan = ri32(&r);
        const uint8_t *tan = bulk(&r, &el, &n);
        if (!tan || (uint32_t)nv2 != nv || el * n != (int32_t)nv * (high_tan ? 16 : 8)) { free(secs); return -12; }
        const uint8_t *uv = bulk(&r, &el, &n);
        if (!uv || ntc < 1 || (size_t)el * (size_t)n < (size_t)nv * (size_t)ntc * (full_uv ? 8 : 4)) { free(secs); return -13; }
        /* cores */
        skip(&r, 2);
        ri32(&r);
        int32_t cn = ri32(&r);
        if (cn > 0) bulk(&r, &el, &n);
        /* indices */
        int is32 = ri32(&r);
        const uint8_t *idx = bulk(&r, &el, &n);
        ri32(&r);
        if (!idx || r.bad) { free(secs); return -14; }
        size_t ibytes = (size_t)el * (size_t)n;
        /* o resto (indices reversos/depth-only, ray tracing, samplers) nao e usado: validacao leve */
        if (!(bcs & 4)) skip_index_buffer(&r);
        skip_index_buffer(&r);
        if (!(bcs & 4)) skip_index_buffer(&r);
        if (!(gs & 1)) skip_index_buffer(&r);
        if (!(bcs & 8)) SM_LOG("[UNIMPLEMENTED] mesh: ray tracing geometry (ignorado, e o ultimo bloco lido)");
        else if (r.bad) { free(secs); return -15; }

        m->lod = li;
        m->nverts = nv;
        m->is32 = is32 ? 1 : 0;
        m->nindices = (uint32_t)(ibytes / (is32 ? 4 : 2));
        m->nsections = ns;
        m->sections = secs;
        memcpy(m->bounds, bounds, sizeof(bounds));
        m->pos = malloc((size_t)nv * 12);
        m->uv = malloc((size_t)nv * 8);
        m->normal = malloc((size_t)nv * 4);
        m->indices = malloc(ibytes ? ibytes : 4);
        if (!m->pos || !m->uv || !m->normal || !m->indices) { pk_smesh_free(m); return -16; }
        memcpy(m->pos, pos, (size_t)nv * 12);
        memcpy(m->indices, idx, ibytes);
        size_t uvstride = (size_t)ntc * (full_uv ? 8 : 4);
        for (uint32_t v = 0; v < nv; v++) {
            const uint8_t *u = uv + v * uvstride;
            if (full_uv) memcpy(&m->uv[v * 2], u, 8);
            else {
                m->uv[v * 2] = half_to_float((uint16_t)(u[0] | u[1] << 8));
                m->uv[v * 2 + 1] = half_to_float((uint16_t)(u[2] | u[3] << 8));
            }
            if (high_tan) {
                const uint8_t *tz = tan + v * 16 + 8;
                for (int k = 0; k < 4; k++) m->normal[v * 4 + k] = (int8_t)((int16_t)(tz[k * 2] | tz[k * 2 + 1] << 8) >> 8);
            } else {
                memcpy(&m->normal[v * 4], tan + v * 8 + 4, 4);
            }
        }
        /* indices fora do intervalo = parse errado */
        uint32_t maxi = 0;
        for (uint32_t i = 0; i < m->nindices; i++) {
            uint32_t x = is32 ? ((const uint32_t *)m->indices)[i] : ((const uint16_t *)m->indices)[i];
            if (x > maxi) maxi = x;
        }
        if (m->nindices && maxi >= nv) { SM_LOG("[MESH] indice %u >= %u vertices", maxi, nv); pk_smesh_free(m); return -17; }
        return 0;
    }
    SM_LOG("[MESH] nenhum LOD com buffers");
    return -18;
}

int pk_smesh_parse_pkg(const PkSchema *s, const PkZenPackage *pkg, PkMeshData *out)
{
    for (uint32_t e = 0; e < pkg->export_count; e++) {
        if (PK_ZEN_IMPORT_TYPE(pkg->exports[e].class_index) != 1) continue;
        const char *cls = pk_schema_script_name(s, pkg->exports[e].class_index);
        if (cls && !strcmp(cls, "StaticMesh")) return pk_smesh_parse(s, pkg, e, out);
    }
    memset(out, 0, sizeof(*out));
    return -100;
}

void pk_smesh_free(PkMeshData *m)
{
    free(m->pos);
    free(m->uv);
    free(m->normal);
    free(m->indices);
    free(m->sections);
    memset(m, 0, sizeof(*m));
}
