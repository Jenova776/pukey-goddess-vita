/* Testa pk_uprops (C) nos pacotes do IoStore.
 * umap_test <utoc> <global.utoc> <schema.bin> all            -> todos os .umap: exports nativos lidos sem erro?
 * umap_test <utoc> <global.utoc> <schema.bin> smc <pacote>   -> StaticMeshComponents (mesh + transform)
 * umap_test <utoc> <global.utoc> <schema.bin> mesh [pacote]   -> pk_smesh em um/todos os StaticMesh
 * umap_test <utoc> <global.utoc> <schema.bin> mat [/Game/...]  -> cadeia de um material / resolucao de todos dos meshes */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_bpclass.h"
#include "pk_iostore.h"
#include "pk_material.h"
#include "pk_scene.h"
#include "pk_collide.h"
#include "pk_interact.h"
#include "pk_pilot.h"
#include "pk_player.h"
#include "pk_smesh.h"
#include "pk_uprops.h"
#include "pk_zen.h"

static int test_pkg(PkIoStore *ios, PkSchema *s, uint32_t idx, const char *path, int show_smc, int *n_ok, int *n_bad)
{
    uint8_t *b;
    size_t n;
    if (pk_ios_read_all(ios, idx, &b, &n) != 0) return -1;
    PkZenPackage z;
    int zr = pk_zen_parse(&z, b, n);
    if (zr != 0) { printf("  %s: pk_zen_parse %d\n", path, zr); free(b); return -2; }
    static PkPropVal vals[4096];
    for (uint32_t e = 0; e < z.export_count; e++) {
        const PkZenExport *x = &z.exports[e];
        if (PK_ZEN_IMPORT_TYPE(x->class_index) != 1) continue;
        const char *cls = pk_schema_script_name(s, x->class_index);
        int t = cls ? pk_schema_find(s, cls, 0) : -1;
        if (t < 0) { printf("  %s[%u]: classe sem schema (%s)\n", path, e, cls ? cls : "?"); (*n_bad)++; continue; }
        const uint8_t *p = b + z.header_size + x->serial_offset, *end = p + x->serial_size;
        int cnt;
        const char *err;
        const uint8_t *q = pk_uprops_read(s, t, p, end, vals, 4096, &cnt, &err);
        if (!q) { printf("  %s[%u] %s: ERRO em %s\n", path, e, cls, err); (*n_bad)++; continue; }
        (*n_ok)++;
        if (show_smc && !strcmp(cls, "StaticMeshComponent")) {
            const PkPropVal *m = pk_uprops_find(vals, cnt, "StaticMesh");
            float loc[3], rot[3], sc[3] = { 1, 1, 1 };
            pk_prop_vec3(pk_uprops_find(vals, cnt, "RelativeLocation"), loc);
            pk_prop_vec3(pk_uprops_find(vals, cnt, "RelativeRotation"), rot);
            const PkPropVal *sv = pk_uprops_find(vals, cnt, "RelativeScale3D");
            if (sv) pk_prop_vec3(sv, sc);
            char mesh[256] = "-";
            if (m) pk_zen_import_package(&z, pk_prop_i32(m), mesh, sizeof(mesh));
            printf("[%u] %s pos(%.2f %.2f %.2f) rot(%.2f %.2f %.2f) esc(%.3f %.3f %.3f)\n", e, mesh, loc[0], loc[1],
                   loc[2], rot[0], rot[1], rot[2], sc[0], sc[1], sc[2]);
        }
    }
    pk_zen_free(&z);
    free(b);
    return 0;
}

static int test_mesh(PkIoStore *ios, PkSchema *s, uint32_t idx, const char *path, int verbose, int *ok, int *bad,
                     uint64_t *tv, uint64_t *tt)
{
    uint8_t *b;
    size_t n;
    if (pk_ios_read_all(ios, idx, &b, &n) != 0) return -1;
    PkZenPackage z;
    if (pk_zen_parse(&z, b, n) != 0) { free(b); return -2; }
    PkMeshData m;
    int r = pk_smesh_parse_pkg(s, &z, &m);
    if (r == -100) { pk_zen_free(&z); free(b); return 1; }   /* sem StaticMesh */
    if (r != 0) { printf("  %s: pk_smesh %d\n", path, r); (*bad)++; }
    else {
        (*ok)++;
        *tv += m.nverts;
        *tt += m.nindices / 3;
        if (verbose == 2) {
            for (int i = 0; i < m.nmats; i++) {
                PkMaterial M;
                int rr = pk_mat_resolve(ios, s, m.mats[i], &M);
                printf("%s | %s | %d | tex=%s | tint(%.2f %.2f %.2f %.2f) blend %d 2s %d | raiz %s\n", path, m.mats[i], rr,
                       M.base_tex[0] ? M.base_tex : "-", M.tint[0], M.tint[1], M.tint[2], M.tint[3], M.blend_mode,
                       M.two_sided, M.root);
            }
        }
        if (verbose == 1) {
            printf("%s: LOD%d %u vertices, %u tris (%s), %d secoes\n", path, m.lod, m.nverts, m.nindices / 3,
                   m.is32 ? "u32" : "u16", m.nsections);
            for (int i = 0; i < m.nsections; i++)
                printf("  secao mat %d (%s): first %d tris %d v %d..%d\n", m.sections[i].material,
                       m.sections[i].material < m.nmats ? m.mats[m.sections[i].material] : "?", m.sections[i].first_index,
                       m.sections[i].num_tris, m.sections[i].min_vertex, m.sections[i].max_vertex);
            printf("  v0 pos(%.3f %.3f %.3f) uv(%.4f %.4f) n(%d %d %d)\n", m.pos[0], m.pos[1], m.pos[2], m.uv[0], m.uv[1],
                   m.normal[0], m.normal[1], m.normal[2]);
            printf("  bounds o(%.2f %.2f %.2f) ext(%.2f %.2f %.2f) r %.2f\n", m.bounds[0], m.bounds[1], m.bounds[2],
                   m.bounds[3], m.bounds[4], m.bounds[5], m.bounds[6]);
        }
        pk_smesh_free(&m);
    }
    pk_zen_free(&z);
    free(b);
    return r;
}

int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "uso: umap_test <utoc> <global.utoc> <schema.bin> all|smc <pacote>\n"); return 1; }
    PkIoStore ios, g;
    if (pk_ios_open(&ios, argv[1]) != 0 || pk_ios_open(&g, argv[2]) != 0) return 1;
    PkSchema s;
    if (pk_schema_load(&s, argv[3], &g) != 0) { fprintf(stderr, "schema falhou\n"); return 1; }
    int ok = 0, bad = 0;
    if (!strcmp(argv[4], "fontrefs")) {
        /* censo: quais pacotes importam fontes (/Font/ ou /Fonts/) -> "fonte <tab> pacote" */
        for (uint32_t f = 0; f < ios.file_count; f++) {
            const char *p = ios.files[f].path;
            size_t pl = strlen(p);
            if (pl < 7 || strcmp(p + pl - 7, ".uasset")) continue;
            uint8_t *b; size_t n;
            if (pk_ios_read_all(&ios, ios.files[f].toc_index, &b, &n) != 0) continue;
            PkZenPackage z;
            if (pk_zen_parse(&z, b, n) == 0) {
                for (uint32_t i = 0; i < z.imp_pkg_count; i++)
                    if (strstr(z.imp_pkgs[i], "/Font")) printf("%s\t%s\n", z.imp_pkgs[i], p);
                pk_zen_free(&z);
            }
            free(b);
        }
        return 0;
    }
    if (!strcmp(argv[4], "widgets")) {
        /* censo dos WB_*.uasset: todos os exports (nativos e de classe BP) lidos sem erro? (= tools/ui_census.py) */
        static const char *skip[] = { "Function", "MovieScene", "WidgetAnimation", "WidgetBlueprintGeneratedClass",
                                      "K2Node", "EdGraph" };
        static PkPropVal vals[4096];
        int npk = 0;
        for (uint32_t f = 0; f < ios.file_count; f++) {
            const char *p = ios.files[f].path;
            const char *bn = strrchr(p, '/');
            size_t pl = strlen(p);
            if (!bn || strncmp(bn + 1, "WB_", 3) || pl < 7 || strcmp(p + pl - 7, ".uasset")) continue;
            if (!strstr(p, "PUKEY_GODDESS_SHOT_TRICK/Content/")) continue;
            uint8_t *b; size_t n;
            if (pk_ios_read_all(&ios, ios.files[f].toc_index, &b, &n) != 0) continue;
            PkZenPackage z;
            if (pk_zen_parse(&z, b, n) != 0) { printf("  %s: zen falhou\n", p); bad++; free(b); continue; }
            npk++;
            for (uint32_t e = 0; e < z.export_count; e++) {
                const PkZenExport *x = &z.exports[e];
                if (PK_ZEN_IMPORT_TYPE(x->class_index) == 1) {
                    const char *cn = pk_schema_script_name(&s, x->class_index);
                    int sk = !cn;
                    for (size_t k = 0; cn && k < sizeof(skip) / sizeof(skip[0]); k++)
                        if (!strncmp(cn, skip[k], strlen(skip[k]))) sk = 1;
                    if (sk) continue;
                }
                int t = pk_bp_export_type(&s, &ios, &z, e);
                if (t < 0) { printf("  %s[%u]: classe sem schema\n", p, e); bad++; continue; }
                const uint8_t *d = b + z.header_size + x->serial_offset;
                int cnt;
                const char *err;
                if (!pk_uprops_read(&s, t, d, d + x->serial_size, vals, 4096, &cnt, &err)) {
                    printf("  %s[%u] %s: ERRO %s\n", p, e, s.types[t].name, err ? err : "?");
                    bad++;
                } else ok++;
            }
            pk_zen_free(&z);
            free(b);
        }
        printf("%d widgets: %d exports ok, %d com erro (tipos no schema: %u)\n", npk, ok, bad, s.ntypes);
        pk_schema_free(&s);
        return 0;
    }
    if (!strcmp(argv[4], "world") && argc >= 6) {
        /* carga do pk_world sem GL: mesh -> materiais -> info das texturas */
        PkScene sc;
        memset(&sc, 0, sizeof(sc));
        pk_scene_add_level(&sc, &ios, &s, argv[5], PK_SCENE_ALWAYS_LOADED);
        for (int i = 0; i < sc.nmeshes; i++) {
            const PkSceneMesh *sm = &sc.meshes[i];
            char p[256];
            pk_game_path_to_ios(sm->mesh, p, sizeof(p));
            fprintf(stderr, "mesh %s\n", p);
            int idx = pk_ios_find(&ios, p);
            uint8_t *b; size_t n;
            if (idx < 0 || pk_ios_read_all(&ios, (uint32_t)idx, &b, &n) != 0) { printf("  sem pacote %s\n", p); continue; }
            PkZenPackage z; PkMeshData md;
            int r = pk_zen_parse(&z, b, n);
            if (r == 0) { r = pk_smesh_parse_pkg(&s, &z, &md); pk_zen_free(&z); }
            free(b);
            if (r) { printf("  mesh %s erro %d\n", p, r); continue; }
            char mats[PK_SMESH_MAX_MATS + PK_SCENE_MAX_OVER][160];
            int nm = 0;
            for (int k = 0; k < md.nmats; k++) memcpy(mats[nm++], md.mats[k], 160);
            for (int k = 0; k < sm->nover; k++) memcpy(mats[nm++], sm->over[k], 160);
            pk_smesh_free(&md);
            for (int k = 0; k < nm; k++) {
                if (!mats[k][0]) continue;
                fprintf(stderr, "  mat %s\n", mats[k]);
                PkMaterial M;
                pk_mat_resolve(&ios, &s, mats[k], &M);
                if (!M.base_tex[0]) continue;
                pk_game_path_to_ios(M.base_tex, p, sizeof(p));
                fprintf(stderr, "    tex %s\n", p);
                idx = pk_ios_find(&ios, p);
                if (idx < 0 || pk_ios_read_all(&ios, (uint32_t)idx, &b, &n) != 0) { printf("  sem textura %s\n", p); continue; }
                PkTexInfo t;
                r = pk_zen_parse(&z, b, n);
                if (r == 0) {
                    r = pk_zen_texture_info(&z, 0, &t);
                    if (r == 0) printf("  %s: %s %dx%d mips %d\n", p, t.pixel_format, t.w, t.h, t.mip_count);
                    else printf("  %s: nao e textura %d\n", p, r);
                    pk_zen_free(&z);
                }
                free(b);
            }
        }
        pk_scene_free(&sc);
    } else if (!strcmp(argv[4], "walk") && argc >= 7) {
        /* walk <mapa> <tag> [alvo_x alvo_y] [extra_nivel]: colisao + warp + anda reto ate o alvo (modo de exploracao) */
        static PkScene sc;
        memset(&sc, 0, sizeof(sc));
        pk_scene_add_level(&sc, &ios, &s, argv[5], PK_SCENE_ALWAYS_LOADED);
        if (argc >= 10) pk_scene_add_level(&sc, &ios, &s, argv[9], 0);
        for (int i = 0; i < sc.nactors; i++) {
            const PkSceneActor *a = &sc.actors[i];
            printf("ator %s '%s' (%.1f %.1f %.1f) cam %d rot(%.1f %.1f %.1f) box %d ext(%.1f %.1f %.1f) c(%.1f %.1f %.1f)\n", a->cls,
                   a->tag, a->m[12], a->m[13], a->m[14], a->has_cam, a->cam_rot[0], a->cam_rot[1], a->cam_rot[2], a->has_box,
                   a->box_ext[0], a->box_ext[1], a->box_ext[2], a->box_m[12], a->box_m[13], a->box_m[14]);
        }
        PkCollide *col = pk_collide_build(&ios, &s, &sc);
        int ai = pk_scene_find_tag(&sc, argv[6]);
        if (ai < 0 || !col) { printf("tag %s nao achada\n", argv[6]); return 1; }
        const PkSceneActor *a = &sc.actors[ai];
        float loc[3] = { a->m[12], a->m[13], a->m[14] }, rot[3] = { 0, 0, 0 };
        if (a->has_cam) memcpy(rot, a->cam_rot, sizeof(rot));
        else pk_ue_rotator(a->m, rot);
        PkPlayer pl;
        pk_player_init(&pl);
        pl.control = 1;
        pk_player_warp(&pl, col, loc, rot);
        printf("warp -> (%.1f %.1f %.1f) chao %d yaw %.1f pitch %.1f\n", pl.pos[0], pl.pos[1], pl.pos[2], pl.on_floor, pl.yaw, pl.pitch);
        float tx = argc >= 9 ? (float)atof(argv[7]) : 0, ty = argc >= 9 ? (float)atof(argv[8]) : 0;
        for (int f = 0; f < 60 * 20; f++) {
            float dx = tx - pl.pos[0], dy = ty - pl.pos[1];
            float want = atan2f(dy, dx) * 57.29578f;
            float dyaw = want - pl.yaw;
            while (dyaw > 180) dyaw -= 360;
            while (dyaw < -180) dyaw += 360;
            float look = dyaw > 2 ? 1.0f : dyaw < -2 ? -1.0f : dyaw / 2.0f;
            float fwd = sqrtf(dx * dx + dy * dy) > 5 ? 1.0f : 0.0f;
            pk_player_update(&pl, col, 1.0f / 60.0f, 0, fabsf(dyaw) < 30 ? fwd : 0, look, 0);
            int inside = 0;
            for (int i = 0; i < sc.nactors; i++) {
                const PkSceneActor *v = &sc.actors[i];
                if (!v->has_box || strcmp(v->cls, "BP_SendEventVolume")) continue;
                float sx = sqrtf(v->box_m[0] * v->box_m[0] + v->box_m[1] * v->box_m[1] + v->box_m[2] * v->box_m[2]);
                float sz = sqrtf(v->box_m[8] * v->box_m[8] + v->box_m[9] * v->box_m[9] + v->box_m[10] * v->box_m[10]);
                if (fabsf(pl.pos[0] - v->box_m[12]) < v->box_ext[0] * sx + PK_PLAYER_RADIUS &&
                    fabsf(pl.pos[1] - v->box_m[13]) < v->box_ext[1] * sx + PK_PLAYER_RADIUS &&
                    fabsf(pl.pos[2] - v->box_m[14]) < v->box_ext[2] * sz + PK_PLAYER_HALF_HEIGHT)
                    inside = 1;
            }
            if (f % 30 == 0 || inside)
                printf("t %.1f pos(%.1f %.1f %.1f) yaw %.1f chao %d%s\n", f / 60.0f, pl.pos[0], pl.pos[1], pl.pos[2], pl.yaw,
                       pl.on_floor, inside ? " DENTRO DO VOLUME" : "");
            if (inside) break;
        }
        pk_collide_free(col);
        pk_scene_free(&sc);
    } else if (!strcmp(argv[4], "interact") && argc >= 9) {
        /* interact <mapa> <tag|spawn|@x,y,z,yaw> <spot> win|lose: ativa os pontos, anda ate o ponto mirando na caixa e diz se foca */
        static PkScene sc;
        static PkInteract it;
        memset(&sc, 0, sizeof(sc));
        pk_scene_add_level(&sc, &ios, &s, argv[5], PK_SCENE_ALWAYS_LOADED);
        PkCollide *col = pk_collide_build(&ios, &s, &sc);
        int win = !strcmp(argv[8], "win"), spot = atoi(argv[7]), ai = pk_scene_find_tag(&sc, argv[6]);
        pk_interact_init(&it, &s, &ios, NULL, &sc, NULL, NULL);
        int assign[34];   /* teste: uma alma em cada ponto e as 3 chaves obtidas */
        for (int i = 0; i < 34; i++) assign[i] = 1;
        pk_interact_activate(&it, win, assign, 7u << 16, 1, 7u);
        PkRabbitDraw rd[PK_RABBIT_MAX] = { { 20, 0 }, { 21, 0 }, { 22, 0 }, { 23, 0 }, { 24, 0 }, { 25, 0 }, { 28, 0 }, { 30, 0 } };
        pk_interact_set_rabbits(&it, win, rd, PK_RABBIT_MAX, 7u << 16);   /* e um coelho em cada ponto */
        for (int i = 0; i < it.npt; i++) {
            const PkSceneActor *a = it.pt[i].actor >= 0 ? &sc.actors[it.pt[i].actor] : NULL;
            printf("ponto %2d lig %d aparece %d ativo %d lose %d frente %d(%.0f) %s ext(%.0f %.0f %.0f) c(%.1f %.1f %.1f) %s\n", it.pt[i].spot,
                   it.pt[i].enabled, it.pt[i].appear, it.pt[i].active, a ? a->interact_lose : 0, a ? a->interact_front : 0,
                   a ? a->interact_yaw : 0.0f, a ? a->interact_text : "-", a ? a->box_ext[0] : 0.0f, a ? a->box_ext[1] : 0.0f,
                   a ? a->box_ext[2] : 0.0f, a ? a->box_m[12] : 0.0f, a ? a->box_m[13] : 0.0f, a ? a->box_m[14] : 0.0f, it.pt[i].script);
            if (it.pt[i].actor >= 0) {   /* OutlineActor: malhas do contorno */
                int o = it.scene->actors[it.pt[i].actor].outline, n = 0;
                for (int k = 0; k < it.scene->nmeshes; k++)
                    if (o && it.scene->meshes[k].owner == o) { printf("    contorno: %s\n", it.scene->meshes[k].mesh); n++; }
                if (!n) printf("    contorno: nenhum (%d)\n", o);
            }
        }
        float loc[3] = { 0, 0, 94 }, rot[3] = { 0, -90, 0 };
        if (ai >= 0) {
            const PkSceneActor *a = &sc.actors[ai];
            memcpy(loc, &a->m[12], sizeof(loc));
            if (a->has_cam) memcpy(rot, a->cam_rot, sizeof(rot));
            else pk_ue_rotator(a->m, rot);
        }
        sscanf(argv[6], "@%f,%f,%f,%f", &loc[0], &loc[1], &loc[2], &rot[1]);   /* "@x,y,z,yaw" em vez do tag */
        PkPlayer pl;
        pk_player_init(&pl);
        pl.control = 1;
        pk_player_warp(&pl, col, loc, rot);
        int k = pk_interact_find(&it, spot);
        if (k < 0 || it.pt[k].actor < 0) { printf("ponto %d sem ator\n", spot); return 1; }
        const float *c = &sc.actors[it.pt[k].actor].box_m[12];
        int got = -1, f;
        for (f = 0; f < 60 * 25 && got != k; f++) {
            float dx, dy, dz = c[2] - pl.pos[2] - PK_INTERACT_UP;
            if (pk_pilot_way(pl.pos, c[0], c[1], &dx, &dy)) dz = 0.0f;
            pl.yaw = atan2f(dy, dx) * 57.29578f;
            pl.pitch = atan2f(dz, sqrtf(dx * dx + dy * dy)) * 57.29578f;
            pk_player_update(&pl, col, 1.0f / 60.0f, 0, 1, 0, 0);
            got = pk_interact_target(&it, col, pl.pos, pl.yaw, pl.pitch, sc.actors[it.pt[k].actor].interact_inside);
            if (f % 60 == 0 || got >= 0)
                printf("t %.1f pos(%.1f %.1f %.1f) yaw %.0f pitch %.0f alvo %d\n", f / 60.0f, pl.pos[0], pl.pos[1], pl.pos[2], pl.yaw,
                       pl.pitch, got >= 0 ? it.pt[got].spot : 0);
        }
        if (got != k) {
            /* linha reta nao chega: busca em largura pelo chao (celulas de 25 cm), so com este ponto ativo */
            enum { N = 241, STEP = 25 };
            static uint8_t seen[N][N];
            static float qp[N * N][3];
            static int par[N * N];
            int qh = 0, qt = 0;
            for (int i = 0; i < it.npt; i++) if (i != k) it.pt[i].active = 0;
            pk_player_warp(&pl, col, loc, rot);
            memcpy(qp[qt++], pl.pos, sizeof(qp[0]));
            seen[N / 2][N / 2] = 1;
            while (qh < qt && got != k) {
                float p[3];
                memcpy(p, qp[qh++], sizeof(p));
                float dx = c[0] - p[0], dy = c[1] - p[1];
                const PkSceneActor *ba = &sc.actors[it.pt[k].actor];
                for (int m = 0; m < 27 && got != k && dx * dx + dy * dy < 300.0f * 300.0f; m++) {
                    float w[3] = { (float)(m % 3 - 1) * 0.9f, (float)(m / 3 % 3 - 1) * 0.9f, (float)(m / 9 - 1) * 0.9f }, q[3];
                    for (int r = 0; r < 3; r++)
                        q[r] = c[r] - p[r] + ba->box_m[r] * w[0] * ba->box_ext[0] + ba->box_m[4 + r] * w[1] * ba->box_ext[1] +
                               ba->box_m[8 + r] * w[2] * ba->box_ext[2];
                    q[2] -= PK_INTERACT_UP;
                    got = pk_interact_target(&it, col, p, atan2f(q[1], q[0]) * 57.29578f,
                                             atan2f(q[2], sqrtf(q[0] * q[0] + q[1] * q[1])) * 57.29578f, ba->interact_inside);
                }
                if (got == k) {
                    printf("alcancavel de (%.0f %.0f %.0f), caminho:", p[0], p[1], p[2]);
                    for (int i = qh - 1, st = 0; i > 0; i = par[i], st++) if (st % 3 == 0) printf(" (%.0f %.0f)", qp[i][0], qp[i][1]);
                    printf("\n");
                    break;
                }
                for (int d = 0; d < 4; d++) {
                    int gx = (int)lroundf((p[0] - loc[0]) / STEP) + N / 2 + (d == 0) - (d == 1);
                    int gy = (int)lroundf((p[1] - loc[1]) / STEP) + N / 2 + (d == 2) - (d == 3);
                    float to[2] = { loc[0] + (float)(gx - N / 2) * STEP, loc[1] + (float)(gy - N / 2) * STEP };
                    if (gx < 0 || gy < 0 || gx >= N || gy >= N || seen[gx][gy]) continue;
                    memcpy(pl.pos, p, sizeof(p));
                    pl.pitch = 0.0f;
                    for (int st = 0; st < 40; st++) {
                        float ex = to[0] - pl.pos[0], ey = to[1] - pl.pos[1];
                        if (ex * ex + ey * ey < 9.0f) break;
                        pl.yaw = atan2f(ey, ex) * 57.29578f;
                        pk_player_update(&pl, col, 1.0f / 60.0f, 0, 1, 0, 0);
                    }
                    if (hypotf(to[0] - pl.pos[0], to[1] - pl.pos[1]) > 8.0f) continue;
                    seen[gx][gy] = 1;
                    par[qt] = qh - 1;
                    memcpy(qp[qt++], pl.pos, sizeof(qp[0]));
                }
            }
            printf("busca: %d celulas\n", qt);
            for (int gy = N / 2 + 12; gy >= N / 2 - 26 && got != k; gy--) {
                printf("|");
                for (int gx = N / 2 - 30; gx <= N / 2 + 32; gx++) putchar(seen[gx][gy] ? 'o' : '.');
                printf("| y %.0f\n", loc[1] + (float)(gy - N / 2) * STEP);
            }
        }
        printf("%s: ponto %d em %.1f s\n", got == k ? "OK" : "FALHOU", spot, f / 60.0f);
        pk_interact_free(&it);
        pk_collide_free(col);
        pk_scene_free(&sc);
    } else if (!strcmp(argv[4], "collbox") && argc >= 10) {
        /* collbox <mapa> x0 y0 x1 y1: instancias que bloqueiam o jogador na area (caixa da colisao) */
        static PkScene sc;
        memset(&sc, 0, sizeof(sc));
        pk_scene_add_level(&sc, &ios, &s, argv[5], PK_SCENE_ALWAYS_LOADED);
        float a[4];
        for (int i = 0; i < 4; i++) a[i] = (float)atof(argv[6 + i]);
        PkSceneMesh *all = sc.meshes;
        static char map[60][110];
        memset(map, '.', sizeof(map));
        int n = sc.nmeshes;
        sc.nmeshes = 1;
        for (int i = 0; i < n; i++) {
            float lo[3], hi[3];
            sc.meshes = &all[i];
            PkCollide *c = pk_collide_build(&ios, &s, &sc);
            pk_collide_bounds(c, lo, hi);
            if (pk_collide_tris(c) && lo[0] < a[2] && hi[0] > a[0] && lo[1] < a[3] && hi[1] > a[1])
                printf("%-28s %-34s x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f coll %d tris %d\n", sc.levels[all[i].level],
                       strrchr(all[i].mesh, '/') + 1, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], all[i].coll, pk_collide_tris(c));
            for (int gy = 0; gy < 60 && pk_collide_tris(c); gy++)
                for (int gx = 0; gx < 110; gx++) {
                    /* mesmas 2 esferas do pk_player, com raio 34 */
                    float x = a[0] + (a[2] - a[0]) * (float)gx / 109.0f, y = a[1] + (a[3] - a[1]) * (float)gy / 59.0f;
                    float p1[3] = { x, y, 83 }, p2[3] = { x, y, 150 };
                    if (pk_collide_push_xy(c, p1, 34, 0.71f) || pk_collide_push_xy(c, p2, 34, 0.71f)) {
                        char ch = (char)(strstr(all[i].mesh, "Table01") ? 'T' : strstr(all[i].mesh, "Pillararch") ? 'a' : strstr(all[i].mesh, "Pillar01") ? 'P' :
                                         strstr(all[i].mesh, "Wall") ? 'W' : strstr(all[i].mesh, "Backroom") ? 'B' : strstr(all[i].mesh, "Chest") ? 'C' : 'x');
                        if (map[gy][gx] == '.') map[gy][gx] = ch;
                        else if (map[gy][gx] != ch) map[gy][gx] = '#';
                    }
                }
            pk_collide_free(c);
        }
        for (int gy = 59; gy >= 0; gy--) printf("|%.110s| y %.0f\n", map[gy], a[1] + (a[3] - a[1]) * (float)gy / 59.0f);
        sc.meshes = all;
        sc.nmeshes = n;
        pk_scene_free(&sc);
    } else if (!strcmp(argv[4], "scene") && argc >= 6) {
        PkScene sc;
        memset(&sc, 0, sizeof(sc));
        pk_scene_add_level(&sc, &ios, &s, argv[5], PK_SCENE_ALWAYS_LOADED);
        for (int i = 2; i + 5 < argc; i++) pk_scene_add_level(&sc, &ios, &s, argv[5 + i - 1], 0);
        for (int i = 0; i < sc.nmeshes; i++) {
            const PkSceneMesh *m = &sc.meshes[i];
            printf("%-28s %-60s pos(%.1f %.1f %.1f) X(%.2f %.2f %.2f) Y(%.2f %.2f %.2f) Z(%.2f %.2f %.2f) cd%d no_main %d over %d %s\n",
                   sc.levels[m->level], m->mesh, m->m[12], m->m[13], m->m[14], m->m[0], m->m[1], m->m[2], m->m[4], m->m[5],
                   m->m[6], m->m[8], m->m[9], m->m[10], m->cdepth, m->no_main, m->nover, m->nover ? m->over[0] : "");
        }
        for (int i = 0; i < sc.ncams; i++) {
            const PkSceneCamera *c = &sc.cams[i];
            printf("camera %s (%s) pos(%.1f %.1f %.1f) frente(%.3f %.3f %.3f)\n", c->name, sc.levels[c->level], c->m[12],
                   c->m[13], c->m[14], c->m[0], c->m[1], c->m[2]);
        }
        printf("%d instancias, %d niveis, %d componentes de BP sem mesh\n", sc.nmeshes, sc.nlevels, sc.skipped_bp);
        pk_scene_free(&sc);
    } else if (!strcmp(argv[4], "mat")) {
        if (argc >= 6) {
            char cur[160];
            snprintf(cur, sizeof(cur), "%s", argv[5]);
            static PkMatLevel L;
            while (cur[0] && pk_mat_read_level(&ios, &s, cur, &L) == 0) {
                printf("%s (%s) blend %d 2s %d\n", cur, L.cls, L.blend_mode, L.two_sided);
                for (int i = 0; i < L.ntex; i++) printf("  tex '%s' = %s\n", L.tex[i].name, L.tex[i].tex);
                for (int i = 0; i < L.nvec; i++)
                    printf("  vec '%s' = %.3f %.3f %.3f %.3f\n", L.vec[i].name, L.vec[i].rgba[0], L.vec[i].rgba[1],
                           L.vec[i].rgba[2], L.vec[i].rgba[3]);
                snprintf(cur, sizeof(cur), "%s", L.parent);
            }
        } else {
            uint64_t tv = 0, tt = 0;
            for (uint32_t i = 0; i < ios.file_count; i++) {
                const char *p = ios.files[i].path;
                size_t l = strlen(p);
                if (l < 7 || strcmp(p + l - 7, ".uasset")) continue;
                test_mesh(&ios, &s, ios.files[i].toc_index, p, 2, &ok, &bad, &tv, &tt);
            }
        }
    } else if (!strcmp(argv[4], "mesh")) {
        uint64_t tv = 0, tt = 0;
        if (argc >= 6) {
            int idx = pk_ios_find(&ios, argv[5]);
            if (idx < 0) { fprintf(stderr, "nao achei %s\n", argv[5]); return 1; }
            test_mesh(&ios, &s, (uint32_t)idx, argv[5], 1, &ok, &bad, &tv, &tt);
        } else {
            for (uint32_t i = 0; i < ios.file_count; i++) {
                const char *p = ios.files[i].path;
                size_t l = strlen(p);
                if (l < 7 || strcmp(p + l - 7, ".uasset")) continue;
                test_mesh(&ios, &s, ios.files[i].toc_index, p, 0, &ok, &bad, &tv, &tt);
            }
        }
        printf("%d meshes ok, %d com erro; %llu vertices, %llu tris\n", ok, bad, (unsigned long long)tv,
               (unsigned long long)tt);
    } else if (!strcmp(argv[4], "smc") && argc >= 6) {
        int idx = pk_ios_find(&ios, argv[5]);
        if (idx < 0) { fprintf(stderr, "nao achei %s\n", argv[5]); return 1; }
        test_pkg(&ios, &s, (uint32_t)idx, argv[5], 1, &ok, &bad);
    } else {
        const char *ext = argc >= 6 ? argv[5] : ".umap";
        int pk = 0;
        for (uint32_t i = 0; i < ios.file_count; i++) {
            const char *p = ios.files[i].path;
            size_t l = strlen(p), le = strlen(ext);
            if (l < le || strcmp(p + l - le, ext)) continue;
            if (test_pkg(&ios, &s, ios.files[i].toc_index, p, 0, &ok, &bad) == 0) pk++;
        }
        printf("%d pacotes: %d exports nativos ok, %d com erro\n", pk, ok, bad);
    }
    pk_schema_free(&s);
    return bad != 0;
}
