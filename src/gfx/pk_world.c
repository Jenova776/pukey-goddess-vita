#include "pk_bench.h"
#include "pk_shlab.h"
#include "pk_world.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitaGL.h>
#include <psp2/gxm.h>
#include <psp2/kernel/processmgr.h>

#include "pk_file.h"
#include "pk_light.h"
#include "pk_shcache.h"
#include "pk_log.h"
#include "pk_material.h"
#include "pk_prefetch.h"
#include "pk_post.h"
#include "pk_visdraw.h"
#include "pk_ui.h"
#include "pk_smesh.h"
#include "pk_texture.h"
#include "pk_texpack.h"
#include "pk_zen.h"

static int  g_mips;   /* pk_world_enable_mips */
static char g_light_path[128];

typedef struct {
    char      path[160];
    PkTexture tex;
    int       ok;
    int       alpha;      /* formato com alfa de verdade (DXT5, BGRA8, pktx DXT5) */
    int       fixed;      /* usada por um material: nunca sai */
    int       gone;       /* solta por pk_world_trim: recarrega no mesmo lugar */
    uint32_t  used;       /* ultimo quadro em que foi pedida */
} TexEntry;

typedef struct {
    char  path[224];
    int   tex;            /* indice em texs ou -1 */
    float tint[4];
    float opac;           /* opacidade dos translucidos */
    int   blend;          /* 0 opaco, 1 masked, 2+ translucido/aditivo */
    int   two_sided;
    int   video;          /* material de video (MediaTexture + chroma key) */
    float lin[3];         /* tint linear (com luz) */
    int   unlit, emissive, srs;   /* Unlit; cor emissiva pura; bit 0 do Specular (ver k_fs_cel) */
    int   outline;                /* M_Outline: casco invertido preto */
    float emi[3];
} MatEntry;

typedef struct {
    char           path[160];
    int            ok;
    GLuint         vbo[3];        /* pos, normal (float), uv */
    GLuint         ibo;
    int            is32;
    int            nsec;
    PkMeshSection *secs;
    int            nmats;
    int            mats[PK_SMESH_MAX_MATS];   /* indice em mats */
    uint32_t       nverts;
    float          bounds[7];                 /* origem, extensao, raio (espaco local) */
    int            bake;                      /* indice no light.bin ou -1 */
    int            flat;                      /* posicao = uvp[0] + u uvp[1] + v uvp[2] (plano do video) */
    float          uvp[3][3];
} MeshEntry;

typedef struct {
    int   mesh;
    int   over[PK_SCENE_MAX_OVER];             /* material sobrescrito ou -1 */
    int   swap[PK_SCENE_MAX_OVER];   /* pk_world_swap_material: material original + 1 */
    float m[16];
    float center[3], radius;                   /* esfera envolvente no mundo */
    int   owner;                               /* PkSceneMesh.owner */
    int   hidden;                              /* ator escondido (SetActorHiddenInGame) */
    int   level, scene;                        /* nivel e indice em PkScene.meshes */
    int   off;                                 /* pk_world_inst_off */
    int   lvl_off;                             /* nivel de luz desligado no conjunto atual */
    int   cdepth;                              /* recebe o cel */
    int   first;                               /* 1a cor no VBO de luz ou -1 */
    float base[3], cbase[3];                   /* translacao e centro originais (deslocamento do ator) */
    float bm[9];                               /* eixos originais (pk_world_pose_actor) */
    int   emi_on;                              /* pk_world_inst_emissive */
    float emi[4];                              /* cor linear ja com a exposicao; escala da malha */
} Inst;

#define PK_WORLD_GLOWS 8

#define DT_QUADS 192
#define DT_EMI 24
struct PkWorld {
    const PkFxPoint *pts;                     /* pk_world_set_points */
    int             npts;
    int             liq[2];                   /* pk_world_set_liquid: instancias + 1 */
    PkLiqOut        liqo[2];
    float           liq_t;
    GLuint          liq_vbo, liq_ibo;
    int             liq_seen;
    PkGlow          glow[PK_WORLD_GLOWS];
    int             nglow;
    PkIoStore      *ios;
    const PkSchema *s;
    int             tex_max;
    TexEntry       *texs;
    int             ntex, captex;
    MatEntry       *mats;
    int             nmat, capmat;
    MeshEntry      *meshes;
    int             nmesh, capmesh;
    Inst           *inst;
    int             ninst;
    PkWorldStats    st;
    int             lighting;
    char            video_mat[160];
    unsigned int    video_tex;
    float           video_uv[2];
    const PkScene  *sc;                       /* so durante pk_world_create */
    PkFile         *lf;                       /* light.bin */
    uint32_t        lf_inst, lf_verts, lf_nmesh, lf_pvs;
    PkBakeMesh     *lf_mesh;
    GLuint          lvbo;
    PkPvsHead       pvs;                      /* triangulos visiveis das cameras fixas da partida (tools/pc/pvs.h) */
    uint32_t       *pvs_base, (*pvs_tab)[2];  /* 1a secao de cada instancia da cena; [vista * nsec + secao] */
    GLuint          pvs_ibo[PK_PVS_VIEWS];
    int             view;                     /* vista do quadro atual ou -1 */
    PkVisDraw      *vd;                       /* visibilidade por celula (conv/vis.bin) ou NULL */
    int             vd_on;                    /* vale neste quadro */
    int             lset, lfog;               /* -1 = nada carregado */
    float           cam[3];
    float           proj[2];                  /* 1 / escala x e y da projecao */
    const PkWorldQuad *quads;
    int             nquads;
    PkPostParams    post;                     /* pk_world_set_post */
    unsigned        dark_tex;                 /* mascara da escuridao */
    float           srs_scale;                /* x Tint do cel */
    int             post_tried;               /* texturas da embriaguez ja pedidas */
    int             post_on;                  /* quadro atual desenhado na textura do pk_post */
    /* cena fixa guardada e quadro repetido (ver "cena fixa" abaixo) */
    uint64_t        sc_key, sc_last, dyn_key; /* do conteudo guardado; do quadro anterior; do que se mexe no quadro anterior */
    int             sc_ok, sc_same, sc_gen, dyn_ok, sc_bad, sc_checked, sc_tries;
    unsigned        sc_wait;
    uint64_t        sc_badkey;
    int             covered;                  /* algo opaco cobre a tela (pk_world_set_covered) */
    float           sc_emi[3];
    /* redesenho parcial (ver "so o que mudou") */
    int             dt_ok, dt_bad, dt_checked, dt_nq, dt_npts, dt_nemi, dt_ev;
    uint64_t        dt_h[3 + DT_QUADS];       /* conteudo do quadro anterior: video, liquido, particulas, quads */
    PkRect          dt_r[3 + DT_QUADS], dt_emi[DT_EMI];
    float           dt_coc, dt_vig, vrect[4];
    uint64_t        dt_glow;
    PkWorldStats    sc_st;                    /* desenhos guardados */
};

static unsigned g_t_mat, g_t_tex, g_t_mesh;   /* carga, em us: materiais, texturas, malhas (leitura + envio) */
#define GROW(arr, n, cap)                                                   \
    do {                                                                    \
        if ((n) == (cap)) {                                                 \
            int nc_ = (cap) ? (cap) * 2 : 64;                               \
            void *p_ = realloc((arr), (size_t)nc_ * sizeof(*(arr)));         \
            if (!p_) return -1;                                             \
            (arr) = p_;                                                     \
            (cap) = nc_;                                                    \
        }                                                                   \
    } while (0)

/* lado maximo pedido. Quadros da Fam (Flipbook): 960x540, como os videos dela; no lado do cenario ficavam em 480x268 */
static int tex_side(const PkWorld *w, const char *game_path)
{
    int fam = strstr(game_path, "/Art/Character/Fam/") != NULL;
    fam |= strstr(game_path, "_Wave") != NULL;   /* folha de 28 quadros do aceno */
    return fam && w->tex_max < PK_TEXSMALL_UI ? (strstr(game_path, "_2K") ? PK_TEXSMALL_FAM2K : PK_TEXSMALL_UI) : w->tex_max;
}

static uint32_t g_wframe;

static int get_tex(PkWorld *w, const char *game_path)
{
    int at = 0;
    while (at < w->ntex && strcmp(w->texs[at].path, game_path)) at++;
    if (at < w->ntex && !w->texs[at].gone) {
        w->texs[at].used = g_wframe;
        return w->texs[at].ok ? at : -1;
    }
    if (at == w->ntex) {
        GROW(w->texs, w->ntex, w->captex);
        w->ntex++;
    }
    TexEntry *t = &w->texs[at];
    memset(t, 0, sizeof(*t));
    t->used = g_wframe;
    snprintf(t->path, sizeof(t->path), "%s", game_path);
    char p[256];
    pk_game_path_to_ios(game_path, p, sizeof(p));
    uint64_t t0 = sceKernelGetProcessTimeWide();
    t->ok = pk_texture_load_ex(w->ios, p, tex_side(w, game_path), g_mips, &t->tex) == 0 && t->tex.gl_id;
    g_t_tex += (unsigned)(sceKernelGetProcessTimeWide() - t0);
    if (t->ok) {
        const char *f = t->tex.pixel_format;
        t->alpha = !strcmp(f, "PF_DXT5") || !strcmp(f, "PF_B8G8R8A8") || !strcmp(f, "pktx5");
        glBindTexture(GL_TEXTURE_2D, t->tex.gl_id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    return t->ok ? at : -1;
}

int pk_world_trim(PkWorld *w, uint32_t idle)
{
    int n = 0;
    for (int i = 0; w && i < w->ntex; i++) {
        TexEntry *t = &w->texs[i];
        if (!t->ok || t->fixed || g_wframe - t->used <= idle) continue;
        /* 8 MB por alma (8 quadros de 1024x1024) e os efeitos das cartas: sem isto o heap so crescia (106 de 128 MB com 3 almas no Vita real) */
        if (!strstr(t->path, "_Wave") && !strstr(t->path, "/Character/Ghost/") && !strstr(t->path, "TRICKEFFECT") &&
            (!strstr(t->path, "/Art/Character/Fam/") || strstr(t->path, "T_FAM_STAND"))) continue;
        pk_texture_free(&t->tex);
        t->ok = 0;
        t->gone = 1;
        n++;
    }
    return n;
}

static int get_mat(PkWorld *w, const char *game_path)
{
    for (int i = 0; i < w->nmat; i++)
        if (!strcmp(w->mats[i].path, game_path)) return i;
    PkMaterial M;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    const PkMaterial *pm = pk_texture_pack_mat(game_path);
    int r = 0;
    if (pm) M = *pm;
    else r = pk_mat_resolve(w->ios, w->s, game_path, &M);
    g_t_mat += (unsigned)(sceKernelGetProcessTimeWide() - t0);
    GROW(w->mats, w->nmat, w->capmat);
    MatEntry *m = &w->mats[w->nmat];
    snprintf(m->path, sizeof(m->path), "%s", game_path);
    m->tex = -1;
    m->tint[0] = m->tint[1] = m->tint[2] = m->tint[3] = 1.0f;
    m->blend = 0;
    m->two_sided = 0;
    m->video = m->unlit = m->emissive = m->srs = m->outline = 0;
    m->lin[0] = m->lin[1] = m->lin[2] = 1.0f;
    if (r == 0) {
        /* tint e LinearColor; a textura ja esta em sRGB: sRGB(tex*tint) ~= tex_srgb * tint^(1/2.2) */
        for (int k = 0; k < 3; k++) m->tint[k] = M.tint[k] > 0.0f ? powf(M.tint[k], 1.0f / 2.2f) : 0.0f;
        m->tint[3] = M.tint[3];
        memcpy(m->lin, M.tint, sizeof(m->lin));
        m->unlit = M.unlit;
        m->emissive = M.has_emissive;
        memcpy(m->emi, M.emissive, sizeof(m->emi));
        m->srs = M.emissive_color;
        size_t rl = strlen(M.root);
        m->outline = rl > 10 && !strcmp(M.root + rl - 10, "/M_Outline");
        m->blend = M.blend_mode;
        /* Highlight/Non-Highlight Opacity 0,2 no MI_SRS_ScoreBoardTube; os outros: 0,5 (APROXIMACAO antiga) */
        m->opac = strstr(game_path, "MI_SRS_ScoreBoardTube") ? 0.2f : 0.5f;
        m->two_sided = M.two_sided;
        if (M.base_tex[0]) m->tex = get_tex(w, M.base_tex);
        if (m->tex >= 0) w->texs[m->tex].fixed = 1;
    } else {
        pk_logf("[WORLD] material %s nao resolvido (%d)", game_path, r);
    }
    return w->nmat++;
}

static void pvs_load(PkWorld *w, uint32_t at);
static int baked_mesh(PkWorld *w, const char *path, PkMeshData *md, int *bake)
{
    uint32_t h = pk_light_hash(path);
    for (uint32_t i = 0; i < w->lf_nmesh; i++) {
        const PkBakeMesh *e = &w->lf_mesh[i];
        if (e->hash != h) continue;
        *bake = (int)i;
        uint32_t n = pk_bake_mesh_size(e);
        uint8_t *b = malloc(n);
        int r = !b ? -3 : pk_file_read_at(w->lf, e->offset, b, n) != 0 ? -4 : pk_bake_mesh_read(e, b, md);
        free(b);
        return r;
    }
    return -5;
}

/* malha plana com uv linear: o[0] + u o[1] + v o[2] = posicao em todos os vertices */
static int uv_plane(const float *p, const float *t, int n, float o[3][3])
{
    for (int c = 2; c < n; c++) {
        float a[2] = { t[2] - t[0], t[3] - t[1] }, b[2] = { t[c * 2] - t[0], t[c * 2 + 1] - t[1] }, det = a[0] * b[1] - a[1] * b[0];
        if (fabsf(det) < 1e-4f) continue;
        for (int k = 0; k < 3; k++) {
            float pa = p[3 + k] - p[k], pb = p[c * 3 + k] - p[k];
            o[1][k] = (pa * b[1] - pb * a[1]) / det;
            o[2][k] = (pb * a[0] - pa * b[0]) / det;
            o[0][k] = p[k] - t[0] * o[1][k] - t[1] * o[2][k];
        }
        for (int i = 0; i < n; i++)
            for (int k = 0; k < 3; k++)
                if (fabsf(o[0][k] + t[i * 2] * o[1][k] + t[i * 2 + 1] * o[2][k] - p[i * 3 + k]) > 0.05f) return 0;
        return 1;
    }
    return 0;
}

static int get_mesh(PkWorld *w, const char *game_path)
{
    for (int i = 0; i < w->nmesh; i++)
        if (!strcmp(w->meshes[i].path, game_path)) return i;
    GROW(w->meshes, w->nmesh, w->capmesh);
    int id = w->nmesh++;
    MeshEntry *e = &w->meshes[id];
    memset(e, 0, sizeof(*e));
    snprintf(e->path, sizeof(e->path), "%s", game_path);

    char p[256];
    pk_game_path_to_ios(game_path, p, sizeof(p));
    PkMeshData md;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    e->bake = -1;
    int r = w->lf ? baked_mesh(w, game_path, &md, &e->bake) : -1;   /* malha reduzida do light_bake (a luz e por vertice dela) */
    if (r != 0) {
        e->bake = -1;
        if (w->lf) pk_logf("[WORLD] mesh %s fora do light.bin (%d): original, sem luz calculada", p, r);
        int idx = pk_ios_find(w->ios, p);
        uint8_t *b = NULL;
        size_t n = 0;
        if (idx < 0 || pk_ios_read_all(w->ios, (uint32_t)idx, &b, &n) != 0) {
            pk_logf("[WORLD] mesh %s nao encontrado", p);
            return id;
        }
        PkZenPackage z;
        r = pk_zen_parse(&z, b, n);
        if (r == 0) {
            r = pk_smesh_parse_pkg(w->s, &z, &md);
            pk_zen_free(&z);
        }
        free(b);
        if (r != 0) { pk_logf("[WORLD] mesh %s: erro %d", p, r); return id; }
    }
    e->nverts = md.nverts;
    /* 16 bits sempre que couber: o Vita3K copia vertices e indices a cada desenho e cai com ~90 MB por quadro */
    if (md.is32 && md.nverts <= 65536) {
        uint16_t *d = md.indices;
        const uint32_t *q = md.indices;
        for (uint32_t k = 0; k < md.nindices; k++) d[k] = (uint16_t)q[k];
        md.is32 = 0;
    }
    glGenBuffers(3, e->vbo);
    glBindBuffer(GL_ARRAY_BUFFER, e->vbo[0]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)md.nverts * 12, md.pos, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, e->vbo[1]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)md.nverts * 4, md.normal, GL_STATIC_DRAW);   /* int8 x4 */
    glBindBuffer(GL_ARRAY_BUFFER, e->vbo[2]);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)md.nverts * 8, md.uv, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glGenBuffers(1, &e->ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, e->ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)md.nindices * (md.is32 ? 4 : 2), md.indices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

    memcpy(e->bounds, md.bounds, sizeof(e->bounds));
    e->flat = md.nverts >= 3 && md.nverts <= 512 && uv_plane(md.pos, md.uv, (int)md.nverts, e->uvp);
    e->is32 = md.is32;
    e->nsec = md.nsections;
    e->secs = md.sections;
    md.sections = NULL;
    e->nmats = md.nmats;
    char mats[PK_SMESH_MAX_MATS][160];
    memcpy(mats, md.mats, sizeof(mats));
    pk_smesh_free(&md);
    e->ok = 1;
    g_t_mesh += (unsigned)(sceKernelGetProcessTimeWide() - t0);
    /* get_mat pode realocar w->meshes: nao usar 'e' depois */
    int nm = w->meshes[id].nmats;
    for (int i = 0; i < nm; i++) {
        int mi = mats[i][0] ? get_mat(w, mats[i]) : -1;
        w->meshes[id].mats[i] = mi;
    }
    return id;
}

PkWorld *pk_world_create(PkIoStore *ios, const PkSchema *s, const PkScene *sc, int tex_max)
{
    PkWorld *w = calloc(1, sizeof(*w));
    if (!w) return NULL;
    w->ios = ios;
    w->s = s;
    w->tex_max = tex_max;
    w->lighting = 1;
    w->lset = w->lfog = -1;
    w->sc = sc;
    if (g_light_path[0]) {
        uint32_t h[PK_LIGHT_HEADER / 4];
        w->lf = pk_file_open(g_light_path);
        if (w->lf && (pk_file_read_at(w->lf, 0, h, sizeof(h)) != 0 || h[0] != 0x424C4B50u || h[1] != PK_LIGHT_VERSION ||
                      h[2] != (uint32_t)sc->nmeshes || h[3] != PKL_SETS)) {
            pk_logf("[LIGHT] %s nao serve para esta cena (rodar light_bake de novo)", g_light_path);
            pk_file_close(w->lf);
            w->lf = NULL;
        }
        if (w->lf) {
            w->lf_inst = h[2];
            w->lf_verts = h[4];
            w->lf_pvs = h[7];
            w->lf_mesh = malloc((size_t)h[5] * sizeof(PkBakeMesh));
            if (w->lf_mesh && pk_file_read_at(w->lf, h[6], w->lf_mesh, (size_t)h[5] * sizeof(PkBakeMesh)) == 0) w->lf_nmesh = h[5];
        }
        else pk_logf("[LIGHT] sem %s: iluminacao simples", g_light_path);
    }
    w->inst = calloc((size_t)(sc->nmeshes ? sc->nmeshes : 1), sizeof(Inst));
    /* mips desligados: nivel a nivel o vgl_realloc do vitaGL corrompe a memoria; cadeia propria
     * (pk_texture build_chain) derruba o Vita3K (access violation no host). Ver docs/FORMATS.md. */
    if (!g_mips) PK_LOG_UNIMPL("mipmaps nas texturas do cenario (desligados)");
    else pk_logf("[WORLD] mipmaps ligados (cadeia propria com swizzle na CPU)");
    uint64_t t0 = sceKernelGetProcessTimeWide();
    for (int i = 0; i < sc->nmeshes; i++) {
        const PkSceneMesh *sm = &sc->meshes[i];
        Inst *in = &w->inst[w->ninst];
        in->mesh = get_mesh(w, sm->mesh);
        if (in->mesh < 0 || !w->meshes[in->mesh].ok) continue;
        memset(in->swap, 0, sizeof(in->swap));
        for (int k = 0; k < PK_SCENE_MAX_OVER; k++)
            in->over[k] = (k < sm->nover && sm->over[k][0]) ? get_mat(w, sm->over[k]) : -1;
        memcpy(in->m, sm->m, sizeof(in->m));
        const float *b = w->meshes[in->mesh].bounds, *m = in->m;
        float smax = 0.0f;
        for (int k = 0; k < 3; k++) {
            in->center[k] = m[k] * b[0] + m[4 + k] * b[1] + m[8 + k] * b[2] + m[12 + k];
            float l = sqrtf(m[k * 4] * m[k * 4] + m[k * 4 + 1] * m[k * 4 + 1] + m[k * 4 + 2] * m[k * 4 + 2]);
            if (l > smax) smax = l;
        }
        in->radius = b[6] * smax;
        in->owner = sm->owner;
        in->level = sm->level;
        in->scene = i;
        in->cdepth = sm->cdepth;
        in->off = sm->no_main;
        in->first = -1;
        memcpy(in->base, &in->m[12], sizeof(in->base));
        for (int k = 0; k < 9; k++) in->bm[k] = in->m[k / 3 * 4 + k % 3];
        memcpy(in->cbase, in->center, sizeof(in->cbase));
        w->ninst++;
    }
    if (w->lf) {
        PkBakeInst *bi = malloc((size_t)w->lf_inst * sizeof(*bi));
        int bad = 0;
        if (bi && pk_file_read_at(w->lf, PK_LIGHT_HEADER, bi, (size_t)w->lf_inst * sizeof(*bi)) == 0) {
            for (int i = 0; i < w->ninst; i++) {
                Inst *in = &w->inst[i];
                const PkBakeInst *b = &bi[in->scene];
                const MeshEntry *e = &w->meshes[in->mesh];
                if (b->hash == pk_light_hash(e->path) && b->nverts == e->nverts) in->first = (int)b->first;
                else if (bad++ < 4) pk_logf("[LIGHT] %s: %u vertices, light.bin %u", e->path, (unsigned)e->nverts, (unsigned)b->nverts);
            }
        }
        free(bi);
        pk_logf("[LIGHT] %s: %u vertices, %d instancias sem luz calculada", g_light_path, (unsigned)w->lf_verts, bad);
        pvs_load(w, w->lf_pvs);
        char vp[sizeof(g_light_path) + 8], *sl;
        snprintf(vp, sizeof(vp), "%s", g_light_path);
        for (int i = 0; i < 2 && !w->vd && (sl = strrchr(vp, '/')) != NULL; i++) {   /* ao lado do light.bin; depois na pasta de cima (teste) */
            if (i) { *sl = 0; if ((sl = strrchr(vp, '/')) == NULL) break; }
            snprintf(sl + 1, sizeof(vp) - (size_t)(sl + 1 - vp), "vis.bin");
            w->vd = pk_visdraw_create(vp, w->lf_mesh, w->lf_nmesh, w->lf_verts, w->lf_inst);
        }
    }
    w->sc = NULL;
    w->st.load_ms = (int)((sceKernelGetProcessTimeWide() - t0) / 1000);
    w->st.meshes = w->nmesh;
    w->st.materials = w->nmat;
    w->st.textures = w->ntex;
    pk_logf("[WORLD] %d instancias, %d meshes, %d materiais, %d texturas em %d ms", w->ninst, w->nmesh, w->nmat,
            w->ntex, w->st.load_ms);
    pk_logf("[WORLD] carga: materiais %u ms, texturas %u ms, malhas %u ms", g_t_mat / 1000, g_t_tex / 1000, g_t_mesh / 1000);
    return w;
}

/* view: linhas = direita, cima, -frente (UE -> olho do GL) */
static void view_matrix(const float c[16], float v[16])
{
    const float *f = &c[0], *r = &c[4], *u = &c[8], *p = &c[12];
    float lf = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    float lr = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    float lu = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    float F[3], R[3], U[3];
    for (int k = 0; k < 3; k++) { F[k] = f[k] / lf; R[k] = r[k] / lr; U[k] = u[k] / lu; }
    for (int k = 0; k < 3; k++) {
        v[k * 4 + 0] = R[k];
        v[k * 4 + 1] = U[k];
        v[k * 4 + 2] = -F[k];
        v[k * 4 + 3] = 0.0f;
    }
    v[12] = -(R[0] * p[0] + R[1] * p[1] + R[2] * p[2]);
    v[13] = -(U[0] * p[0] + U[1] * p[1] + U[2] * p[2]);
    v[14] = (F[0] * p[0] + F[1] * p[1] + F[2] * p[2]);
    v[15] = 1.0f;
}

/* bar (z >= 0) e banheiro (z ~ -500) sao andares fechados, ligados so por WarpPlayer: 224 mil triangulos a menos no bar */
static int other_floor(const Inst *in, float cam_z)
{
    const float split = -100.0f;
    return cam_z > split ? in->center[2] + in->radius < split : in->center[2] - in->radius > split;
}

/* esfera contra o frustum, no espaco do olho (v = view, th/tv = tangentes do meio-fov) */
static int visible(const Inst *in, const float v[16], float th, float tv, float zfar)
{
    const float *c = in->center;
    float x = v[0] * c[0] + v[4] * c[1] + v[8] * c[2] + v[12];
    float y = v[1] * c[0] + v[5] * c[1] + v[9] * c[2] + v[13];
    float z = -(v[2] * c[0] + v[6] * c[1] + v[10] * c[2] + v[14]);   /* distancia para frente */
    float r = in->radius;
    if (z + r < 0.0f || z - r > zfar) return 0;
    /* planos laterais: |x| <= z*th, com a normal normalizada */
    float nh = 1.0f / sqrtf(1.0f + th * th), nv = 1.0f / sqrtf(1.0f + tv * tv);
    if ((x - z * th) * nh > r || (-x - z * th) * nh > r) return 0;
    if ((y - z * tv) * nv > r || (-y - z * tv) * nv > r) return 0;
    return 1;
}

/* alfa para o pk_post: 0..127 = saturate(1 - foco/z), +128 = emissivo; codigo da Fam ou dos copos (visual por nivel), por
 * isso os valores abaixo de 6 viram 0. uPost = foco, valor somado (marca, codigo ou alfa do translucido; com foco enorme
 * so ele fica), z = peso do alfa da textura (quads). Contas em half: no Vita a GPU limita (pk_bench.h). */
#define FS_ENC "half enc(float z, float4 q) { half k = 0.498 - q.x / z; return k * step(0.0216, k) + (half)q.y; }\n"
#define NO_FOCUS 1e9f
#define FS_POST "  float vZ : TEXCOORD2, uniform float4 uPost,\n"

/* ---- shaders (CG, compilados em runtime pelo vitaGL/libshacccg) ----
 * Matrizes sobem coluna-maior sem transpor: no CG ficam transpostas, por isso mul(v, M). */
static const char *k_vs =
    "void main(float3 aPos, float3 aNrm, float2 aUV,\n"
    "  uniform float4x4 uMVP, uniform float4x4 uModel, uniform float3 uLight,\n"
    "  uniform float3 uAmb, uniform float3 uDif, uniform float2 uUVScale,\n"
    "  float4 out gl_Position : POSITION, float2 out vUV : TEXCOORD0, float3 out vL : TEXCOORD1, float out vZ : TEXCOORD2) {\n"
    "  gl_Position = mul(float4(aPos, 1.0), uMVP); vZ = gl_Position.w;\n"
    "  float3 n = normalize(mul(float4(aNrm, 0.0), uModel).xyz);\n"
    "  float d = dot(n, uLight) * 0.5 + 0.5;\n"   /* luz 'wrap': lado oposto nao fica preto */
    "  vL = uAmb + uDif * (d * d);\n"
    "  vUV = aUV * uUVScale;\n"
    "}\n";
static const char *k_fs_opaque =
    FS_ENC    "half4 main(float2 vUV : TEXCOORD0, half3 vL : TEXCOORD1, float vZ : TEXCOORD2,\n"
    "  uniform sampler2D uTex : TEXUNIT0, uniform half4 uTint, uniform float4 uPost) : COLOR {\n"
    "  return half4(tex2D(uTex, vUV).rgb * uTint.rgb * vL, enc(vZ, uPost)); }\n";
static const char *k_fs_masked =
    FS_ENC    "half4 main(float2 vUV : TEXCOORD0, half3 vL : TEXCOORD1, float vZ : TEXCOORD2,\n"
    "  uniform sampler2D uTex : TEXUNIT0, uniform half4 uTint, uniform float4 uPost) : COLOR {\n"
    "  half4 t = tex2D(uTex, vUV); if (t.a < 0.33) discard;\n"
    "  return half4(t.rgb * uTint.rgb * vL, enc(vZ, uPost)); }\n";

/* BaseM_ChromaKey: a logica do key esta no shader compilado do material (nao legivel como propriedade).
 * APROXIMACAO: key de verde por (g - max(r,b)) + despill; Brightness/Saturation vem do MI_Fam_Movie. */
static const char *k_fs_chroma =
    FS_ENC "float4 main(float2 vUV : TEXCOORD0, float3 vL : TEXCOORD1,\n" FS_POST
    "  uniform sampler2D uTex : TEXUNIT0, uniform float4 uTint, uniform float uUseTex) : COLOR {\n"
    "  float4 t = tex2D(uTex, vUV);\n"
    "  float k = t.g - max(t.r, t.b);\n"
    "  if (k > 0.25) discard;\n"
    "  float3 c = t.rgb;\n"
    "  c.g = min(c.g, max(c.r, c.b) + k * 0.2);\n"
    "  float l = dot(c, float3(0.299, 0.587, 0.114));\n"
    "  c = lerp(float3(l, l, l), c, 1.0 + uTint.a) * uTint.rgb + vL;\n"   /* vL = neblina (fog_flat) */
    "  return float4(c, enc(vZ, uPost));\n"
    "}\n";

/* quads soltos (pk_world_set_quads): sem luz, alfa da textura, corte por uniforme */
static const char *k_fs_quad =
    FS_ENC "float4 main(float2 vUV : TEXCOORD0, float3 vL : TEXCOORD1,\n" FS_POST
    "  uniform sampler2D uTex : TEXUNIT0, uniform float4 uTint, uniform float uUseTex) : COLOR {\n"
    "  float4 t = tex2D(uTex, vUV) * uTint;\n"
    "  if (t.a < uUseTex) discard;\n"
    "  return float4(t.rgb + vL, enc(vZ, uPost) + t.a * uPost.z);\n"   /* vL = neblina (fog_flat) */
    "}\n";

/* ---- com luz calculada (light.bin) ----
 * Tudo em linear e luminancia absoluta, como na UE: albedo x E/pi; cel do MI_PP_SRSOutline (shader compilado, uniforms por
 * tools/preshader.py) nas malhas com custom depth; neblina M_Fog (BlendablePriority 126, depois do cel 101); exposicao;
 * curva de tom (tools/tonemap_fit.py). */
/* por vertice: luz, neblina (M_Fog: densidade media de 2^(-(z - H) / h) entre a camera e o ponto), exposicao e tint: vL = tudo o que
 * multiplica o albedo, vF = o que a neblina soma. Conta arrumada para o vertice (47 a 56 -> 37 a 42 instrucoes): t = (H - z) / h sai de
 * um produto (uZ = linha z do mundo ja escalada); a distancia ate a camera sai da posicao na tela (uS desfaz a projecao, ja com
 * 1/escala da neblina); uFog = t da camera, 0,05 cm em t, -, 2^t da camera; exposicao (e 256 da luz) ja vem em uTint e uFogCol. */
#define VS_LIT(N, L) \
    "void main(float3 aPos, float2 aUV, float4 aCol, uniform float4x4 uMVP, uniform float4 uZ, uniform float3 uS,\n" \
    "  uniform float4 uFog, uniform float4 uFogCol, uniform float4 uTint,\n" \
    "  float4 out gl_Position : POSITION, float2 out vUV : TEXCOORD0, float" N " out vL : TEXCOORD1, float out vZ : TEXCOORD2,\n" \
    "  float3 out vF : TEXCOORD3) {\n" \
    "  float4 q = float4(aPos, 1.0), c = mul(q, uMVP); gl_Position = c; vZ = c.w; vUV = aUV;\n" \
    "  float t = dot(q, uZ), ep = exp2(t), dt = abs(t - uFog.x);\n" \
    "  float D = dt >= uFog.y ? abs(ep - uFog.w) / dt : 0.693147 * ep;\n" \
    "  float3 r = c.xyw * uS; float A = saturate(exp2(log2(max(1.0 - D, 0.00001)) * sqrt(dot(r, r))));\n" \
    "  float3 l = aCol.rgb * aCol.rgb; " L "\n" \
    "  vF = uFogCol.rgb - uFogCol.rgb * A; }\n"
static const char *k_vs_lit = VS_LIT("3", "vL = l * l * (uTint.rgb * A);");
/* cel: a luz so decide a sombra (luz/albedo <= Shadow Size 0,32); a volta a cor da cena com Specular bit 0 (media de
 * Emissive Color >= 0,05) nao existe aqui: nenhum material do bar usa (aviso no log se aparecer) */
/* (luz x 256 . luminancia - 0,30) x 25 */
static const char *k_vs_cel = VS_LIT("4", "l = l * l; vL = float4(uTint.rgb * A, dot(l, float3(1360.8896, 4577.0816, 462.0288)) - 7.5);");
/* curva de tom sem raiz: tools/tonemap_fit2.py (inversa no pk_post.c) */
#define FS_TONE \
    "half3 tone(half3 c) { return saturate(c * (c * 74.868569 + 2.683206) / (c * (c * 73.18917 + 15.67437) + 1.0)); }\n"
#define FS_LIT(N, CUT, SH, U) FS_ENC FS_TONE "half4 main(float2 vUV : TEXCOORD0, half" N " vL : TEXCOORD1, float vZ : TEXCOORD2,\n" \
    "  half3 vF : TEXCOORD3, uniform sampler2D uTex : TEXUNIT0, uniform float4 uPost" U ") : COLOR {\n" \
    "  half4 t4 = tex2D(uTex, vUV);" CUT "\n  half3 t = t4.rgb;\n" \
    "  half3 a = t * (t * (t * 0.305306011 + 0.682171111) + 0.012522878);" SH "\n" \
    "  return half4(tone(a * vL.rgb + vF), enc(vZ, uPost)); }\n"
#define FS_CUT " if (t4.a < 0.33) discard;"
#define FS_SH  " a *= lerp(uCelSh, half3(1.0), (half)saturate(vL.a));"
static const char *k_fs_lit = FS_LIT("3", "", "", "");
static const char *k_fs_lit_masked = FS_LIT("3", FS_CUT, "", "");
static const char *k_fs_cel = FS_LIT("4", "", FS_SH, ", uniform half3 uCelSh");
static const char *k_fs_cel_masked = FS_LIT("4", FS_CUT, FS_SH, ", uniform half3 uCelSh");

/* M_Outline (shader compilado): Unlit preto, WorldPositionOffset = normal x 1 cm, descarta as faces da frente */
static const char *k_vs_outline =
    "void main(float3 aPos, float3 aNrm, float2 aUV, uniform float4x4 uMVP, uniform float uGrow,\n"
    "  float4 out gl_Position : POSITION, float2 out vUV : TEXCOORD0, float out vZ : TEXCOORD2) {\n"
    "  gl_Position = mul(float4(aPos + aNrm * uGrow, 1.0), uMVP); vZ = gl_Position.w;\n"
    "  vUV = aUV;\n"
    "}\n";
static const char *k_fs_outline = FS_ENC "float4 main(float2 vUV : TEXCOORD0, float vZ : TEXCOORD2, uniform float4 uPost) : COLOR {\n"
    "  return float4(0.0, 0.0, 0.0, enc(vZ, uPost)); }\n";

/* contorno do foco / das almas (pk_glow.h): a malha 2 cm para tras (BackPushCm), empurrada na tela pela normal projetada
 * mais um pouco para fora do centro (planos de frente); so a cor. */
static const char *k_vs_glow =
    "void main(float3 aPos, float3 aNrm, uniform float4x4 uMVP, uniform float4 uLight, uniform float4 uFog,\n"
    "  float4 out gl_Position : POSITION) {\n"
    "  float4 c = mul(float4(aPos, 1.0), uMVP), o = mul(float4(uLight.xyz, 1.0), uMVP);\n"
    "  float2 r = (c.xy / c.w - o.xy / max(o.w, 1.0)) / uFog.xy;\n"           /* em larguras de contorno */
    "  float2 n = mul(float4(aNrm, 0.0), uMVP).xy * uLight.w / uFog.xy;\n"
    "  float2 d = n + r * (0.15 / (length(r) + 0.001));\n"
    "  c.xy += d * uFog.xy * (c.w / (length(d) + 0.00001));\n"
    "  c.z = (uFog.w - uFog.z * (c.w + 2.0)) * c.w / (c.w + 2.0);\n"
    "  gl_Position = c;\n"
    "}\n";
/* liquido dos tubos (M_BoardLiquid; formula no pk_liquid.h e no VS compilado): aPos.z = 0..1 da altura; aNrm.z = 1 na tampa;
 * aUV.x = (r/R)^8 (menisco). uLight = altura, inclinacao, onda; uFog.x = tempo x 1,5 x 2pi; uCam = camera no espaco do tubo. */
static const char *k_vs_liq =
    "void main(float3 aPos, float3 aNrm, float2 aUV, uniform float4x4 uMVP, uniform float4 uLight, uniform float4 uFog, uniform float3 uCam,\n"
    "  float4 out gl_Position : POSITION, float3 out vH : TEXCOORD0, float out vZ : TEXCOORD2) {\n"
    "  float w = sin(2.0943951 * (aPos.x + 0.37 * aPos.y) + uFog.x) * 0.6\n"
    "          + sin(2.8693213 * (0.41 * aPos.x - aPos.y) - 0.79 * uFog.x) * 0.4;\n"
    "  float s = clamp(uLight.x + uFog.y * (dot(aPos.xy, uLight.yz) + uLight.w * w + aUV.x * 0.06), 0.0, 40.97);\n"
    "  float z = s * aPos.z;\n"
    "  gl_Position = mul(float4(aPos.xy, z, 1.0), uMVP); vZ = gl_Position.w;\n"
    "  float r = abs(dot(aNrm.xy, normalize(uCam.xy - aPos.xy)));\n"
    "  vH = float3(z, s - z, aNrm.z > 0.7 ? 2.0 : r);\n"
    "}\n";
/* cores ja na curva de tom: uTint = cor em cima + RimDark, uCelSh = GlowColor no fundo. Faixa clara no topo (BandBoost 1,3),
 * tampa (TopBoost 0,95) e borda escura. APROXIMACAO: mistura depois da curva; sem veios nem ruido de fluxo (~3000 instrucoes) */
static const char *k_fs_liq =
    FS_ENC "half4 main(float3 vH : TEXCOORD0, float vZ : TEXCOORD2, uniform half4 uTint, uniform half3 uCelSh, uniform float4 uPost) : COLOR {\n"
    "  half g = 1.0 - smoothstep(5.9, 23.7, vH.x);\n"
    "  half3 c = lerp(uTint.rgb, uCelSh, g * 0.8);\n"
    "  half e = lerp(uTint.a, 1.0, smoothstep(0.25, 0.65, vH.z)) * (1.13 - 0.13 * smoothstep(0.1, 0.2, vH.y));\n"
    "  c *= vH.z > 1.2 ? 0.98 : e;\n"
    "  return half4(c, enc(vZ, uPost)); }\n";
/* particulas: disco macio aditivo; aNrm = cor ja multiplicada pelo alfa */
static const char *k_vs_part =
    "void main(float3 aPos, float3 aNrm, float2 aUV, uniform float4x4 uMVP,\n"
    "  float4 out gl_Position : POSITION, float2 out vUV : TEXCOORD0, float3 out vL : TEXCOORD1) {\n"
    "  gl_Position = mul(float4(aPos, 1.0), uMVP); vUV = aUV; vL = aNrm; }\n";
static const char *k_fs_part =
    "half4 main(float2 vUV : TEXCOORD0, half3 vL : TEXCOORD1) : COLOR {\n"
    "  half k = saturate(1.0 - dot(vUV, vUV)); return half4(vL * (k * k), 0.0); }\n";
static const char *k_fs_glow = "float4 main(uniform float4 uTint) : COLOR { return uTint; }\n";

typedef struct {
    GLuint prog;
    GLint  mvp, model, light, amb, dif, tint, usetex, uvscale, cam, fog, fogcol, celsh, grow, post, z, s;
} Prog;
#define NPROG 12
#define PROG_LIQ  10
#define PROG_PART 11
#define PROG_GLOW 9
#define PROG_OUTLINE 8
#define PROG_LIT 4   /* +1 masked, +2 cel */
static Prog g_prog[NPROG];   /* 0 opaco/translucido, 1 masked, 2 video chroma key, 3 quads (uUseTex = corte de alfa) */
static int  g_prog_ok = -1;

static GLuint compile(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type);
    pk_shader_compile(s, type == GL_CG_VERTEX_SHADER_EXT, src);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = "";
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        pk_logf("[WORLD] shader nao compilou: %s", log);
    }
    return s;
}

static int init_progs(void)
{
    if (g_prog_ok >= 0) return g_prog_ok;
    const char *fs[NPROG] = { k_fs_opaque, k_fs_masked, k_fs_chroma, k_fs_quad, k_fs_lit, k_fs_lit_masked, k_fs_cel,
                              k_fs_cel_masked, k_fs_outline, k_fs_glow, k_fs_liq, k_fs_part };
    for (int i = 0; i < NPROG; i++) {
        Prog *p = &g_prog[i];
        p->prog = glCreateProgram();
        GLuint v = compile(GL_CG_VERTEX_SHADER_EXT, i == PROG_LIQ ? k_vs_liq : i == PROG_PART ? k_vs_part : i == PROG_GLOW ? k_vs_glow : i == PROG_OUTLINE ? k_vs_outline : i >= PROG_LIT + 2 ? k_vs_cel : i >= PROG_LIT ? k_vs_lit : k_vs), f = compile(GL_CG_FRAGMENT_SHADER_EXT, fs[i]);
        char nm[24];
        snprintf(nm, sizeof(nm), "world%d v", i);
        pk_shlab_note(v, nm);
        nm[strlen(nm) - 1] = 'f';
        pk_shlab_note(f, nm);
        glAttachShader(p->prog, v);   /* vitaGL: attach antes do bind dos atributos */
        glAttachShader(p->prog, f);
        glBindAttribLocation(p->prog, 0, "aPos");
        if (i < PROG_LIT || i >= PROG_OUTLINE) glBindAttribLocation(p->prog, 1, "aNrm");
        else glBindAttribLocation(p->prog, 1, "aCol");
        glBindAttribLocation(p->prog, 2, "aUV");
        glLinkProgram(p->prog);
        p->mvp = glGetUniformLocation(p->prog, "uMVP");
        p->model = glGetUniformLocation(p->prog, "uModel");
        p->light = glGetUniformLocation(p->prog, "uLight");
        p->amb = glGetUniformLocation(p->prog, "uAmb");
        p->dif = glGetUniformLocation(p->prog, "uDif");
        p->tint = glGetUniformLocation(p->prog, "uTint");
        p->usetex = glGetUniformLocation(p->prog, "uUseTex");
        p->cam = glGetUniformLocation(p->prog, "uCam");
        p->fog = glGetUniformLocation(p->prog, "uFog");
        p->fogcol = glGetUniformLocation(p->prog, "uFogCol");
        p->celsh = glGetUniformLocation(p->prog, "uCelSh");
        p->post = glGetUniformLocation(p->prog, "uPost");
        p->grow = glGetUniformLocation(p->prog, "uGrow");
        p->uvscale = glGetUniformLocation(p->prog, "uUVScale");
        p->z = glGetUniformLocation(p->prog, "uZ");
        p->s = glGetUniformLocation(p->prog, "uS");
    }
    glUseProgram(0);
    g_prog_ok = 1;
    pk_logf("[WORLD] shaders prontos");
    pk_logf("[UNIMPLEMENTED] BaseM_ChromaKey: key de verde aproximado (logica real no shader compilado do material)");
    return 1;
}

static void perspective(float fovy_deg, float aspect, float zn, float zf, float m[16])
{
    float f = 1.0f / tanf(fovy_deg * 0.5f * 3.14159265f / 180.0f);
    memset(m, 0, 16 * sizeof(float));
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (zf + zn) / (zn - zf);
    m[11] = -1.0f;
    m[14] = 2.0f * zf * zn / (zn - zf);
}

static void use_prog(PkWorld *w, int pi, const float *light)
{
    const Prog *p = &g_prog[pi];
    static const float amb_on[3] = { 0.42f, 0.38f, 0.44f }, dif_on[3] = { 0.75f, 0.70f, 0.66f };
    static const float amb_off[3] = { 1.0f, 1.0f, 1.0f }, dif_off[3] = { 0.0f, 0.0f, 0.0f };
    glUseProgram(p->prog);
    glUniform3fv(p->light, 1, light);
    glUniform3fv(p->amb, 1, w->lighting ? amb_on : amb_off);
    glUniform3fv(p->dif, 1, w->lighting ? dif_on : dif_off);
    static const float one[2] = { 1.0f, 1.0f };
    glUniform2fv(p->uvscale, 1, pi == 2 ? w->video_uv : one);
}

/* conjunto de luz carregado e luz ligada (Triangulo desliga: textura pura) */
static int lit_on(const PkWorld *w) { return w->lset >= 0 && w->lighting && !(g_bench.flags & BF_NOLIT); }

static const PkFog *cur_fog(const PkWorld *w)
{
    static const PkFog none = { 0.0f, 1.0f, 1.0f, { 0.0f, 0.0f, 0.0f } };
    return w->lfog >= 0 ? &pk_fogs[w->lfog] : &none;
}

static void use_prog_lit(PkWorld *w, int pi)
{
    const Prog *p = &g_prog[pi];
    const PkFog *f = cur_fog(w);
    float t0 = -(w->cam[2] - f->height) / f->half, ex = pk_light_exposure(w->lset), k = w->lfog >= 0 ? 1.0f / f->scale : 0.0f;
    float fog[4] = { t0, 0.05f / f->half, 0.0f, exp2f(t0) };
    float col[4] = { f->rgb[0] * ex, f->rgb[1] * ex, f->rgb[2] * ex, 0.0f }, s[3] = { w->proj[0] * k, w->proj[1] * k, k };
    glUseProgram(p->prog);
    glUniform3fv(p->s, 1, s);
    glUniform4fv(p->fog, 1, fog);
    glUniform4fv(p->fogcol, 1, col);
    if (pi >= PROG_LIT + 2) glUniform3fv(p->celsh, 1, pk_cel_shadow);
}

/* neblina da Fam em video e dos sprites recortados: constante no objeto (no original o M_Fog passa por eles como pelo resto da
 * cena; a cor deles nao recebe luz: Unlit). Aqui a cor ja esta na tela: tela' = tela x mul + add (APROXIMACAO: expoente 1/2,2
 * no lugar da curva para o que e atenuado). mul = 1, add = 0 sem neblina. */
static void fog_flat(const PkWorld *w, const float p[3], float *mul, float add[3])
{
    *mul = 1.0f;
    add[0] = add[1] = add[2] = 0.0f;
    if (!lit_on(w) || w->lfog < 0) return;
    const PkFog *f = &pk_fogs[w->lfog];
    float d[3] = { p[0] - w->cam[0], p[1] - w->cam[1], p[2] - w->cam[2] };
    float ec = exp2f(-(w->cam[2] - f->height) / f->half), ep = exp2f(-(p[2] - f->height) / f->half);
    float D = fabsf(d[2]) >= 0.05f ? fabsf(ep - ec) / fabsf(d[2] / f->half) : 0.693147f * ep;
    float k = 1.0f - D < 0.00001f ? 0.00001f : 1.0f - D;
    float A = exp2f(log2f(k) * sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / f->scale);
    if (A > 1.0f) A = 1.0f;
    float e = pk_light_exposure(w->lset) * (1.0f - A), m = 0.0f;
    for (int c = 0; c < 3; c++) {
        float x = f->rgb[c] * e;
        add[c] = x * (x * 74.868569f + 2.683206f) / (x * (x * 73.18917f + 15.67437f) + 1.0f);
        if (add[c] > m) m = add[c];
    }
    *mul = powf(A, 1.0f / 2.2f) * (1.0f - m);
}

/* depois de use_prog nos programas 2 e 3 */
static void set_fog_flat(const Prog *p, const float add[3])
{
    static const float z[3] = { 0.0f, 0.0f, 0.0f };
    glUniform3fv(p->amb, 1, add);
    glUniform3fv(p->dif, 1, z);
}

static GLuint white_tex(void)
{
    static GLuint t;
    if (!t) {
        uint8_t px[8 * 8 * 4];
        memset(px, 255, sizeof(px));
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    return t;
}

/* so com a camera a menos de 0,25 cm e 0,05 grau de uma das vistas calculadas (o light_bake cobre isso), luz da partida e FOV 70 */
static int pvs_view(const PkWorld *w, const float cam[16], float fov_h)
{
    if (!w->pvs_tab || w->lset != PKL_MAIN || fov_h > 70.01f) return -1;
    float l = sqrtf(cam[0] * cam[0] + cam[1] * cam[1] + cam[2] * cam[2]), r = sqrtf(cam[4] * cam[4] + cam[5] * cam[5] + cam[6] * cam[6]);
    if (fabsf(cam[6]) > 0.005f * r) return -1;   /* sem inclinacao lateral */
    for (int v = 0; v < PK_PVS_VIEWS; v++) {
        const float *p = w->pvs.pos[v], *f = w->pvs.fwd[v];
        if (fabsf(cam[12] - p[0]) <= 0.25f && fabsf(cam[13] - p[1]) <= 0.25f && fabsf(cam[14] - p[2]) <= 0.25f &&
            fabsf(cam[0] / l - f[0]) + fabsf(cam[1] / l - f[1]) + fabsf(cam[2] / l - f[2]) < 0.0008f) return v;
    }
    return -1;
}

static void pvs_load(PkWorld *w, uint32_t at)
{
    PkPvsHead h;
    if (pk_file_read_at(w->lf, at, &h, sizeof(h)) != 0 || h.nview != PK_PVS_VIEWS) return;
    size_t nb = (size_t)w->lf_inst * 4, nt = (size_t)h.nsec * PK_PVS_VIEWS * 8;
    int64_t off = (int64_t)at + (int64_t)sizeof(h);
    w->pvs_base = malloc(nb);
    void *t = malloc(nt);
    int ok = w->pvs_base && t && pk_file_read_at(w->lf, off, w->pvs_base, nb) == 0 && pk_file_read_at(w->lf, off + (int64_t)nb, t, nt) == 0;
    off += (int64_t)(nb + nt);
    glGenBuffers(PK_PVS_VIEWS, w->pvs_ibo);
    uint32_t tot = 0;
    for (int v = 0; v < PK_PVS_VIEWS && ok; v++) {
        size_t n = ((size_t)h.nidx[v] * 2 + 3) & ~(size_t)3;
        void *b = malloc(n + 4);
        ok = b && pk_file_read_at(w->lf, off, b, n) == 0;
        if (ok) {
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, w->pvs_ibo[v]);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(n + 4), b, GL_STATIC_DRAW);
        }
        free(b);
        off += (int64_t)n;
        tot += h.nidx[v] / 3;
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    if (ok) { w->pvs = h; w->pvs_tab = t; } else free(t);
    pk_logf("[LIGHT] listas de triangulos visiveis: %s (%u secoes, %u triangulos em %d vistas)", ok ? "ok" : "falhou", (unsigned)h.nsec, (unsigned)tot, PK_PVS_VIEWS);
}

/* a lista da celula so vale para a instancia na posicao da cena (ator deslocado ou girado: malha inteira) */
static int at_home(const Inst *in)
{
    if (!in->owner) return 1;
    int d = memcmp(&in->m[12], in->base, sizeof(in->base));
    for (int k = 0; k < 9; k++) d |= in->bm[k] != in->m[k / 3 * 4 + k % 3];
    return !d;
}

/* part: 0 tudo, 1 so o que pode ficar guardado, 2 so o video (muda a cada quadro) */
static void draw_pass(PkWorld *w, int translucent, int part, const unsigned char *vis, const float vp[16], const float *light)
{
    int cur = -1;
    for (int i = 0; i < w->ninst; i++) {
        if (!vis[i]) continue;
        const Inst *in = &w->inst[i];
        const MeshEntry *e = &w->meshes[in->mesh];
        int bound = 0;
        GLuint ibo = 0;
        float mvp[16];
        int cell = w->view < 0 && w->vd_on && in->first >= 0 && at_home(in);
        for (int s = 0; s < e->nsec; s++) {
            const PkMeshSection *sec = &e->secs[s];
            const uint32_t *pv = w->view >= 0 && in->first >= 0 ? w->pvs_tab[(uint32_t)w->view * w->pvs.nsec + w->pvs_base[in->scene] + (uint32_t)s] : NULL;
            if (pv && !pv[1]) continue;
            if (pv && pv[1] == 0xFFFFFFFFu) pv = NULL;
            int mi = -1;
            if (sec->material >= 0 && sec->material < PK_SCENE_MAX_OVER && in->over[sec->material] >= 0)
                mi = in->over[sec->material];
            else if (sec->material >= 0 && sec->material < e->nmats)
                mi = e->mats[sec->material];
            const MatEntry *m = mi >= 0 ? &w->mats[mi] : NULL;
            int blend = m ? m->blend : 0;
            if ((blend >= 2) != translucent) continue;
            int is_video = m && m->video;
            if (part && (part == 2) != is_video) continue;
            if (is_video && (g_bench.flags & BF_NOVIDEO)) continue;
            if (is_video && !w->video_tex) continue;   /* video ainda sem frame */
            int has_tex = m && m->tex >= 0;
            int pi = is_video ? 2 : (blend == 1 && has_tex && w->texs[m->tex].alpha) ? 1 : 0;
            if (pi == 1 && (g_bench.flags & BF_NOCUT)) pi = 0;
            int lit = lit_on(w), emi = (lit && m && m->emissive) || in->emi_on;
            if (emi) pi = 0;
            int outl = m && m->outline;
            if (outl && (g_bench.flags & BF_NOOUTLINE)) continue;
            if (outl) pi = PROG_OUTLINE;
            if (lit && !is_video && !emi && !outl && !(m && m->unlit) && in->first >= 0) pi += PROG_LIT + (in->cdepth ? 2 : 0);
            if (pi != cur) {
                if (outl) glUseProgram(g_prog[pi].prog);
                else if (pi >= PROG_LIT) use_prog_lit(w, pi);
                else {
                    if (lit) w->lighting = 0;   /* sem luz: cor da textura */
                    use_prog(w, pi, light);
                    if (lit) w->lighting = 1;
                }
                cur = pi;
                bound = 0;
            }
            unsigned vi = 0;
            uint32_t vf = 0, vn = 0;
            int vl = cell && pk_visdraw_section(w->vd, in->scene, e->bake, s, (uint32_t)sec->first_index, (uint32_t)sec->num_tris * 3, &vi, &vf, &vn);
            if (vl && !vn) continue;
            const Prog *p = &g_prog[pi];
            float q[4] = { w->post.focal * 0.498f, emi && !in->emi_on ? 0.50196f : 0.0f, 0.0f, 0.0f };
            if (!w->post_on || translucent) { q[0] = NO_FOCUS; q[1] = blend >= 2 ? m->opac : 1.0f; }
            else if (is_video) { q[0] = NO_FOCUS; q[1] = 2.0f / 255.0f; }
            glUniform4fv(p->post, 1, q);
            if (emi && !in->emi_on) for (int k = 0; k < 3; k++) w->post.emi[k] = m->emi[k] * pk_light_exposure(w->lset);
            if (!bound) {
                pk_mat4_mul(vp, in->m, mvp);
                if (in->emi_on) for (int k = 0; k < 12; k++) mvp[k] *= in->emi[3];
                glUniformMatrix4fv(p->mvp, 1, GL_FALSE, mvp);
                if (pi >= PROG_LIT && !outl) {
                    const PkFog *f = cur_fog(w);
                    float k = -1.0f / f->half, z[4] = { in->m[2] * k, in->m[6] * k, in->m[10] * k, (in->m[14] - f->height) * k };
                    glUniform4fv(p->z, 1, z);
                } else glUniformMatrix4fv(p->model, 1, GL_FALSE, in->m);
                glBindBuffer(GL_ARRAY_BUFFER, e->vbo[0]);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0);
                if (pi >= PROG_LIT && !outl) {
                    glBindBuffer(GL_ARRAY_BUFFER, w->lvbo);
                    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 0, (const void *)(uintptr_t)((size_t)in->first * 4));
                } else {
                    glBindBuffer(GL_ARRAY_BUFFER, e->vbo[1]);
                    glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, 4, 0);
                }
                glBindBuffer(GL_ARRAY_BUFFER, e->vbo[2]);
                glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, 0);
                bound = 1;
                ibo = 0;
            }
            GLuint want = pv ? w->pvs_ibo[w->view] : vl ? vi : e->ibo;
            if (want != ibo) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo = want);
            if (is_video) glBindTexture(GL_TEXTURE_2D, w->video_tex);
            else if (!outl) glBindTexture(GL_TEXTURE_2D, has_tex && !emi ? w->texs[m->tex].tex.gl_id : white_tex());
            float tint[4] = { 0.8f, 0.8f, 0.8f, 1.0f };
            if (is_video) {
                float mul, add[3];
                fog_flat(w, (float[3]){ 0.0f, -200.0f, 170.0f }, &mul, add);   /* PlaneMovie do BP_BT0000 */
                set_fog_flat(p, add);
                static int s_log;
                if (w->lfog >= 0 && !s_log++) pk_logf("[LIGHT] neblina na Fam: x %.3f + %.3f %.3f %.3f", (double)mul, (double)add[0], (double)add[1], (double)add[2]);
                tint[0] = tint[1] = tint[2] = 0.95f * mul;   /* Brightness, Saturation */
                tint[3] = -0.05f;
            }
            else if (m) { memcpy(tint, m->tint, sizeof(tint)); tint[3] = blend >= 2 ? m->opac : 1.0f; }
            if (in->emi_on) pk_light_tonemap(in->emi, tint);
            else if (emi) {
                float ex = pk_light_exposure(w->lset), c[3] = { m->emi[0] * ex, m->emi[1] * ex, m->emi[2] * ex };
                pk_light_tonemap(c, tint);
            } else if (pi >= PROG_LIT) {
                for (int k = 0; k < 3; k++) tint[k] = m ? m->lin[k] : 0.6f;
                if (pi >= PROG_LIT + 2) {
                    const float *ct = pk_cel_tint[w->lset == PKL_SEARCH];
                    float k = w->srs_scale > 0.0f ? w->srs_scale : 1.0f;   /* SrsTintScale do visual por nivel */
                    for (int j = 0; j < 3; j++) tint[j] *= ct[j] * k;
                    static int s_srs;
                    if (m && m->srs && !s_srs) { s_srs = 1; pk_logf("[UNIMPLEMENTED] cel com Specular bit 0: %s", m->path); }
                }
            }
            if (pi >= PROG_LIT && pi < PROG_OUTLINE) {   /* o que multiplica a luz (raiz quarta de luz / 256) */
                float ex = pk_light_exposure(w->lset) * (pi >= PROG_LIT + 2 ? 1.0f : 256.0f);
                for (int k = 0; k < 3; k++) tint[k] *= ex;
            }
            if (outl) {
                /* triangulos da UE: (b - a) x (c - a) aponta contra a normal; det das linhas x, y, w diz o sentido na tela */
                float det = mvp[0] * (mvp[5] * mvp[11] - mvp[9] * mvp[7]) - mvp[4] * (mvp[1] * mvp[11] - mvp[9] * mvp[3]) +
                            mvp[8] * (mvp[1] * mvp[7] - mvp[5] * mvp[3]);
                glEnable(GL_CULL_FACE);
                glFrontFace(GL_CCW);
                glCullFace(det > 0.0f ? GL_FRONT : GL_BACK);
                glUniform1f(p->grow, 1.0f / sqrtf(in->m[0] * in->m[0] + in->m[1] * in->m[1] + in->m[2] * in->m[2]));
            } else glUniform4fv(p->tint, 1, tint);
            int nidx = pv ? (int)pv[1] : vl ? (int)vn : sec->num_tris * 3;
            if (pv) glDrawElements(GL_TRIANGLES, nidx, GL_UNSIGNED_SHORT, (const void *)(uintptr_t)((size_t)pv[0] * 2));
            else if (vl) glDrawElements(GL_TRIANGLES, nidx, GL_UNSIGNED_SHORT, (const void *)(uintptr_t)((size_t)vf * 2));
            else glDrawElements(GL_TRIANGLES, nidx, e->is32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT,
                                (const void *)(uintptr_t)((size_t)sec->first_index * (e->is32 ? 4 : 2)));
            if (outl) glDisable(GL_CULL_FACE);
            w->st.draws++;
            w->st.tris += nidx / 3;
        }
    }
}

/* contornos pedidos no quadro: mesma mistura dos translucidos; sem gravar profundidade */
static void draw_glow(PkWorld *w, const float vp[16], const float pr[16])
{
    const Prog *p = &g_prog[PROG_GLOW];
    if (!w->nglow || !p->prog) return;
    glUseProgram(p->prog);
    for (int g = 0; g < w->nglow; g++) {
        const PkGlow *q = &w->glow[g];
        for (int i = 0; i < w->ninst; i++) {
            const Inst *in = &w->inst[i];
            if (in->owner != q->owner || in->hidden || in->off) continue;
            const MeshEntry *e = &w->meshes[in->mesh];
            if (!e->ok) continue;
            float mvp[16], inv = 1.0f / sqrtf(in->m[0] * in->m[0] + in->m[1] * in->m[1] + in->m[2] * in->m[2]);
            float l[4] = { e->bounds[0], e->bounds[1], e->bounds[2], inv }, f[4];
            f[1] = q->px * 2.0f / 1080.0f;
            f[0] = q->px * 2.0f / 1920.0f;
            f[2] = pr[10];
            f[3] = pr[14];
            pk_mat4_mul(vp, in->m, mvp);
            glUniformMatrix4fv(p->mvp, 1, GL_FALSE, mvp);
            glUniform4fv(p->light, 1, l);
            glUniform4fv(p->fog, 1, f);
            glUniform4fv(p->tint, 1, q->color);
            glBindBuffer(GL_ARRAY_BUFFER, e->vbo[0]);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, 0);
            glBindBuffer(GL_ARRAY_BUFFER, e->vbo[1]);
            glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, 4, 0);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, e->ibo);
            for (int s = 0; s < e->nsec; s++) {
                glDrawElements(GL_TRIANGLES, e->secs[s].num_tris * 3, e->is32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT,
                               (const void *)(uintptr_t)((size_t)e->secs[s].first_index * (e->is32 ? 4 : 2)));
                w->st.draws++;
                w->st.tris += (uint32_t)e->secs[s].num_tris;
            }
        }
    }
}

void pk_world_set_glow(PkWorld *w, const PkGlow *g, int n)
{
    w->nglow = n < 0 ? 0 : n > PK_WORLD_GLOWS ? PK_WORLD_GLOWS : n;
    if (w->nglow) memcpy(w->glow, g, sizeof(*g) * (size_t)w->nglow);
}

static void draw_quads(PkWorld *w, int translucent, const float vp[16], const float *light)
{
    static const float ident[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static const float nrm[6][3] = { { 0, -1, 0 }, { 0, -1, 0 }, { 0, -1, 0 }, { 0, -1, 0 }, { 0, -1, 0 }, { 0, -1, 0 } };
    int bound = 0;
    for (int i = 0; i < w->nquads; i++) {
        const PkWorldQuad *q = &w->quads[i];
        if ((q->translucent != 0) != translucent) continue;
        GLuint tex = q->gl_tex;
        if (!tex && q->tex) {
            int ti = get_tex(w, q->tex);
            if (ti >= 0) tex = w->texs[ti].tex.gl_id;
        }
        if (!tex) continue;
        const Prog *p = &g_prog[3];
        if (!bound) {
            int lit = w->lighting;
            w->lighting = 0;   /* sem luz: vL = 1 */
            use_prog(w, 3, light);
            w->lighting = lit;
            glUniformMatrix4fv(p->mvp, 1, GL_FALSE, vp);
            glUniformMatrix4fv(p->model, 1, GL_FALSE, ident);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            bound = 1;
        }
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, q->xyz);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nrm);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, q->uv);
        glBindTexture(GL_TEXTURE_2D, tex);
        float mul = 1.0f, add[3] = { 0.0f, 0.0f, 0.0f };
        if (!translucent) {
            float c[3] = { 0.0f, 0.0f, 0.0f };
            for (int v = 0; v < 6; v++)
                for (int k = 0; k < 3; k++) c[k] += q->xyz[v][k] / 6.0f;
            fog_flat(w, c, &mul, add);
        }
        set_fog_flat(p, add);
        float qc[4] = { q->color[0] * mul, q->color[1] * mul, q->color[2] * mul, q->color[3] };
        glUniform4fv(p->tint, 1, qc);
        float pq[4] = { NO_FOCUS, 0.0f, 1.0f, 0.0f };
        if (w->post_on && !translucent) {
            pq[2] = 0.0f;
            if (q->stencil) pq[1] = (float)q->stencil * 2.0f / 255.0f;
            else pq[0] = w->post.focal * 0.498f;
        }
        glUniform4fv(p->post, 1, pq);
        glUniform1f(p->usetex, translucent ? 0.004f : 0.33f);
        if (q->nodepth && w->post.nrect > 0) {
            /* so nos retangulos (fora deles a profundidade guardada e 0): em vez de desligar o teste, fica logo depois do plano
             * proximo, na frente de tudo; nao grava profundidade, como sem o teste */
            float nv[16];
            memcpy(nv, vp, sizeof(nv));
            for (int k = 0; k < 4; k++) nv[k * 4 + 2] = -0.9999f * vp[k * 4 + 3];
            glUniformMatrix4fv(p->mvp, 1, GL_FALSE, nv);
            glDepthMask(GL_FALSE);
            glDrawArrays(GL_TRIANGLES, 0, 6);
            glDepthMask(translucent ? GL_FALSE : GL_TRUE);
            glUniformMatrix4fv(p->mvp, 1, GL_FALSE, vp);
        } else {
            if (q->nodepth) glDisable(GL_DEPTH_TEST);
            glDrawArrays(GL_TRIANGLES, 0, 6);
            if (q->nodepth) glEnable(GL_DEPTH_TEST);
        }
        w->st.draws++;
        w->st.tris += 2;
    }
}

/* cilindro de raio 1,04 (SM_BoardLiquid_Wave tem 720 triangulos): aqui 16 lados e tampa em 2 aneis = 80 */
#define LIQ_N 16
static void liquid_mesh(PkWorld *w)
{
    float v[(LIQ_N + 1) * 4 + 1][8];
    uint16_t ix[LIQ_N * 15];
    int n = 0, k = 0;
    for (int r = 0; r < 4; r++)   /* lado embaixo, lado em cima, tampa fora, tampa no meio */
        for (int i = 0; i <= LIQ_N; i++, n++) {
            float a = 6.2831853f * (float)i / LIQ_N, q = r == 3 ? 0.52f : 1.04f;
            float t[8] = { q * cosf(a), q * sinf(a), r ? 1.0f : 0.0f, r < 2 ? cosf(a) : 0.0f, r < 2 ? sinf(a) : 0.0f, r < 2 ? 0.0f : 1.0f,
                           r == 3 ? 0.004f : r ? 1.0f : 0.0f, 0.0f };
            memcpy(v[n], t, sizeof(t));
        }
    float c[8] = { 0, 0, 1, 0, 0, 1, 0, 0 };
    memcpy(v[n], c, sizeof(c));
    for (int i = 0; i < LIQ_N; i++) {
        for (int r = 0; r < 4; r += 2) {
            int a = r * (LIQ_N + 1) + i, b = a + LIQ_N + 1;
            int t[6] = { a, a + 1, b + 1, a, b + 1, b };
            for (int j = 0; j < 6; j++) ix[k++] = (uint16_t)t[j];
        }
        ix[k++] = (uint16_t)(3 * (LIQ_N + 1) + i);
        ix[k++] = (uint16_t)(3 * (LIQ_N + 1) + i + 1);
        ix[k++] = (uint16_t)n;
    }
    glGenBuffers(1, &w->liq_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, w->liq_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
    glGenBuffers(1, &w->liq_ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, w->liq_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(ix), ix, GL_STATIC_DRAW);
}

static void draw_liquid(PkWorld *w, const float vp[16])
{
    /* MI_BoardLiquid_*: Rate, RimDark, Color, GlowColor */
    static const float k[2][8] = { { 10.0f, 0.75f, 0.73791f, 0.043735f, 0.226966f, 0.92158f, 0.47932f, 0.67954f },
                                   { 8.0f, 0.65f, 0.0015176f, 0.651406f, 0.323143f, 0.47932f, 0.955973f, 0.838799f } };
    const Prog *p = &g_prog[PROG_LIQ];
    int on = 0;
    for (int i = 0; i < 2; i++) {
        if (!w->liq[i] || !p->prog || w->liqo[i].height <= 0.05f) continue;
        const Inst *in = &w->inst[w->liq[i] - 1];
        if (in->hidden || in->lvl_off || other_floor(in, w->cam[2])) continue;
        const PkLiqOut *o = &w->liqo[i];
        float mvp[16], ex = pk_light_exposure(w->lset >= 0 ? w->lset : PKL_MAIN), a[3], b[3], t[4];
        for (int j = 0; j < 3; j++) { a[j] = k[i][2 + j] * k[i][0] * ex; b[j] = k[i][5 + j] * k[i][0] * ex; }
        pk_light_tonemap(a, t);
        pk_light_tonemap(b, b);
        t[3] = powf(k[i][1], 1.0f / 2.2f);
        float l[4] = { o->height, o->slope[0], o->slope[1], o->wave }, f[4] = { w->liq_t * 9.424778f, o->k, 0.0f, 0.0f }, c[3];
        for (int j = 0; j < 3; j++)
            c[j] = (w->cam[0] - in->m[12]) * in->m[j * 4] + (w->cam[1] - in->m[13]) * in->m[j * 4 + 1] + (w->cam[2] - in->m[14]) * in->m[j * 4 + 2];
        if (!on++) {
            glUseProgram(p->prog);
            if (!w->liq_vbo) liquid_mesh(w);
            glBindBuffer(GL_ARRAY_BUFFER, w->liq_vbo);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, 0);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 32, (const void *)12);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 32, (const void *)24);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, w->liq_ibo);
        }
        pk_mat4_mul(vp, in->m, mvp);
        glUniformMatrix4fv(p->mvp, 1, GL_FALSE, mvp);
        glUniform4fv(p->light, 1, l);
        glUniform4fv(p->fog, 1, f);
        glUniform3fv(p->cam, 1, c);
        glUniform4fv(p->tint, 1, t);
        glUniform3fv(p->celsh, 1, b);
        float q[4] = { w->post_on ? w->post.focal * 0.498f : NO_FOCUS, w->post_on ? 0.0f : 1.0f, 0.0f, 0.0f };
        glUniform4fv(p->post, 1, q);
        glDrawElements(GL_TRIANGLES, LIQ_N * 15, GL_UNSIGNED_SHORT, 0);
        w->st.draws++;
        w->st.tris += LIQ_N * 5;
    }
}

static void draw_points(PkWorld *w, const float vp[16], const float cam[16])
{
    static float pos[PK_WORLD_POINTS * 6][3], col[PK_WORLD_POINTS * 6][3], uv[PK_WORLD_POINTS * 6][2];
    static const float cn[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    const Prog *p = &g_prog[PROG_PART];
    if (w->npts <= 0 || !p->prog) return;
    int n = 0;
    for (int i = 0; i < w->npts; i++) {
        const PkFxPoint *q = &w->pts[i];
        for (int v = 0; v < 6; v++, n++) {
            for (int c = 0; c < 3; c++) {
                pos[n][c] = q->pos[c] + q->size * 0.5f * (cn[v][0] * cam[4 + c] + cn[v][1] * cam[8 + c]);
                col[n][c] = q->color[c] * q->color[3];
            }
            uv[n][0] = cn[v][0];
            uv[n][1] = cn[v][1];
        }
    }
    glUseProgram(p->prog);
    glUniformMatrix4fv(p->mvp, 1, GL_FALSE, vp);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, pos);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, col);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, uv);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);   /* o alfa e do pk_post */
    glDrawArrays(GL_TRIANGLES, 0, n);
    w->st.draws++;
    w->st.tris += (uint32_t)n / 3;
}

void pk_world_set_points(PkWorld *w, const PkFxPoint *p, int n)
{
    w->pts = p;
    w->npts = p ? (n > PK_WORLD_POINTS ? PK_WORLD_POINTS : n) : 0;
}

int pk_world_find(const PkWorld *w, int owner, const char *mesh, int nth)
{
    for (int i = 0; owner && i < w->ninst; i++)
        if (w->inst[i].owner == owner && (!mesh || strstr(w->meshes[w->inst[i].mesh].path, mesh)) && !nth--) return i;
    return -1;
}

const char *pk_world_inst_mesh(const PkWorld *w, int i) { return w->meshes[w->inst[i].mesh].path; }

int pk_world_liquid_seen(const PkWorld *w) { return w->liq_seen; }

const float *pk_world_inst_matrix(const PkWorld *w, int i) { return w->inst[i].m; }
void pk_world_inst_off(PkWorld *w, int i, int off) { w->inst[i].off = off; }
void pk_world_inst_emissive(PkWorld *w, int i, const float rgb[3], float scale)
{
    Inst *in = &w->inst[i];
    in->emi_on = 1;
    for (int k = 0; k < 3; k++) in->emi[k] = rgb[k] * pk_light_exposure(w->lset);
    in->emi[3] = scale;
}

void pk_world_set_liquid(PkWorld *w, const int inst[2], const PkLiqOut o[2], float time)
{
    for (int i = 0; i < 2; i++) w->liq[i] = inst[i] + 1;
    memcpy(w->liqo, o, sizeof(w->liqo));
    w->liq_t = time;
}

void pk_world_set_post(PkWorld *w, float focal, float coc, float vignette, int quality)
{
    if (!w) return;
    w->post.focal = focal;   /* tambem sem desfoque: o visual por nivel tira a profundidade dele */
    w->post.coc = coc;
    w->post.vignette = vignette;
    w->post.quality = quality;
    w->post.event000 = w->lset == PKL_EVENT000;
}

void pk_world_set_post_fx(PkWorld *w, const PkCamFx *f, float cam_fade, int mosaic)
{
    if (!w) return;
    w->post.time = f->time;
    w->post.nega = f->nega;
    w->post.zoom = f->zoom;
    w->post.shift = f->shift;
    w->post.lens = f->lens;
    int bl = g_bench.flags & BF_LOOK2 ? 2 : g_bench.flags & BF_LOOK3 ? 3 : g_bench.flags & BF_LOOK4 ? 4 : 0, look = bl ? bl : f->look;
    w->post.look_mode = bl ? 1 : f->look_mode;
    w->post.look = look && pk_look_load(w->ios, look, w->post.look_mode) ? look : 0;
    w->post.look_a = bl ? 1.0f : f->look_a * (1.0f - cam_fade);
    w->post.mosaic = mosaic;
    /* L3 na partida: SrsTintScale 0,1 e ScreenDarkAdd 0,55 */
    float l3 = w->post.look == 3 && f->look_mode == 1 ? f->look_a : 0.0f;
    w->srs_scale = 1.0f - 0.9f * l3;
    w->post.dark_add = 1.0f + f->dark_ext + (f->dark == 2 ? 0.5f : 0.0f) * (1.0f - l3) + 0.55f * l3 + 0.05f * sinf(f->time * 3.14159265f);
    w->post.dark_mul = f->dark == 2 ? 0.934f : 1.0f;
    w->post.radial = f->rad;
    memcpy(w->post.center, f->rad_c, sizeof(w->post.center));
    w->post.drunk = pk_camfx_drunk(f);
    w->post.drunk_uv = f->drunk_uv;
    if (w->post.drunk && !w->post_tried) {
        w->post_tried = 1;
        PkTexture n;
        int a = pk_texture_load_bc5(w->ios, "PUKEY_GODDESS_SHOT_TRICK/Content/_Fab/ExampleContent/Effects/Textures/T_WaterNormal.uasset", &n);
        int b = get_tex(w, "/Game/Bacchus/Gameplay/MainGame/Other/T_DrunkPostProcessMask");
        int d = get_tex(w, "/Game/Bacchus/Art/bb3894f3e9c831c2");
        if (d >= 0) w->dark_tex = w->texs[d].tex.gl_id;
        else pk_logf("[POST] sem a mascara da escuridao");
        if (a == 0) w->post.tex_wave = n.gl_id;
        if (b >= 0) w->post.tex_mask = w->texs[b].tex.gl_id;
        if (a < 0 || b < 0) pk_logf("[POST] embriaguez sem textura (%d %d): efeito desligado", a, b);
    }
    if (!w->post.tex_wave || !w->post.tex_mask) w->post.drunk = NULL;
    w->post.tex_dark = f->dark ? w->dark_tex : 0;
}

void pk_world_set_quads(PkWorld *w, const PkWorldQuad *q, int n)
{
    if (!w) return;
    w->quads = q;
    w->nquads = q ? n : 0;
}

int pk_world_preload(PkWorld *w, const char *tex)
{
    return w && tex && get_tex(w, tex) >= 0 ? 0 : -1;
}

int pk_world_feed(PkWorld *w, const char *tex, int load)
{
    char p[256];
    for (int i = 0; i < w->ntex; i++) if (!strcmp(w->texs[i].path, tex) && !w->texs[i].gone) { w->texs[i].used = g_wframe; return 2; }
    pk_game_path_to_ios(tex, p, sizeof(p));
    if (!pk_texture_ready(p, tex_side(w, tex))) { pk_texture_prefetch(w->ios, p, tex_side(w, tex)); return 0; }
    if (load) get_tex(w, tex);
    return load;
}

/* na tela preta da carga: na 1a vez de cada versao os shaders sao compilados (segundos no Vita real) e paravam o 1o quadrinho */
void pk_world_warm(PkWorld *w, int level)
{
    int h0, m0, h1, m1;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    if (!w) return;
    pk_shcache_stats(&h0, &m0);
    init_progs();
    pk_post_warm();
    pk_ui_burn_warm();
    if (level >= 2 && level <= 4) pk_look_load(w->ios, level, 1);
    pk_shcache_stats(&h1, &m1);
    pk_logf("[WORLD] shaders da cena em %u ms: %d do cache, %d compilados", (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000), h1 - h0, m1 - m0);
}

static void draw_state(void)
{
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
}

static void draw_scene(PkWorld *w, int part, const unsigned char *vis, const float vp[16], const float pr[16], const float cam[16], const float *light)
{
    draw_state();
    if (!(g_bench.flags & BF_NOMESH)) draw_pass(w, 0, part, vis, vp, light);
    draw_liquid(w, vp);
    draw_quads(w, 0, vp, light);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    if (w->post_on) glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);   /* o alfa e do pk_post */
    if (!(g_bench.flags & (BF_NOMESH | BF_NOBLEND))) draw_pass(w, 1, 0, vis, vp, light);
    if (w->post_on) {   /* translucidos entram depois do desfoque (TranslucencyPass AfterDOF): o quad zera o fator no alfa */
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
    }
    draw_glow(w, vp, pr);
    draw_quads(w, 1, vp, light);
    draw_points(w, vp, cam);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
}

/* ---- cena fixa ----
 * Mesma camera e mesmas malhas do quadro anterior (chave = conteudo de tudo o que o desenho delas usa): no 2o quadro igual as malhas
 * opacas vao para uma textura (cor + profundidade, pk_post_static_*) e dali em diante so se redesenha o que se mexe. Se tambem
 * o que se mexe ficou igual (video a 24-30 quadros/s, menu de pausa), a cena e os passes de foco e brilho do quadro anterior valem
 * inteiros. Nada e aproximado: chave diferente = desenha tudo. */
static uint64_t mix(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    for (; n >= 4; n -= 4, b += 4) {
        uint32_t v;
        memcpy(&v, b, 4);
        h = (h ^ v) * 0x100000001B3ull;
        h ^= h >> 29;
    }
    for (; n; n--) h = (h ^ *b++) * 0x100000001B3ull;
    return h;
}

/* 0 desenha tudo, 1 monta a cena guardada e usa, 2 usa, 3 quadro igual ao anterior */
static int scene_cached(PkWorld *w, const unsigned char *vis, const float cam[16], float fov_h, float aspect)
{
    int on = !g_bench.on || (g_bench.flags & BF_CACHE), rep = !g_bench.on || (g_bench.flags & BF_SAME);
    uint64_t h = 0xCBF29CE484222325ull;
    float f[4] = { fov_h, aspect, w->post.focal, w->srs_scale };
    int k[6] = { w->lset, w->lfog, w->lighting, w->view, (int)g_bench.flags, pk_post_static_gen() };
    h = mix(mix(mix(h, cam, 16 * sizeof(float)), f, sizeof(f)), k, sizeof(k));
    for (int i = 0; i < w->ninst; i++) {
        if (!vis[i]) continue;
        const Inst *in = &w->inst[i];
        h = mix(mix(mix(h, &i, sizeof(i)), in->m, sizeof(in->m)), in->over, sizeof(in->over));
        if (in->emi_on) h = mix(h, in->emi, sizeof(in->emi));
    }
    uint64_t d = mix(mix(mix(h, &w->video_tex, sizeof(w->video_tex)), w->video_uv, sizeof(w->video_uv)), &w->nquads, sizeof(w->nquads));
    for (int i = 0; i < w->nquads; i++) {
        const PkWorldQuad *q = &w->quads[i];
        d = mix(mix(d, &q->gl_tex, sizeof(*q) - offsetof(PkWorldQuad, gl_tex)), &g_pk_texture_gen, sizeof(g_pk_texture_gen));
        if (!q->gl_tex && q->tex) d = mix(d, q->tex, strlen(q->tex));
    }
    d = mix(d, w->glow, (size_t)w->nglow * sizeof(w->glow[0]));
    if (w->npts) d = mix(d, w->pts, (size_t)w->npts * sizeof(*w->pts));
    if (w->liq_seen) d = mix(mix(d, w->liqo, sizeof(w->liqo)), &w->liq_t, sizeof(w->liq_t));
    d = mix(mix(d, &w->post.coc, sizeof(w->post.coc)), &w->post.vignette, sizeof(w->post.vignette));
    d = mix(mix(d, &w->post.event000, sizeof(w->post.event000)), w->liq, sizeof(w->liq));
    for (int i = 0; i < 2; i++) if (w->liq[i]) d = mix(d, w->inst[w->liq[i] - 1].m, sizeof(w->inst[0].m));
    int igual = h == w->sc_last, tudo = w->dyn_ok && d == w->dyn_key;   /* d parte de h */
    w->sc_same = igual ? w->sc_same + 1 : 0;
    w->sc_last = h;
    if (w->covered) {   /* nao desenha; as texturas do video se revezam: na volta o mesmo numero pode ser outro quadro */
        w->dyn_ok = 0;
        w->dt_ok = 0;
        return 0;
    }
    w->dyn_key = d;
    w->dyn_ok = 1;
    if (tudo && rep) return 3;
    if (!on || w->sc_bad) return 0;
    if (w->sc_wait && (w->sc_tries > 1 && (g_wframe < w->sc_wait || (w->sc_tries > 3 && h == w->sc_badkey)))) return 0;   /* conferencia recusada: ver scene_check */
    if (w->sc_ok && h == w->sc_key && w->sc_gen == pk_post_static_gen()) return 2;
    return w->sc_same >= 2 ? 1 : 0;
}

/* uma vez por sessao: a cena montada com a parte guardada tem de sair igual a desenhada inteira. No Vita real a 1a conferencia falha
 * quando cai na busca (causa nao achada; na partida passa, e as fotos da busca com a cena guardada saem certas), e uma falha so
 * desligava tudo ate fechar o jogo (partida de 52 para 37 FPS). Agora refaz na hora; se falhar de novo, espera 2 s, depois 4 s;
 * da 4a recusa em diante tambem exige outra vista, e desliga de vez na 6a. Quadro recusado mostra a cena inteira. */
static void scene_check(PkWorld *w, const unsigned char *vis, const float vp[16], const float pr[16], const float cam[16], const float *light)
{
    enum { ROWS = 24 };
    unsigned char *a = calloc(2, 960 * 4 * ROWS), *b = a + 960 * 4 * ROWS;
    if (!a) return;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    PkWorldStats st = w->st;
    int n = pk_post_read_scene(a, ROWS, NULL), max = 0, dif = 0, vivo = 0, x0 = 9999, x1 = -1, y0 = 9999, y1 = -1, rw = n / (ROWS * 4);
    pk_post_begin();
    draw_scene(w, 0, vis, vp, pr, cam, light);
    pk_post_read_scene(b, ROWS, NULL);
    for (int i = 0; i < n; i++) {
        int e = abs(a[i] - b[i]);
        if (e > max) max = e;
        dif += e > 3;
        if (e > 3) {
            int x = i / 4 % rw, y = i / 4 / rw;
            x0 = x < x0 ? x : x0; x1 = x > x1 ? x : x1; y0 = y < y0 ? y : y0; y1 = y > y1 ? y : y1;
        }
        vivo += b[i] != b[i & 3];
    }
    free(a);
    w->st = st;
    w->sc_checked = 1;
    if (!vivo) {   /* Vita3K com disable-surface-sync: a CPU le zeros; comparar isso nao prova nada */
        pk_logf("[WORLD] cena guardada: a leitura da tela voltou lisa, NADA conferido");
        return;
    }
    int bad = dif > n / 1000;
    static int s_force = -1;   /* diag_cena com N: as N primeiras conferencias contam como recusadas (teste das tentativas) */
    if (s_force < 0) { FILE *f = fopen("ux0:data/pukey/diag_cena", "rb"); if (!f || fscanf(f, "%d", &s_force) != 1) s_force = 0; if (f) fclose(f); }
    if (s_force > 0) { s_force--; bad = 1; }
    if (bad) {
        w->sc_ok = w->sc_same = w->sc_checked = w->dt_ok = 0;
        w->sc_badkey = w->sc_last;
        w->sc_wait = g_wframe + (120u << w->sc_tries) / 2;
        w->sc_bad = ++w->sc_tries >= 6;
    } else w->sc_wait = 0;
    pk_logf("[WORLD] cena guardada x inteira: maior diferenca %d, %d de %d valores acima de 3 (%d diferentes do 1o pixel), %u ms%s", max, dif, n, vivo,
            (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000), w->sc_bad ? ": DESLIGADA" : bad ? ": recusada, tenta de novo" : "");
    if (bad) pk_logf("[WORLD] diferenca em x %d a %d, linhas %d a %d de %d; vista %d, luz %d, %d quads, video %d", x0, x1, y0, y1, ROWS, w->view, w->lset, w->nquads, w->video_tex != 0);
}

/* ---- so o que mudou ----
 * Com a cena guardada em uso e o quadro anterior inteiro na textura da cena, so os retangulos onde algum elemento que se mexe mudou
 * (lugar antigo + lugar novo) sao refeitos; o desfoque refaz os mesmos com o raio dele de folga. O video da Fam (24 quadros/s)
 * conta so pela parte que nao e verde em nenhum quadro do clipe (pk_famrect). O resultado e o mesmo do quadro inteiro. */
static int sec_mat(const PkWorld *w, const Inst *in, const MeshEntry *e, int s)
{
    int k = e->secs[s].material;
    (void)w;
    return k >= 0 && k < PK_SCENE_MAX_OVER && in->over[k] >= 0 ? in->over[k] : k >= 0 && k < e->nmats ? e->mats[k] : -1;
}

static void to_world(const float m[16], const float p[3], float o[3])
{
    for (int k = 0; k < 3; k++) o[k] = m[k] * p[0] + m[4 + k] * p[1] + m[8 + k] * p[2] + m[12 + k];
}

static PkRect box_rect(const PkDirty *d, const float m[16], const float lo[3], const float hi[3])
{
    float c[8][3];
    for (int i = 0; i < 8; i++) to_world(m, (float[3]){ i & 1 ? hi[0] : lo[0], i & 2 ? hi[1] : lo[1], i & 4 ? hi[2] : lo[2] }, c[i]);
    return pk_dirty_project(d, (const float (*)[3])c, 8);
}

/* onde ha superficie emissiva na cena guardada (fonte do brilho) */
static void emi_rects(PkWorld *w, const unsigned char *vis, const float vp[16])
{
    PkDirty d;
    pk_dirty_begin(&d, vp, 960, 544);
    w->dt_nemi = 0;
    for (int i = 0; i < w->ninst; i++) {
        const Inst *in = &w->inst[i];
        const MeshEntry *e = &w->meshes[in->mesh];
        int emi = 0;
        for (int s = 0; vis[i] && s < e->nsec; s++) {
            int mi = sec_mat(w, in, e, s);
            emi |= mi >= 0 && w->mats[mi].emissive;
        }
        if (!emi) continue;
        const float *b = e->bounds;
        PkRect r = box_rect(&d, in->m, (float[3]){ b[0] - b[3], b[1] - b[4], b[2] - b[5] }, (float[3]){ b[0] + b[3], b[1] + b[4], b[2] + b[5] });
        if (r.x0 >= r.x1) continue;
        if (w->dt_nemi == DT_EMI) w->dt_emi[DT_EMI - 1] = pk_dirty_union(w->dt_emi[DT_EMI - 1], r);
        else w->dt_emi[w->dt_nemi++] = r;
    }
}

/* retangulos do que mudou desde o quadro anterior em w->post.rect; -1 = desenhar a tela toda. ok = a comparacao vale */
static int dirty_rects(PkWorld *w, const unsigned char *vis, const float vp[16], const float cam[16], int ok)
{
    static PkDirty d;
    int rw, rh, nq = w->nquads > DT_QUADS ? DT_QUADS : w->nquads;
    pk_post_size(&rw, &rh);
    pk_dirty_begin(&d, vp, rw, rh);
    uint64_t h[3], g = mix(0, w->glow, (size_t)w->nglow * sizeof(w->glow[0]));
    PkRect r[3] = { { 0 } };
    h[0] = mix(mix(mix(1, &w->video_tex, sizeof(w->video_tex)), w->video_uv, sizeof(w->video_uv)), w->vrect, sizeof(w->vrect));
    for (int i = 0; w->video_tex && i < w->ninst; i++) {
        const Inst *in = &w->inst[i];
        const MeshEntry *e = &w->meshes[in->mesh];
        if (!vis[i] || !e->nsec) continue;
        int mi = sec_mat(w, in, e, 0);
        for (int s = 1; s < e->nsec && !(mi >= 0 && w->mats[mi].video); s++) mi = sec_mat(w, in, e, s);
        if (mi < 0 || !w->mats[mi].video) continue;
        float c[4][3];
        for (int k = 0; k < 4; k++) {
            float u = w->vrect[k & 1 ? 2 : 0], v = w->vrect[k & 2 ? 3 : 1], q[3];
            for (int j = 0; j < 3; j++) q[j] = e->uvp[0][j] + u * e->uvp[1][j] + v * e->uvp[2][j];
            to_world(in->m, q, c[k]);
        }
        r[0] = pk_dirty_union(r[0], e->flat ? pk_dirty_project(&d, (const float (*)[3])c, 4) : (PkRect){ 0, 0, (short)rw, (short)rh });
    }
    h[1] = mix(mix(2, w->liqo, sizeof(w->liqo)), &w->liq_t, sizeof(w->liq_t));
    for (int i = 0; i < 2; i++) {
        if (!w->liq[i] || w->liqo[i].height <= 0.05f) continue;
        const Inst *in = &w->inst[w->liq[i] - 1];
        if (in->hidden || in->lvl_off || other_floor(in, w->cam[2])) continue;
        const PkLiqOut *o = &w->liqo[i];
        float top = o->height + fabsf(o->k) * (1.5f * (fabsf(o->slope[0]) + fabsf(o->slope[1])) + fabsf(o->wave) + 0.07f);
        h[1] = mix(h[1], in->m, sizeof(in->m));
        r[1] = pk_dirty_union(r[1], box_rect(&d, in->m, (float[3]){ -1.05f, -1.05f, 0.0f }, (float[3]){ 1.05f, 1.05f, top > 40.97f ? 40.97f : top }));
    }
    h[2] = mix(mix(3, &w->npts, sizeof(w->npts)), w->pts, (size_t)w->npts * sizeof(*w->pts));
    for (int i = 0; i < w->npts; i++) {
        const PkFxPoint *q = &w->pts[i];
        float c[4][3];
        for (int k = 0; k < 4; k++)
            for (int j = 0; j < 3; j++) c[k][j] = q->pos[j] + q->size * 0.5f * ((k & 1 ? 1.0f : -1.0f) * cam[4 + j] + (k & 2 ? 1.0f : -1.0f) * cam[8 + j]);
        r[2] = pk_dirty_union(r[2], pk_dirty_project(&d, (const float (*)[3])c, 4));
    }
    ok = ok && w->nquads <= DT_QUADS && w->dt_nq <= DT_QUADS && g == w->dt_glow && w->post.coc == w->dt_coc && w->post.vignette == w->dt_vig &&
         w->post.event000 == w->dt_ev;
    int nmax = nq > w->dt_nq ? nq : w->dt_nq;
    if (nmax > DT_QUADS) nmax = DT_QUADS;
    for (int i = 0; i < 3 + nmax; i++) {
        uint64_t hi = 0;
        PkRect ri = { 0 };
        if (i < 3) { hi = h[i]; ri = r[i]; }
        else if (i - 3 < nq) {
            const PkWorldQuad *q = &w->quads[i - 3];
            hi = mix(mix(4, &q->gl_tex, sizeof(*q) - offsetof(PkWorldQuad, gl_tex)), &g_pk_texture_gen, sizeof(g_pk_texture_gen));
            if (!q->gl_tex && q->tex) hi = mix(hi, q->tex, strlen(q->tex));
            ri = pk_dirty_project(&d, q->xyz, 6);
        }
        if (hi != w->dt_h[i]) pk_dirty_add(&d, pk_dirty_union(ri, w->dt_r[i]));
        w->dt_h[i] = hi;
        w->dt_r[i] = ri;
    }
    w->dt_nq = w->nquads;
    w->dt_glow = g;
    w->dt_coc = w->post.coc;
    w->dt_vig = w->post.vignette;
    w->dt_ev = w->post.event000;
    if (!ok) return -1;
    int n = pk_dirty_end(&d, w->post.rect);
    if (n > 0) {   /* emissivos em 960x544; a mascara do brilho le ate 2 px alem */
        PkRect e[PK_DIRTY_MAX];
        for (int i = 0; i < n; i++) {
            const PkRect *q = &w->post.rect[i];
            e[i] = (PkRect){ (short)(q->x0 * 960 / rw), (short)(q->y0 * 544 / rh), (short)(q->x1 * 960 / rw + 1), (short)(q->y1 * 544 / rh + 1) };
        }
        w->post.bloom_same = !pk_dirty_hit(e, n, w->dt_emi, w->dt_nemi, 6);
    }
    return n;
}

int pk_world_video_quad(const PkWorld *w, const float uv[4], float out[4][3])
{
    for (int i = 0; w && i < w->ninst; i++) {
        const Inst *in = &w->inst[i];
        const MeshEntry *e = &w->meshes[in->mesh];
        if (in->hidden || in->lvl_off || !e->flat) continue;
        for (int s = 0; s < e->nsec; s++) {
            int mi = sec_mat(w, in, e, s);
            if (mi < 0 || !w->mats[mi].video) continue;
            for (int k = 0; k < 4; k++) {
                float u = uv[k & 1 ? 2 : 0], v = uv[k & 2 ? 3 : 1], q[3];
                for (int j = 0; j < 3; j++) q[j] = e->uvp[0][j] + u * e->uvp[1][j] + v * e->uvp[2][j];
                to_world(in->m, q, out[k]);
            }
            return 1;
        }
    }
    return 0;
}

/* a cena refeita so nos retangulos tem de sair igual a refeita inteira; old = linhas do quadro anterior (o que teria ficado) */
static void dirty_check(PkWorld *w, unsigned char *old, int rows, const unsigned char *vis, const float vp[16], const float pr[16], const float cam[16],
                        const float *light)
{
    unsigned char *a = old + 960 * 4 * rows, *b = a + 960 * 4 * rows;
    PkWorldStats st = w->st;
    int n = pk_post_read_scene(a, rows, &w->post.rect[0]), m1, m2, px = 0, rw, rh;
    pk_post_size(&rw, &rh);
    int nr = w->post.nrect;
    w->post.nrect = 0;
    pk_post_static_use(NULL, 0);
    draw_scene(w, 2, vis, vp, pr, cam, light);
    w->post.nrect = nr;
    pk_post_read_scene(b, rows, &w->post.rect[0]);
    int mud = pk_post_diff(old, b, n, 0, &m1), dif = pk_post_diff(a, b, n, 0, &m2), vivo = 0;
    for (int i = 4; i < n; i++) vivo += b[i] != b[i & 3];
    for (int i = 0; i < w->post.nrect; i++) px += (w->post.rect[i].x1 - w->post.rect[i].x0) * (w->post.rect[i].y1 - w->post.rect[i].y0);
    w->st = st;
    w->dt_checked = 1;
    if (vivo && dif > n / 1000) w->dt_bad = 1;
    pk_logf("[WORLD] parcial x inteiro: %d retangulos, %d%% da tela, brilho %s; mudaram %d valores (maior %d); diferentes %d (maior %d) de %d%s%s",
            w->post.nrect, px * 100 / (rw * rh), w->post.bloom_same ? "mantido" : "refeito", mud, m1, dif, m2, n, vivo ? "" : ": leitura lisa, NADA conferido",
            w->dt_bad ? ": DESLIGADO" : "");
}

void pk_world_set_covered(PkWorld *w, int on)
{
    if (w) w->covered = on;
}

void pk_world_draw(PkWorld *w, const float cam[16], float fov_h, float aspect)
{
    w->st.draws = w->st.tris = 0;
    if (!init_progs()) return;
    float fovy = 2.0f * atanf(tanf(fov_h * 0.5f * 3.14159265f / 180.0f) / aspect) * 180.0f / 3.14159265f;
    float v[16], pr[16], vp[16];
    memcpy(w->cam, &cam[12], sizeof(w->cam));
    w->view = pvs_view(w, cam, fov_h);
    w->vd_on = w->vd && w->view < 0 && fov_h <= 110.01f && !(g_bench.flags & BF_NOVIS) && pk_visdraw_frame(w->vd, w->cam);
    view_matrix(cam, v);
    perspective(fovy, aspect, 15.0f, 8000.0f, pr);   /* near maior: menos z-fighting (planos de arte sobre quadros) */
    pk_mat4_mul(pr, v, vp);
    w->proj[0] = 1.0f / pr[0];
    w->proj[1] = 1.0f / pr[5];
    /* luz direcional fixa no espaco do mundo (UE): de cima, levemente de frente */
    float light[3] = { 0.35f, 0.25f, 1.0f };
    float ll = sqrtf(light[0] * light[0] + light[1] * light[1] + light[2] * light[2]);
    for (int k = 0; k < 3; k++) light[k] /= ll;

    float tv = tanf(fovy * 0.5f * 3.14159265f / 180.0f), th = tv * aspect;
    for (int a = 0; a < 3; a++) {   /* raio por pixel do visual por nivel */
        const float *ax = &cam[a * 4], ln = sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        float *o = a == 0 ? w->post.fwd : a == 1 ? w->post.right : w->post.up;
        for (int k = 0; k < 3; k++) o[k] = ax[k] / ln * (a == 0 ? 1.0f : a == 1 ? th : tv);
    }
    memcpy(w->post.cam, w->cam, sizeof(w->post.cam));
    static unsigned char *vis;
    static int vis_cap;
    if (vis_cap < w->ninst) { free(vis); vis = malloc((size_t)w->ninst); vis_cap = vis ? w->ninst : 0; }
    if (!vis) return;
    w->st.culled = 0;
    for (int i = 0; i < w->ninst; i++) {
        vis[i] = !w->inst[i].hidden && !w->inst[i].off && !w->inst[i].lvl_off && !other_floor(&w->inst[i], cam[14]) &&
                 (unsigned char)visible(&w->inst[i], v, th, tv, 8000.0f);
        if (!vis[i]) w->st.culled++;
    }
    w->liq_seen = 0;
    for (int i = 0; i < 2; i++) if (w->liq[i]) {
        const Inst *in = &w->inst[w->liq[i] - 1];
        w->liq_seen |= !in->hidden && !in->lvl_off && !other_floor(in, cam[14]) && visible(in, v, th, tv, 8000.0f);
    }

    pk_bench_mark(-1);
    g_wframe++;
    int noted = scene_cached(w, vis, cam, fov_h, aspect);
    static unsigned s_n[5];   /* inteiros, montando, com a cena guardada, repetidos, cobertos */
    s_n[w->covered ? 4 : noted]++;
    if (s_n[0] + s_n[1] + s_n[2] + s_n[3] + s_n[4] >= 600) {
        pk_logf("[WORLD] 600 quadros: %u inteiros, %u com a cena guardada, %u repetidos, %u cobertos", s_n[0] + s_n[1], s_n[2], s_n[3], s_n[4]);
        memset(s_n, 0, sizeof(s_n));
    }
    if (w->covered) {   /* algo opaco cobre a tela: so prepara o que seria lido do cartao na volta */
        for (int i = 0; i < w->nquads; i++) if (!w->quads[i].gl_tex && w->quads[i].tex) get_tex(w, w->quads[i].tex);
        pk_post_warm();
        pk_post_skipped();
        return;
    }
    w->post_on = !(g_bench.flags & BF_NOPOST) && pk_post_on();
    /* so o que mudou: vale se o quadro anterior deixou a cena inteira com esta mesma parte fixa */
    int part = dirty_rects(w, vis, vp, cam, noted == 2 && w->dt_ok && w->sc_same > 0 && w->post_on && !w->dt_bad && (!g_bench.on || (g_bench.flags & BF_PART)));
    if (part == 0) noted = 3;   /* o que mudou esta fora da tela */
    w->post.nrect = part > 0 ? part : 0;
    static unsigned s_part[2], s_bl;
    if (part > 0) {
        s_bl += (unsigned)w->post.bloom_same;
        s_part[0]++;
        for (int i = 0; i < part; i++) s_part[1] += (unsigned)((w->post.rect[i].x1 - w->post.rect[i].x0) * (w->post.rect[i].y1 - w->post.rect[i].y0)) / 100u;
        if (s_part[0] == 600) {
            int rw, rh;
            pk_post_size(&rw, &rh);
            pk_logf("[WORLD] 600 quadros parciais: %u%% da tela em media, brilho mantido em %u", s_part[1] / 6u / (unsigned)(rw * rh / 100), s_bl);
            s_part[0] = s_part[1] = s_bl = 0;
        }
    }
    w->dt_ok = w->post_on;
    w->post.verify = 0;
    w->post.same = noted == 3 && w->post_on;
    if (w->post.same) w->st = w->sc_st;
    else {
        int st = w->post_on && (noted == 1 || noted == 2);
        w->post.emi[0] = w->post.emi[1] = w->post.emi[2] = 0.0f;
        if (st && noted == 1) {
            if (pk_post_static_begin()) {
                w->sc_gen = pk_post_static_gen();
                draw_state();
                draw_pass(w, 0, 1, vis, vp, light);
                memcpy(w->sc_emi, w->post.emi, sizeof(w->sc_emi));
                w->sc_key = w->sc_last;
                w->sc_ok = 1;
                emi_rects(w, vis, vp);
            } else { st = 0; w->sc_bad = 1; }
        }
        static int s_all = -1;   /* arquivo diag_cena: confere em toda cena montada (teste no emulador) */
        if (s_all < 0) { FILE *f = fopen("ux0:data/pukey/diag_cena", "rb"); s_all = f != NULL; if (f) fclose(f); }
        enum { DROWS = 16 };
        unsigned char *old = NULL;
        static unsigned s_pn;
        if (st && part > 0 && (!w->dt_checked || (s_all && ++s_pn % 97 == 0))) old = malloc(3 * 960 * 4 * DROWS);
        if (old) {
            pk_post_read_scene(old, DROWS, &w->post.rect[0]);
            w->post.verify = 1 + (s_all && w->dt_checked);   /* 2 = tambem o visual por nivel */
        }
        if (st) {
            pk_post_static_use(w->post.rect, w->post.nrect);
            memcpy(w->post.emi, w->sc_emi, sizeof(w->sc_emi));
        } else {
            w->post_on = w->post_on && pk_post_begin();
            if (g_bench.flags & BF_SMALL) glViewport(0, 0, 480, 272);
        }
        draw_scene(w, st ? 2 : 0, vis, vp, pr, cam, light);
        if (old) dirty_check(w, old, DROWS, vis, vp, pr, cam, light);
        free(old);
        if (s_all && noted == 1) w->sc_checked = 0;
        if (st && !w->sc_checked && (w->video_tex || w->nquads)) scene_check(w, vis, vp, pr, cam, light);
        w->sc_st = w->st;
    }
    pk_bench_mark(0);
    if (w->post_on) pk_post_end(&w->post);
    if (pk_post_verify_bad()) w->dt_bad = 1;
    if (g_bench.flags & BF_SMALL) glViewport(0, 0, 960, 544);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glUseProgram(0);
    glDisable(GL_DEPTH_TEST);
}


void pk_world_set_video_rect(PkWorld *w, const float uv[4])
{
    if (w) memcpy(w->vrect, uv, sizeof(w->vrect));
}

void pk_world_set_video(PkWorld *w, const char *material, unsigned int tex, float u1, float v1)
{
    if (!w) return;
    if (material && strcmp(material, w->video_mat)) {
        snprintf(w->video_mat, sizeof(w->video_mat), "%s", material);
        for (int i = 0; i < w->nmat; i++) w->mats[i].video = !strcmp(w->mats[i].path, material);
    }
    w->video_tex = tex;
    w->video_uv[0] = u1;
    w->video_uv[1] = v1;
}

void pk_world_enable_mips(int on) { g_mips = on; }

int pk_world_mip_debug(PkWorld *w, int only_level0)
{
    int n = 0;
    for (int i = 0; i < w->ntex; i++) {
        PkTexture *t = &w->texs[i].tex;
        if (!w->texs[i].ok || !t->chain || t->levels < 2) continue;
        glBindTexture(GL_TEXTURE_2D, t->gl_id);
        SceGxmTexture *g = vglGetGxmTexture(GL_TEXTURE_2D);
        if (g && sceGxmTextureSetMipmapCount(g, only_level0 ? 1u : (unsigned)t->levels) >= 0) n++;
    }
    pk_logf("[WORLD] diagnostico de mips: %s (%d texturas com cadeia)", only_level0 ? "SO NIVEL 0" : "cadeia completa", n);
    return n;
}

void pk_world_set_lighting(PkWorld *w, int on) { if (w) w->lighting = on; }

void pk_world_light_file(const char *path) { snprintf(g_light_path, sizeof(g_light_path), "%s", path ? path : ""); }

static int64_t light_off(const PkWorld *w, int set)
{
    return PK_LIGHT_HEADER + (int64_t)w->lf_inst * (int64_t)sizeof(PkBakeInst) + (int64_t)set * (int64_t)w->lf_verts * 4;
}

/* os 4 conjuntos de luz ficam na RAM (2 MB cada), lidos em segundo plano: a troca de fase nao para no cartao */
static const PkWorld *g_pf_world;
static void light_job(const char *name, int set)
{
    const size_t n = (size_t)g_pf_world->lf_verts * 4;
    void *b = malloc(n);
    if (b && pk_pf_read_file(g_pf_world->lf, light_off(g_pf_world, set), b, n) == 0) pk_pf_put(pk_pf_key(name, set), b, n, 1);
    else free(b);
}

void pk_world_prefetch_light(PkWorld *w)
{
    if (!w || !w->lf) return;
    g_pf_world = w;
    for (int s = 0; s < PKL_SETS; s++) if (s != w->lset) pk_pf_job(pk_pf_key("luz", s), light_job, "luz", s);
}

int pk_world_set_light(PkWorld *w, const PkScene *sc, int set, int fog)
{
    if (!w || !w->lf) return -1;
    if (fog != w->lfog) pk_logf("[LIGHT] neblina %d", fog);
    w->lfog = fog;
    if (set == w->lset) return 0;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    size_t n = (size_t)w->lf_verts * 4;
    size_t rn = 0;
    const void *ram = pk_pf_peek(pk_pf_key("luz", set), &rn);
    if (rn != n) ram = NULL;
    void *b = ram ? NULL : malloc(n);
    if (!ram && (!b || pk_file_read_at(w->lf, light_off(w, set), b, n) != 0)) {
        pk_logf("[LIGHT] conjunto %d nao foi lido", set);
        free(b);
        return -2;
    }
    /* sem glFinish: o glBufferData do vitaGL aloca memoria nova e so solta a antiga 4 quadros depois (lista frame_purge) */
    if (!w->lvbo) glGenBuffers(1, &w->lvbo);
    glBindBuffer(GL_ARRAY_BUFFER, w->lvbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)n, ram ? ram : b, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    free(b);
    w->lset = set;
    int on = 0, tr = 0;
    for (int i = 0; i < w->ninst; i++) {
        Inst *in = &w->inst[i];
        int in_set = pk_light_level_in_set(sc, in->level, set);
        const MeshEntry *e = &w->meshes[in->mesh];
        int mi = in->over[0] >= 0 ? in->over[0] : e->nmats ? e->mats[0] : -1;
        in->lvl_off = !in_set;
        if (pk_light_is_level(sc, in->level) && in_set) {
            /* fumaca e cone de luz: shaders de material proprios */
            if (mi >= 0 && w->mats[mi].blend >= 2) { in->lvl_off = 1; tr++; }
            else on++;
        }
    }
    pk_logf("[LIGHT] conjunto %d em %u ms (%u KB, %d malhas do nivel de luz)", set,
            (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000), (unsigned)(n / 1024), on);
    static int once;
    if (!once++) {
        pk_logf("[UNIMPLEMENTED] pos-processo: contorno por profundidade, rimlight/highlight do cel");
        pk_logf("[UNIMPLEMENTED] SkyLight; luz por vertice (aproximada); neblina nos quads translucidos; BP_Board: veios do liquido");
    }
    if (tr) pk_logf("[UNIMPLEMENTED] %d malhas translucidas do nivel de luz (fumaca/cone de luz)", tr);
    return 0;
}

int pk_world_set_actor(PkWorld *w, int owner, const float off[3], int hidden)
{
    return pk_world_set_actor_mesh(w, owner, NULL, off, hidden);
}

int pk_world_set_actor_mesh(PkWorld *w, int owner, const char *mesh, const float off[3], int hidden)
{
    int n = 0;
    if (!w || !owner) return 0;
    for (int i = 0; i < w->ninst; i++) {
        Inst *in = &w->inst[i];
        if (in->owner != owner) continue;
        if (mesh && !strstr(w->meshes[in->mesh].path, mesh)) continue;
        for (int k = 0; k < 3; k++) {
            in->m[12 + k] = in->base[k] + off[k];
            in->center[k] = in->cbase[k] + off[k];
        }
        in->hidden = hidden;
        n++;
    }
    return n;
}

int pk_world_hide_mesh_at(PkWorld *w, const PkScene *sc, const char *level, const char *mesh, const float pos[3], int hidden)
{
    int n = 0;
    for (int i = 0; w && sc && i < w->ninst; i++) {
        Inst *in = &w->inst[i];
        if (in->level < 0 || in->level >= sc->nlevels || !strstr(sc->levels[in->level], level) ||
            !strstr(w->meshes[in->mesh].path, mesh)) continue;
        if (fabsf(in->m[12] - pos[0]) > 5.0f || fabsf(in->m[13] - pos[1]) > 5.0f || fabsf(in->m[14] - pos[2]) > 5.0f) continue;
        in->hidden = hidden;
        n++;
    }
    return n;
}

void pk_world_rotate_actor(PkWorld *w, int owner, const float pivot[3], float yaw)
{
    float r = yaw * 3.14159265f / 180.0f, c = cosf(r), s = sinf(r);
    for (int i = 0; w && i < w->ninst; i++) {
        Inst *in = &w->inst[i];
        if (!owner || in->owner != owner) continue;
        for (int k = 0; k < 3; k++) {
            float *a = &in->bm[k * 3], x = a[0], y = a[1];
            a[0] = c * x - s * y;
            a[1] = s * x + c * y;
            memcpy(&in->m[k * 4], a, 3 * sizeof(float));
        }
        float *p[2] = { in->base, in->cbase };
        for (int k = 0; k < 2; k++) {
            float x = p[k][0] - pivot[0], y = p[k][1] - pivot[1];
            p[k][0] = pivot[0] + c * x - s * y;
            p[k][1] = pivot[1] + s * x + c * y;
        }
        for (int k = 0; k < 2; k++) {
            in->m[12 + k] = in->base[k];
            in->center[k] = in->cbase[k];
        }
    }
}

int pk_world_pose_actor(PkWorld *w, int owner, const float pivot[3], const float r[9], const float off[3], int hidden)
{
    int n = 0;
    for (int i = 0; w && owner && i < w->ninst; i++) {
        Inst *in = &w->inst[i];
        if (in->owner != owner) continue;
        for (int k = 0; k < 3; k++) {
            for (int a = 0; a < 3; a++)
                in->m[a * 4 + k] = in->bm[a * 3] * r[k] + in->bm[a * 3 + 1] * r[3 + k] + in->bm[a * 3 + 2] * r[6 + k];
            float p = pivot[k] + off[k], c = p;
            for (int a = 0; a < 3; a++) {
                p += (in->base[a] - pivot[a]) * r[a * 3 + k];
                c += (in->cbase[a] - pivot[a]) * r[a * 3 + k];
            }
            in->m[12 + k] = p;
            in->center[k] = c;
        }
        in->hidden = hidden;
        n++;
    }
    return n;
}

static void inst_box(const PkWorld *w, const Inst *in, float lo[3], float hi[3])
{
    const float *b = w->meshes[in->mesh].bounds, *m = in->m;
    for (int k = 0; k < 3; k++) {
        float e = fabsf(m[k]) * b[3] + fabsf(m[4 + k]) * b[4] + fabsf(m[8 + k]) * b[5];
        lo[k] = fminf(lo[k], in->center[k] - e);
        hi[k] = fmaxf(hi[k], in->center[k] + e);
    }
}

int pk_world_swap_material(PkWorld *w, int owner, const char *from, const char *to, int on)
{
    if (!w || !owner) return 0;
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    for (int i = 0; i < w->ninst; i++) if (w->inst[i].owner == owner) inst_box(w, &w->inst[i], lo, hi);
    int f = get_mat(w, from), t = get_mat(w, to), n = 0;
    if (f < 0 || t < 0) return 0;
    for (int i = 0; i < w->ninst; i++) {
        Inst *in = &w->inst[i];
        const MeshEntry *e = &w->meshes[in->mesh];
        float a[3] = { 1e9f, 1e9f, 1e9f }, b[3] = { -1e9f, -1e9f, -1e9f };
        int in_box = 1;
        inst_box(w, in, a, b);
        for (int k = 0; k < 3; k++) in_box &= a[k] >= lo[k] - 10.0f && b[k] <= hi[k] + 10.0f;
        if (!in_box) continue;
        for (int k = 0; k < PK_SCENE_MAX_OVER; k++) {
            int cur = in->over[k] >= 0 ? in->over[k] : k < e->nmats ? e->mats[k] : -1;
            if (on && cur == f) {
                in->over[k] = t;
                in->swap[k] = f + 1;
                n++;
            } else if (!on && in->swap[k] == f + 1) {
                in->over[k] = f;
                in->swap[k] = 0;
                n++;
            }
        }
    }
    return n;
}

void pk_world_stats(const PkWorld *w, PkWorldStats *out) { *out = w->st; }

void pk_world_destroy(PkWorld *w)
{
    if (!w) return;
    pk_look_free();
    if (w->post.tex_wave) glDeleteTextures(1, &w->post.tex_wave);
    for (int i = 0; i < w->nmesh; i++) {
        MeshEntry *e = &w->meshes[i];
        if (e->ok) {
            glDeleteBuffers(3, e->vbo);
            glDeleteBuffers(1, &e->ibo);
        }
        free(e->secs);
    }
    for (int i = 0; i < w->ntex; i++)
        if (w->texs[i].ok) pk_texture_free(&w->texs[i].tex);
    if (w->lvbo) glDeleteBuffers(1, &w->lvbo);
    if (w->liq_vbo) glDeleteBuffers(1, &w->liq_vbo);
    if (w->liq_ibo) glDeleteBuffers(1, &w->liq_ibo);
    if (w->lf) pk_file_close(w->lf);
    free(w->lf_mesh);
    pk_visdraw_free(w->vd);
    free(w->pvs_base);
    free(w->pvs_tab);
    if (w->pvs_ibo[0]) glDeleteBuffers(PK_PVS_VIEWS, w->pvs_ibo);
    free(w->meshes);
    free(w->mats);
    free(w->texs);
    free(w->inst);
    free(w);
}
