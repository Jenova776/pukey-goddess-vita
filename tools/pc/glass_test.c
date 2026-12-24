/* Teste dos copos no PC: glass_test <utoc> <global.utoc> <schema.bin> [drink_id] [placed_by]
 * Carrega LV_Sandbox_MainGame (handler da cena), poe um copo, anima e imprime a lista de desenho. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_glass.h"
#include "pk_scene.h"

static void dump(const PkGlassSys *gs, const char *what)
{
    PkGlassQuad q[16];
    int n = pk_glass_draw_list(gs, q, 16);
    printf("-- %s: %d quads\n", what, n);
    for (int i = 0; i < n; i++)
        printf("   %s fatia %d cor (%.2f %.2f %.2f) v0 (%.1f %.1f %.1f) v2 (%.1f %.1f %.1f) uv0 (%.3f %.3f)\n",
               q[i].tex ? q[i].tex : "-", q[i].slice, q[i].color[0], q[i].color[1], q[i].color[2], q[i].xyz[0][0],
               q[i].xyz[0][1], q[i].xyz[0][2], q[i].xyz[2][0], q[i].xyz[2][1], q[i].xyz[2][2], q[i].uv[0][0], q[i].uv[0][1]);
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "uso: glass_test <utoc> <global.utoc> <schema.bin> [drink] [placed_by]\n"); return 1; }
    PkIoStore ios, g;
    if (pk_ios_open(&ios, argv[1]) != 0 || pk_ios_open(&g, argv[2]) != 0) return 1;
    PkSchema s;
    if (pk_schema_load(&s, argv[3], &g) != 0) return 1;
    static PkScene sc;
    memset(&sc, 0, sizeof(sc));
    pk_scene_add_level(&sc, &ios, &s, "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_MainGame", PK_SCENE_ALWAYS_LOADED);
    int h = pk_scene_find_class(&sc, "BP_GrassPlacementHandler");
    if (h < 0) { fprintf(stderr, "sem handler na cena\n"); return 1; }
    const PkSceneActor *a = &sc.actors[h];
    float hp[3] = { a->m[12], a->m[13], a->m[14] };
    static PkGlassSys gs;
    if (pk_glass_init(&gs, &ios, &s, hp, a->vec) != 0) { fprintf(stderr, "init falhou\n"); return 1; }
    int drink = argc > 4 ? atoi(argv[4]) : 10, by = argc > 5 ? atoi(argv[5]) : 0;
    pk_glass_add(&gs, drink, by);
    dump(&gs, "t=0");
    for (int i = 0; i < 30; i++) pk_glass_update(&gs, 1.0f / 30.0f);
    dump(&gs, "t=1");
    pk_glass_add(&gs, 20, by);
    pk_glass_add(&gs, 20, by);
    pk_glass_wait_select(&gs);
    pk_glass_input(&gs, 1, 0);
    dump(&gs, "3 copos, foco a direita");
    pk_glass_input(&gs, 0, 1);
    for (int i = 0; i < 30; i++) pk_glass_update(&gs, 1.0f / 30.0f);
    printf("escolhido %d eventos %d flipbook %d\n", gs.picked, gs.events, gs.g[gs.picked >= 0 ? gs.picked : 0].fb);
    pk_glass_free(&gs);
    return 0;
}
