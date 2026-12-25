/* Boca da Fam e portas: mouth_test <utoc> <global.utoc> <schema.bin> [voz ...] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_fammouth.h"
#include "pk_notice.h"

int main(int argc, char **argv)
{
    PkIoStore ios, glob;
    PkSchema s;
    int bad = 0;
    if (argc < 4 || pk_ios_open(&ios, argv[1]) != 0 || pk_ios_open(&glob, argv[2]) != 0 ||
        pk_schema_load(&s, argv[3], &glob) != 0) return 1;
    PkMouth m;
    int n = pk_mouth_init(&m, &s, &ios);
    printf("clipes: %d\n", n);
    if (n != 11) bad++;
    for (int i = 0; i < n; i++) {
        const PkMouthClip *c = &m.clip[i];
        const char *tex;
        float uv[4];
        for (int st = 1; st <= 2; st++)
            for (int f = 0; f < c->frames; f++)
                if (!pk_mouth_rect(c, st, f, &tex, uv) || uv[0] < 0 || uv[1] < 0 || uv[2] > 1 || uv[3] > 1) bad++;
        int ok = pk_mouth_rect(c, 1, 0, &tex, uv);
        printf("%-34s %dx%d %2d quadros, pequena %d tex, grande %d tex, q0 %d uv %.4f %.4f %.4f %.4f\n", c->movie, c->w, c->h, c->frames,
               c->s[0].ntex, c->s[1].ntex, ok, uv[0], uv[1], uv[2], uv[3]);
    }
    if (!pk_mouth_clip(&m, "ux0:data/pukey/conv/Movie/Fam/T_FAM_STANDBY_A_TYPEA_01.mp4")) bad++;
    if (pk_mouth_clip(&m, "Movie/Fam/T_FAM_STANDBY_A_TYPEA_07.mp4")) bad++;
    for (int i = 4; i < argc; i++) {
        char p[256];
        snprintf(p, sizeof(p), "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Audio/Voice/%s.uasset", argv[i]);
        int k = pk_mouth_voice(&m, &s, &ios, p), last = 0, sw = 0;
        float end = k > 0 ? m.env[(k - 1) * 2] : 0;
        printf("%s: %d pontos, %.2f s, pico %.4f: ", argv[i], k, end, m.peak);
        m.state = 0;
        m.held = 1;
        for (float t = 0; t < end + 0.3f; t += 1.0f / 60) {
            int st = pk_mouth_tick(&m, 1.0f / 60, t);
            if (st != last) sw++;
            last = st;
            if ((int)(t * 60) % 3 == 0) putchar(" oO"[st]);
        }
        printf(" (%d trocas, fim %d)\n", sw, last);
        if (k <= 0 || !sw || last) bad++;
    }
    pk_mouth_free(&m);
    /* portas */
    static PkScene sc;
    if (pk_scene_add_level(&sc, &ios, &s, "/Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_MainGame", PK_SCENE_ALWAYS_LOADED) < 0) return 1;
    printf("atores: %d de %d\n", sc.nactors, PK_SCENE_MAX_ACTORS);
    static const struct { float x, y, fx, fy; int away, lv; unsigned keys; const char *want; int speech; } k_t[] = {
        { 600, -115, 1, 0, 0, 1, 0, "SYS_BAR_DOOR", 0 }, { 600, -115, -1, 0, 0, 1, 0, NULL, 0 }, { 400, -115, 1, 0, 0, 1, 0, NULL, 0 },
        { 600, -115, 1, 0, 1, 1, 1u << 17, "SYS_BAR_FAMROOM_DOOR", 0 }, { 600, -115, 1, 0, 0, 1, 1u << 17, "BAR_F_NEXTBATTLE_PHASE000_100", 1 },
        { 600, -115, 1, 0, 0, 3, 1u << 17, "BAR_F_NEXTBATTLE_PHASE020_000", 1 }, { -320, 22, -1, 0, 0, 1, 0, "SYS_BAR_TOILET_DOOR", 0 },
        { -320, 22, 0, 1, 0, 1, 0, NULL, 0 } };
    for (size_t i = 0; i < sizeof(k_t) / sizeof(k_t[0]); i++) {
        PkApproachIn in = { { k_t[i].x, k_t[i].y, 94 }, { k_t[i].x, k_t[i].y }, { k_t[i].fx, k_t[i].fy }, k_t[i].away, k_t[i].lv, k_t[i].keys };
        const char *key;
        int sp, a = pk_approach_pick(&sc, &in, &key, &sp);
        int ok = (!key && !k_t[i].want) || (key && k_t[i].want && !strcmp(key, k_t[i].want) && sp == k_t[i].speech);
        printf("porta %u: ator %d %s%s %s\n", (unsigned)i, a, key ? key : "(nada)", sp ? " (fala)" : "", ok ? "OK" : "FALHOU");
        bad += !ok;
    }
    printf("%s\n", bad ? "FALHOU" : "OK");
    return bad != 0;
}
