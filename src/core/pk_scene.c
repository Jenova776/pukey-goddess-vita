#include "pk_scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_bpclass.h"
#include "pk_smesh.h"
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define SC_LOG pk_logf
#else
#define SC_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

void pk_mat4_mul(const float a[16], const float b[16], float o[16])
{
    float r[16];
    for (int c = 0; c < 4; c++)
        for (int l = 0; l < 4; l++)
            r[c * 4 + l] = a[0 * 4 + l] * b[c * 4 + 0] + a[1 * 4 + l] * b[c * 4 + 1] + a[2 * 4 + l] * b[c * 4 + 2] +
                           a[3 * 4 + l] * b[c * 4 + 3];
    memcpy(o, r, sizeof(r));
}

void pk_ue_transform(const float loc[3], const float rot[3], const float sc[3], float m[16])
{
    const float d = 3.14159265358979f / 180.0f;
    float sp = sinf(rot[0] * d), cp = cosf(rot[0] * d);
    float sy = sinf(rot[1] * d), cy = cosf(rot[1] * d);
    float sr = sinf(rot[2] * d), cr = cosf(rot[2] * d);
    float X[3] = { cp * cy, cp * sy, sp };
    float Y[3] = { sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp };
    float Z[3] = { -(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp };
    for (int k = 0; k < 3; k++) {
        m[0 + k] = X[k] * sc[0];
        m[4 + k] = Y[k] * sc[1];
        m[8 + k] = Z[k] * sc[2];
        m[12 + k] = loc[k];
    }
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
}

void pk_ue_rotator(const float m[16], float rot[3])
{
    const float r = 180.0f / 3.14159265358979f;
    float l = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    float xz = l > 0 ? m[2] / l : 0;
    if (xz > 1) xz = 1;
    if (xz < -1) xz = -1;
    rot[0] = asinf(xz) * r;
    rot[1] = atan2f(m[1], m[0]) * r;
    rot[2] = atan2f(-m[6], m[10]) * r;
}

int pk_scene_find_class(const PkScene *sc, const char *cls)
{
    for (int i = 0; i < sc->nactors; i++)
        if (!strcmp(sc->actors[i].cls, cls)) return i;
    return -1;
}

int pk_scene_find_tag(const PkScene *sc, const char *tag)
{
    for (int i = 0; i < sc->nactors; i++)
        if (!strcmp(sc->actors[i].tag, tag)) return i;
    return -1;
}

typedef struct {
    int     is_scene;      /* tem transform (SceneComponent ou derivado) */
    int     parent;        /* export do AttachParent ou -1 */
    float   local[16];
    float   world[16];
    int     state;         /* 0 nao resolvido, 1 em resolucao, 2 pronto */
} CompInfo;

static void resolve_world(CompInfo *c, int n, int i)
{
    if (c[i].state == 2) return;
    if (c[i].state == 1) { memcpy(c[i].world, c[i].local, sizeof(c[i].world)); c[i].state = 2; return; }   /* ciclo */
    c[i].state = 1;
    int p = c[i].parent;
    if (p >= 0 && p < n && c[p].is_scene) {
        resolve_world(c, n, p);
        pk_mat4_mul(c[p].world, c[i].local, c[i].world);
    } else {
        memcpy(c[i].world, c[i].local, sizeof(c[i].world));
    }
    c[i].state = 2;
}

static int is_subclass(const PkSchema *s, int t, int base)
{
    for (int d = 0; t >= 0 && d < 64; d++) {
        if (t == base) return 1;
        t = s->types[t].super;
    }
    return 0;
}


/* FText de tabela: u32 flags, i8 11, FName tabela, FString chave */
static void text_table_key(const PkPropVal *v, char *out, size_t cap)
{
    out[0] = 0;
    if (!v || v->zero || v->size < 17 || v->data[4] != 11) return;
    int32_t len;
    memcpy(&len, v->data + 13, 4);
    if (len > 1 && (uint32_t)len + 17u <= v->size) snprintf(out, cap, "%.*s", (int)len - 1, (const char *)v->data + 17);
}

/* Propriedades de componente que interessam, com "tem/nao tem" (o que falta vem do template) */
typedef struct {
    int   has_loc, has_rot, has_scl, has_mesh, has_over, has_vis, has_hid, has_ext, has_body;
    float loc[3], rot[3], scl[3], ext[3];
    signed char coll;
    char  mesh[160];
    int   nover;
    char  over[PK_SCENE_MAX_OVER][224];
    int   vis, hid;
    int   has_mp, mainp, has_cd, cdepth, has_cs, cast;
    /* luzes */
    int   has_int, has_col, has_rad, has_in, has_out, has_unit, has_isq, has_exp, has_lsh, unit, isq, lsh;
    float inten, col[3], rad, cin, cout, fexp;
} CompProps;

#define TAKE_F(name, has, dst) if (!c->has && (x = pk_uprops_find(v, cnt, name))) { c->dst = pk_prop_f32(x); c->has = 1; }
#define TAKE_B(name, has, dst) if (!c->has && (x = pk_uprops_find(v, cnt, name))) { c->dst = pk_prop_bool(x); c->has = 1; }

static void take_light(const PkPropVal *v, int cnt, CompProps *c)
{
    const PkPropVal *x;
    TAKE_F("Intensity", has_int, inten)
    TAKE_F("AttenuationRadius", has_rad, rad)
    TAKE_F("InnerConeAngle", has_in, cin)
    TAKE_F("OuterConeAngle", has_out, cout)
    TAKE_F("LightFalloffExponent", has_exp, fexp)
    TAKE_B("bUseInverseSquaredFalloff", has_isq, isq)
    TAKE_B("CastShadows", has_lsh, lsh)
    if (!c->has_unit && (x = pk_uprops_find(v, cnt, "IntensityUnits"))) { c->unit = x->zero ? 0 : x->data[0]; c->has_unit = 1; }
    if (!c->has_col && (x = pk_uprops_find(v, cnt, "LightColor"))) {   /* FColor: B, G, R, A */
        for (int k = 0; k < 3; k++) {
            float f = x->zero ? 0.0f : (float)x->data[2 - k] / 255.0f;
            c->col[k] = f <= 0.04045f ? f / 12.92f : powf((f + 0.055f) / 1.055f, 2.4f);
        }
        c->has_col = 1;
    }
}

/* material dinamico gravado no mapa (MaterialInstanceDynamic): "<pai>|<textura>" (ver pk_mat_resolve) */
static void mid_material(const PkSchema *s, const PkZenPackage *z, uint32_t e, char *out, size_t cap)
{
    out[0] = 0;
    if (e >= z->export_count) return;
    const PkZenExport *x = &z->exports[e];
    const char *cls = PK_ZEN_IMPORT_TYPE(x->class_index) == 1 ? pk_schema_script_name(s, x->class_index) : NULL;
    static PkPropVal v[64];
    PkPropVal pv[16];
    int n = 0;
    const char *err = NULL;
    const uint8_t *p = z->data + z->header_size + x->serial_offset, *el[1];
    if (!cls || strcmp(cls, "MaterialInstanceDynamic") ||
        !pk_uprops_read(s, pk_schema_find(s, cls, 0), p, p + x->serial_size, v, 64, &n, &err)) {
        SC_LOG("[UNIMPLEMENTED] material do mapa: classe %s", cls ? cls : "?");
        return;
    }
    char par[160] = "", tex[160] = "";
    const PkPropVal *q = pk_uprops_find(v, n, "Parent");
    if (q) pk_zen_import_package(z, pk_prop_i32(q), par, sizeof(par));
    q = pk_uprops_find(v, n, "TextureParameterValues");
    if (pk_prop_array(s, q, el, 1) > 0) {
        int k = 0;
        if (pk_uprops_read(s, q->p->kids[0].stype, el[0], q->data + q->size, pv, 16, &k, &err)) {
            const PkPropVal *t = pk_uprops_find(pv, k, "ParameterValue");
            if (t) pk_zen_import_package(z, pk_prop_i32(t), tex, sizeof(tex));
        }
    }
    if (strlen(par) + strlen(tex) + 2 > cap) { SC_LOG("[SCENE] material do mapa: nome longo %s", tex); return; }
    if (tex[0]) sprintf(out, "%s|%s", par, tex);
    else snprintf(out, cap, "%s", par);
}

static void take_props(const PkSchema *s, const PkZenPackage *z, const PkPropVal *v, int cnt, CompProps *c)
{
    const PkPropVal *x;
    if (!c->has_loc && (x = pk_uprops_find(v, cnt, "RelativeLocation"))) { pk_prop_vec3(x, c->loc); c->has_loc = 1; }
    if (!c->has_rot && (x = pk_uprops_find(v, cnt, "RelativeRotation"))) { pk_prop_vec3(x, c->rot); c->has_rot = 1; }
    if (!c->has_scl && (x = pk_uprops_find(v, cnt, "RelativeScale3D"))) { pk_prop_vec3(x, c->scl); c->has_scl = 1; }
    if (!c->has_vis && (x = pk_uprops_find(v, cnt, "bVisible"))) { c->vis = pk_prop_bool(x); c->has_vis = 1; }
    if (!c->has_hid && (x = pk_uprops_find(v, cnt, "bHiddenInGame"))) { c->hid = pk_prop_bool(x); c->has_hid = 1; }
    TAKE_B("bRenderCustomDepth", has_cd, cdepth)
    TAKE_B("bRenderInMainPass", has_mp, mainp)
    TAKE_B("CastShadow", has_cs, cast)
    if (!c->has_ext && (x = pk_uprops_find(v, cnt, "BoxExtent"))) { pk_prop_vec3(x, c->ext); c->has_ext = 1; }
    if (!c->has_body && (x = pk_uprops_find(v, cnt, "BodyInstance")) && !x->zero && x->p->stype >= 0) {
        /* perfil de colisao do componente (NoCollision/Overlap* nao bloqueiam o jogador) */
        PkPropVal bv[64];
        int bn = 0;
        const char *err = NULL;
        if (pk_uprops_read(s, x->p->stype, x->data, x->data + x->size, bv, 64, &bn, &err)) {
            const PkPropVal *pn = pk_uprops_find(bv, bn, "CollisionProfileName");
            const PkPropVal *ce = pk_uprops_find(bv, bn, "CollisionEnabled");
            char prof[64] = "";
            if (pn) pk_prop_name(pn, z, prof, sizeof(prof));
            if (ce && pk_prop_i32(ce) == 0) c->coll = 0;
            else if (prof[0] && (!strcmp(prof, "NoCollision") || !strncmp(prof, "Overlap", 7) || !strcmp(prof, "Trigger") ||
                                 !strcmp(prof, "UI") || !strcmp(prof, "IgnoreOnlyPawn")))
                c->coll = 0;
            else if (prof[0] || ce) c->coll = 1;
            c->has_body = 1;
        }
    }
    if (!c->has_mesh && (x = pk_uprops_find(v, cnt, "StaticMesh"))) {
        c->has_mesh = 1;
        if (pk_zen_import_package(z, pk_prop_i32(x), c->mesh, sizeof(c->mesh)) != 0) c->mesh[0] = 0;
    }
    if (!c->has_over && (x = pk_uprops_find(v, cnt, "OverrideMaterials"))) {
        const uint8_t *el[PK_SCENE_MAX_OVER];
        int no = pk_prop_array(s, x, el, PK_SCENE_MAX_OVER);
        c->has_over = 1;
        c->nover = no > PK_SCENE_MAX_OVER ? PK_SCENE_MAX_OVER : (no > 0 ? no : 0);
        for (int i = 0; i < c->nover; i++) {
            int32_t oi = (int32_t)((uint32_t)el[i][0] | (uint32_t)el[i][1] << 8 | (uint32_t)el[i][2] << 16 |
                                   (uint32_t)el[i][3] << 24);
            if (oi > 0) mid_material(s, z, (uint32_t)oi - 1, c->over[i], sizeof(c->over[i]));
            else if (oi == 0 || pk_zen_import_package(z, oi, c->over[i], sizeof(c->over[i])) != 0) c->over[i][0] = 0;
        }
    }
}

/* cache dos pacotes de template (Blueprints) durante a carga de um nivel */
typedef struct {
    char         path[160];
    uint8_t     *buf;
    PkZenPackage z;
    int          ok;
} TmplPkg;
#define TMPL_CACHE 32
static TmplPkg g_tmpl[TMPL_CACHE];
static int     g_ntmpl;

static TmplPkg *tmpl_pkg(PkIoStore *ios, const char *game_path)
{
    for (int i = 0; i < g_ntmpl; i++)
        if (!strcmp(g_tmpl[i].path, game_path)) return g_tmpl[i].ok ? &g_tmpl[i] : NULL;
    if (g_ntmpl >= TMPL_CACHE) return NULL;
    TmplPkg *t = &g_tmpl[g_ntmpl++];
    memset(t, 0, sizeof(*t));
    snprintf(t->path, sizeof(t->path), "%s", game_path);
    char p[256];
    pk_game_path_to_ios(game_path, p, sizeof(p));
    int idx = pk_ios_find(ios, p);
    size_t n;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &t->buf, &n) != 0) return NULL;
    if (pk_zen_parse(&t->z, t->buf, n) != 0) { free(t->buf); t->buf = NULL; return NULL; }
    t->ok = 1;
    return t;
}

static void tmpl_free_all(void)
{
    for (int i = 0; i < g_ntmpl; i++)
        if (g_tmpl[i].ok) { pk_zen_free(&g_tmpl[i].z); free(g_tmpl[i].buf); }
    g_ntmpl = 0;
}

/* segue template_index (ate 4 niveis) completando o que falta */
static int fill_from_templates(PkIoStore *ios, const PkSchema *s, const PkZenPackage *z, uint64_t tmpl, CompProps *c)
{
    static PkPropVal tv[512];
    int used = 0;
    for (int d = 0; d < 4 && PK_ZEN_IMPORT_TYPE(tmpl) == 2; d++) {
        char pkg[160];
        uint64_t hash;
        if (pk_zen_resolve_object(z, tmpl, pkg, sizeof(pkg), &hash) != 0) break;
        TmplPkg *t = tmpl_pkg(ios, pkg);
        if (!t) break;
        int e = pk_zen_find_public(&t->z, hash);
        if (e < 0) break;
        const PkZenExport *x = &t->z.exports[e];
        const char *cls = PK_ZEN_IMPORT_TYPE(x->class_index) == 1 ? pk_schema_script_name(s, x->class_index) : NULL;
        int ty = cls ? pk_schema_find(s, cls, 0) : -1;
        if (ty < 0) break;
        const uint8_t *p = t->buf + t->z.header_size + x->serial_offset;
        int cnt = 0;
        const char *err = NULL;
        if (!pk_uprops_read(s, ty, p, p + x->serial_size, tv, 512, &cnt, &err)) break;
        take_props(s, &t->z, tv, cnt, c);
        take_light(tv, cnt, c);
        used = 1;
        z = &t->z;
        tmpl = x->template_index;
    }
    return used;
}

static PkSceneMesh *push_mesh(PkScene *sc)
{
    if (sc->nmeshes == sc->cap) {
        int nc = sc->cap ? sc->cap * 2 : 256;
        PkSceneMesh *m = realloc(sc->meshes, (size_t)nc * sizeof(*m));
        if (!m) return NULL;
        sc->meshes = m;
        sc->cap = nc;
    }
    PkSceneMesh *m = &sc->meshes[sc->nmeshes++];
    memset(m, 0, sizeof(*m));
    return m;
}

int pk_scene_add_level(PkScene *sc, PkIoStore *ios, PkSchema *s, const char *game_path, int flags)
{
    for (int i = 0; i < sc->nlevels; i++)
        if (!strcmp(sc->levels[i], strrchr(game_path, '/') ? strrchr(game_path, '/') + 1 : game_path)) return 0;
    if (sc->nlevels >= 32) return -1;
    short lvl = (short)sc->nlevels;
    const char *short_name = strrchr(game_path, '/') ? strrchr(game_path, '/') + 1 : game_path;
    snprintf(sc->levels[sc->nlevels++], sizeof(sc->levels[0]), "%s", short_name);

    char path[256];
    pk_game_path_to_ios(game_path, path, sizeof(path));
    size_t pl = strlen(path);
    if (pl > 7) memcpy(path + pl - 7, ".umap", 6);
    int idx = pk_ios_find(ios, path);
    if (idx < 0) { SC_LOG("[SCENE] nao achei %s", path); return -2; }
    uint8_t *b;
    size_t n;
    if (pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) return -3;
    PkZenPackage z;
    if (pk_zen_parse(&z, b, n) != 0) { free(b); return -4; }

    int t_scene = pk_schema_find(s, "SceneComponent", 0);
    int t_smc = pk_schema_find(s, "StaticMeshComponent", 0);
    int t_cam = pk_schema_find(s, "CameraComponent", 0);
    int t_light = pk_schema_find(s, "LightComponent", 0);
    int t_dirl = pk_schema_find(s, "DirectionalLightComponent", 0);
    int t_spot = pk_schema_find(s, "SpotLightComponent", 0);
    int t_rect = pk_schema_find(s, "RectLightComponent", 0);
    int t_lsal = pk_schema_find(s, "LevelStreamingAlwaysLoaded", 0);
    int ne = (int)z.export_count;
    CompInfo *ci = calloc((size_t)(ne ? ne : 1), sizeof(*ci));
    int *kind = calloc((size_t)(ne ? ne : 1), sizeof(int));   /* 1 smc, 2 camera */
    static PkPropVal vals[1024];
    char sub[32][160];
    int nsub = 0, nerr = 0, ntmpl = 0;
    /* atores de gameplay (classe BP de outro pacote): RootComponent, Camera, Box e Tags */
    typedef struct { int e, root, cam, box, has_vec; float vec[3]; char cls[48], tag[48]; PkSceneActor it; } ActTmp;
    ActTmp *act = calloc(PK_SCENE_MAX_ACTORS, sizeof(*act));
    int nact = 0;
    float *box_ext = calloc((size_t)(ne ? ne : 1) * 3, sizeof(float));
    /* 1a passada: transforms locais */
    for (int e = 0; e < ne; e++) {
        const PkZenExport *x = &z.exports[e];
        ci[e].parent = -1;
        if (PK_ZEN_IMPORT_TYPE(x->class_index) == 2 && act && nact < PK_SCENE_MAX_ACTORS) {
            char cpkg[160];
            uint64_t ch;
            if (pk_zen_resolve_object(&z, x->class_index, cpkg, sizeof(cpkg), &ch) != 0) continue;
            const char *cs = strrchr(cpkg, '/') ? strrchr(cpkg, '/') + 1 : cpkg;
            if (strcmp(cs, "BP_WarpPoint") && strcmp(cs, "BP_SendEventVolume") && strcmp(cs, "BP_Drinker_Player") &&
                strcmp(cs, "BP_Board") && strcmp(cs, "BP_GrassPlacementHandler") && strcmp(cs, "BP_DrinkBoard") &&
                strcmp(cs, "BP_LookPlayerCamera") && strcmp(cs, "BP_InteractObjectReward") &&
                strcmp(cs, "BP_InteractObject_Rabbit") && strcmp(cs, "BP_LPCandle") &&
                strcmp(cs, "BP_ApproachMessage") && strcmp(cs, "BP_Event000_DoorMessage")) continue;
            int t = pk_bp_export_type(s, ios, &z, (uint32_t)e);
            if (t < 0) continue;
            const uint8_t *p = b + z.header_size + x->serial_offset;
            int cnt = 0;
            const char *err = NULL;
            if (!pk_uprops_read(s, t, p, p + x->serial_size, vals, 1024, &cnt, &err)) { nerr++; continue; }
            ActTmp *a = &act[nact++];
            memset(a, 0, sizeof(*a));
            a->e = e;
            snprintf(a->cls, sizeof(a->cls), "%.47s", cs);
            const PkPropVal *v;
            a->root = (v = pk_uprops_find(vals, cnt, "RootComponent")) ? pk_prop_i32(v) - 1 : -1;
            a->cam = (v = pk_uprops_find(vals, cnt, "Camera")) ? pk_prop_i32(v) - 1 : -1;
            v = pk_uprops_find(vals, cnt, "Box");
            if (!v) v = pk_uprops_find(vals, cnt, "InteractBox");   /* coelho */
            if (!v) v = pk_uprops_find(vals, cnt, "Trigger");       /* mensagens de aproximacao (pk_notice.h) */
            a->box = v ? pk_prop_i32(v) - 1 : -1;
            if (!strcmp(cs, "BP_ApproachMessage") || !strcmp(cs, "BP_Event000_DoorMessage")) {
                text_table_key(pk_uprops_find(vals, cnt, "ApproachMessage"), a->it.interact_text, sizeof(a->it.interact_text));
                text_table_key(pk_uprops_find(vals, cnt, "MessageWhileFamUnavailable"), a->it.interact_text_fam, sizeof(a->it.interact_text_fam));
                if (strcmp(cs, "BP_ApproachMessage")) {   /* CDO do BP */
                    if (!a->it.interact_text[0]) snprintf(a->it.interact_text, sizeof(a->it.interact_text), "SYS_BAR_DOOR");
                    if (!a->it.interact_text_fam[0]) snprintf(a->it.interact_text_fam, sizeof(a->it.interact_text_fam), "SYS_BAR_FAMROOM_DOOR");
                }
            }
            if ((v = pk_uprops_find(vals, cnt, "LPLine"))) a->it.lp_line = pk_prop_i32(v);
            if ((v = pk_uprops_find(vals, cnt, "InteractPointID"))) {
                a->it.interact_id = v->zero ? 0 : v->data[0];
                a->it.interact_lose = (v = pk_uprops_find(vals, cnt, "bCanInteractWhenLose")) ? pk_prop_bool(v) : 0;
                a->it.interact_inside = (v = pk_uprops_find(vals, cnt, "bInsideFamRoom")) ? pk_prop_bool(v) : 0;
                a->it.interact_front = (v = pk_uprops_find(vals, cnt, "bInteractOnlyFromFront")) ? pk_prop_bool(v) : 0;
                a->it.interact_yaw = (v = pk_uprops_find(vals, cnt, "InteractFrontYawOffset")) ? pk_prop_f32(v) : 0.0f;
                int oa = (v = pk_uprops_find(vals, cnt, "OutlineActor")) ? pk_prop_i32(v) : 0;
                a->it.outline = oa > 0 ? ((int)lvl << 16) | oa : 0;
                text_table_key(pk_uprops_find(vals, cnt, "InteractActionText"), a->it.interact_text, sizeof(a->it.interact_text));
                text_table_key(pk_uprops_find(vals, cnt, "InteractActionTextWhileFamInRoom"), a->it.interact_text_fam,
                               sizeof(a->it.interact_text_fam));
                if (!strcmp(cs, "BP_InteractObject_Rabbit") && !a->it.interact_text[0])   /* CDO do BP */
                    snprintf(a->it.interact_text, sizeof(a->it.interact_text), "SYS_05BTN_INT_000");
            }
            if ((v = pk_uprops_find(vals, cnt, "SpawnLocationOffset"))) { a->has_vec = 1; pk_prop_vec3(v, a->vec); }
            if ((v = pk_uprops_find(vals, cnt, "Tags"))) {
                const uint8_t *el[1];
                if (pk_prop_array(s, v, el, 1) >= 1) {
                    uint32_t ni = (uint32_t)el[0][0] | (uint32_t)el[0][1] << 8 | (uint32_t)el[0][2] << 16 | (uint32_t)el[0][3] << 24;
                    uint32_t nn = (uint32_t)el[0][4] | (uint32_t)el[0][5] << 8 | (uint32_t)el[0][6] << 16 | (uint32_t)el[0][7] << 24;
                    const char *tn = ni < z.name_count ? z.names[ni] : "?";
                    if (nn) snprintf(a->tag, sizeof(a->tag), "%.30s_%u", tn, (nn - 1) & 0xFFFFu);
                    else snprintf(a->tag, sizeof(a->tag), "%s", tn);
                }
            }
            continue;
        }
        if (PK_ZEN_IMPORT_TYPE(x->class_index) != 1) continue;
        const char *cls = pk_schema_script_name(s, x->class_index);
        int t = cls ? pk_schema_find(s, cls, 0) : -1;
        if (t < 0) continue;
        int scene = is_subclass(s, t, t_scene);
        int lsal = (flags & PK_SCENE_ALWAYS_LOADED) && t == t_lsal;
        if (!scene && !lsal) continue;
        const uint8_t *p = b + z.header_size + x->serial_offset;
        int cnt = 0;
        const char *err = NULL;
        if (!pk_uprops_read(s, t, p, p + x->serial_size, vals, 1024, &cnt, &err)) { nerr++; continue; }
        if (lsal) {
            const PkPropVal *w = pk_uprops_find(vals, cnt, "WorldAsset");
            if (w && nsub < 32) pk_prop_name(w, &z, sub[nsub++], sizeof(sub[0]));
            continue;
        }
        CompProps cp;
        memset(&cp, 0, sizeof(cp));
        cp.coll = -1;
        take_props(s, &z, vals, cnt, &cp);
        const PkPropVal *ap = pk_uprops_find(vals, cnt, "AttachParent");
        int32_t api = ap ? pk_prop_i32(ap) : 0;
        if (api > 0) ci[e].parent = api - 1;
        int is_smc = is_subclass(s, t, t_smc), is_light = t_light >= 0 && is_subclass(s, t, t_light);
        if (is_light) take_light(vals, cnt, &cp);
        if (is_light || !(cp.has_loc && cp.has_rot && cp.has_scl && (!is_smc || cp.has_mesh)))
            if (fill_from_templates(ios, s, &z, x->template_index, &cp)) ntmpl++;
        if (!cp.has_scl) cp.scl[0] = cp.scl[1] = cp.scl[2] = 1.0f;
        if (cp.has_ext) memcpy(&box_ext[e * 3], cp.ext, sizeof(cp.ext));
        else box_ext[e * 3] = box_ext[e * 3 + 1] = box_ext[e * 3 + 2] = 32.0f;   /* padrao do UBoxComponent */
        pk_ue_transform(cp.loc, cp.rot, cp.scl, ci[e].local);
        ci[e].is_scene = 1;
        /* invisivel no jogo: nao entra */
        if ((cp.has_vis && !cp.vis) || (cp.has_hid && cp.hid)) continue;
        if (is_light) {
            if (sc->nlights >= PK_SCENE_MAX_LIGHTS) { SC_LOG("[SCENE] luzes demais"); continue; }
            PkSceneLight *l = &sc->lights[sc->nlights++];
            memset(l, 0, sizeof(*l));
            l->type = is_subclass(s, t, t_dirl) ? PK_LIGHT_DIRECTIONAL : is_subclass(s, t, t_spot) ? PK_LIGHT_SPOT
                      : is_subclass(s, t, t_rect) ? PK_LIGHT_RECT : PK_LIGHT_POINT;
            /* padroes dos construtores: Intensity pi / 5000 (0x14268b4ae, 0x14268b5a5), raio 1000 (0x14268b5f7), cone 0/44
             * (0x142733360), quadrado inverso, expoente 8 */
            l->intensity = cp.has_int ? cp.inten : l->type == PK_LIGHT_DIRECTIONAL ? 3.14159265f : 5000.0f;
            for (int k = 0; k < 3; k++) l->rgb[k] = cp.has_col ? cp.col[k] : 1.0f;
            l->radius = cp.has_rad ? cp.rad : 1000.0f;
            l->falloff = cp.has_exp ? cp.fexp : 8.0f;
            l->inverse_square = cp.has_isq ? cp.isq : 1;
            l->shadows = cp.has_lsh ? cp.lsh : 1;
            l->candelas = cp.has_unit && cp.unit == 1;
            if (cp.has_unit && cp.unit > 1) SC_LOG("[UNIMPLEMENTED] IntensityUnits %d", cp.unit);
            /* FSpotLightSceneProxy: interno em [0, 89], externo em [interno + 0,001, 90] graus */
            float in = cp.has_in ? cp.cin : 0.0f, ex = cp.has_out ? cp.cout : 44.0f;
            in = in < 0.0f ? 0.0f : in > 89.0f ? 89.0f : in;
            ex = ex < in + 0.05f ? in + 0.05f : ex > 90.0f ? 90.0f : ex;
            l->cos_in = cosf(in * 0.01745329f);
            l->cos_out = cosf(ex * 0.01745329f);
            l->level = lvl;
            l->pos[0] = (float)e;   /* temporario: export de origem */
        } else if (is_smc) {
            if (!cp.has_mesh || !cp.mesh[0]) { sc->skipped_bp++; continue; }
            PkSceneMesh *m = push_mesh(sc);
            if (!m) break;
            snprintf(m->mesh, sizeof(m->mesh), "%s", cp.mesh);
            m->level = lvl;
            m->nover = cp.nover;
            m->coll = cp.coll;
            m->cdepth = cp.has_cd && cp.cdepth;
            m->no_main = cp.has_mp && !cp.mainp;
            m->no_shadow = cp.has_cs && !cp.cast;
            if (PK_ZEN_IMPORT_TYPE(x->outer) == 0 && x->outer < z.export_count)
                m->owner = ((int)lvl << 16) | (int)(x->outer + 1);
            memcpy(m->over, cp.over, sizeof(m->over));
            kind[e] = 1;
            m->m[0] = (float)e;   /* temporario: export de origem (transform resolvido abaixo) */
        } else if (t_cam >= 0 && is_subclass(s, t, t_cam) && sc->ncams < PK_SCENE_MAX_CAMS) {
            kind[e] = 2;
        }
    }
    /* 2a passada: mundo */
    for (int e = 0; e < ne; e++)
        if (ci[e].is_scene) resolve_world(ci, ne, e);
    for (int i = 0; i < sc->nmeshes; i++) {
        PkSceneMesh *m = &sc->meshes[i];
        if (m->level != lvl) continue;
        int e = (int)m->m[0];
        memcpy(m->m, ci[e].world, sizeof(m->m));
    }
    for (int i = 0; i < sc->nlights; i++) {
        PkSceneLight *l = &sc->lights[i];
        if (l->level != lvl) continue;
        const float *w = ci[(int)l->pos[0]].world;
        float n = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
        for (int k = 0; k < 3; k++) { l->dir[k] = n > 0.0f ? w[k] / n : 0.0f; l->pos[k] = w[12 + k]; }
    }
    for (int e = 0; e < ne; e++) {
        if (kind[e] != 2 || sc->ncams >= PK_SCENE_MAX_CAMS) continue;
        PkSceneCamera *c = &sc->cams[sc->ncams++];
        memcpy(c->m, ci[e].world, sizeof(c->m));
        c->level = lvl;
        /* nome do ator dono (outer) ajuda a identificar */
        uint64_t outer = z.exports[e].outer;
        uint32_t on = (PK_ZEN_IMPORT_TYPE(outer) == 0 && outer < z.export_count) ? z.exports[outer].name : z.exports[e].name;
        snprintf(c->name, sizeof(c->name), "%s", on < z.name_count ? z.names[on] : "?");
    }
    for (int i = 0; i < nact && sc->nactors < PK_SCENE_MAX_ACTORS; i++) {
        ActTmp *a = &act[i];
        if (a->root < 0 || a->root >= ne || !ci[a->root].is_scene) continue;
        PkSceneActor *o = &sc->actors[sc->nactors++];
        *o = a->it;   /* campos de interacao; o resto e zero */
        snprintf(o->cls, sizeof(o->cls), "%s", a->cls);
        snprintf(o->tag, sizeof(o->tag), "%s", a->tag);
        memcpy(o->m, ci[a->root].world, sizeof(o->m));
        o->level = lvl;
        o->id = ((int)lvl << 16) | (a->e + 1);
        if (a->cam >= 0 && a->cam < ne && ci[a->cam].is_scene) {
            o->has_cam = 1;
            pk_ue_rotator(ci[a->cam].world, o->cam_rot);
        }
        o->has_vec = a->has_vec;
        memcpy(o->vec, a->vec, sizeof(o->vec));
        if (a->box >= 0 && a->box < ne && ci[a->box].is_scene) {
            o->has_box = 1;
            memcpy(o->box_m, ci[a->box].world, sizeof(o->box_m));
            memcpy(o->box_ext, &box_ext[a->box * 3], sizeof(o->box_ext));
            if (!strcmp(a->cls, "BP_ApproachMessage") || !strcmp(a->cls, "BP_Event000_DoorMessage")) {   /* ctor 0x144dc7450 */
                o->box_ext[0] = o->box_ext[1] = 90.0f;
                o->box_ext[2] = 120.0f;
            }
        }
        SC_LOG("[SCENE] ator %s tag '%s' em (%.1f %.1f %.1f)%s", o->cls, o->tag, o->m[12], o->m[13], o->m[14],
               o->has_box ? " (volume)" : "");
    }
    free(box_ext);
    free(act);
    SC_LOG("[SCENE] %s: %d meshes no total, %d cameras, %d erros de propriedades, %d subniveis, %d com template", short_name,
           sc->nmeshes, sc->ncams, nerr, nsub, ntmpl);
    tmpl_free_all();
    free(ci);
    free(kind);
    pk_zen_free(&z);
    free(b);
    for (int i = 0; i < nsub; i++) pk_scene_add_level(sc, ios, s, sub[i], flags);
    return 0;
}

void pk_scene_free(PkScene *sc)
{
    free(sc->meshes);
    memset(sc, 0, sizeof(*sc));
}
