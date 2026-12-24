/* Teste do cache de glifos (pk_glyph.c). uso: glyph_test <dir_fontes>
 * Repete no PC o que enchia o atlas no Vita real: um texto parado e o placar mudando de tamanho a cada quadro. */
#include <stdio.h>
#include <stdlib.h>

#include "pk_glyph.h"

static PkGlyphCache g;

static int text(const PkUiFamily *fam, float px, const char *s, int native, uint64_t now, int force_exact)
{
    int px4 = force_exact ? (int)(px * 4.0f + 0.5f) : pk_glyph_raster_size(&g, px, native, now), full = 0;
    while (*s) {
        const PkGlyphMetr *m = pk_glyph_metric(&g, fam, pk_utf8_next(&s));
        if (m->face && !pk_glyph_get(&g, m->face, m->gi, px4)) { pk_glyph_clear(&g); g.rebuilds++; full = 1; }
    }
    return full;
}

static int run(const PkUiFamily *fam, int old)
{
    pk_glyph_reset(&g);
    g.rebuilds = g.rasters = 0;
    for (int f = 0; f < 60 * 120; f++) {   /* 2 min andando: placar entre 12 e 90 px por em */
        uint64_t now = (uint64_t)f * 16667u;
        text(fam, 18.67f, "Você deve entender. Afinal, é uma dessas almas.", 1, now, old);
        float k = 0.5f + 0.5f * (float)((f * 7) % 1000) / 1000.0f;
        text(fam, 90.0f * k, "FAM 0123456789", 0, now, old);
        text(fam, 70.0f * k, "YOU 0123456789", 0, now, old);
    }
    printf("%s: %d reconstrucoes, %d rasterizacoes, %d glifos no atlas\n", old ? "tamanho exato (antes)" : "degraus", g.rebuilds,
           g.rasters, g.nglyphs);
    return g.rebuilds;
}

int main(int argc, char **argv)
{
    if (argc < 2) return 1;
    PkFont a;
    if (pk_font_load(&a, "Oswald-Medium/Oswald-Medium", NULL, argv[1]) != 0) return 1;
    PkUiFamily fam = { { &a }, 1, 0 };
    g.pix = malloc(PK_GLYPH_ATLAS * PK_GLYPH_ATLAS);
    int before = run(&fam, 1), after = run(&fam, 0), err = 0;
    if (after != 0 || before == 0) { printf("ERRO: reconstrucoes\n"); err = 1; }
    /* medidas iguais as do stb_truetype */
    const char *s = "AVATAR Tôo. Wá";
    uint32_t prev = 0;
    while (*s) {
        uint32_t cp = pk_utf8_next(&s);
        PkGlyph pg;
        if (pk_font_glyph(&a, cp, 1.0f, &pg) != 0) return 1;
        const PkGlyphMetr *m = pk_glyph_metric(&g, &fam, cp);
        if (m->adv != pg.advance) { printf("ERRO: avanco U+%04X\n", (unsigned)cp); err = 1; }
        if (prev && pk_glyph_kern(&g, &a, pk_font_glyph_index(&a, prev), m->gi) != pk_font_kern(&a, prev, cp, 1.0f)) err = 1;
        prev = cp;
        pk_font_glyph_free(&pg);
    }
    /* tamanho parado vira exato depois de 100 ms; nativo na hora */
    pk_glyph_reset(&g);
    int e0 = pk_glyph_raster_size(&g, 21.0f, 0, 1000000), e1 = pk_glyph_raster_size(&g, 21.0f, 0, 1090000);
    int e2 = pk_glyph_raster_size(&g, 21.0f, 0, 1110000), e3 = pk_glyph_raster_size(&g, 21.0f, 0, 2000000);
    if (e0 == 84 || e1 == 84 || e2 != 84 || e3 == 84 || pk_glyph_raster_size(&g, 21.0f, 1, 0) != 84) { printf("ERRO: parado %d %d %d %d\n", e0, e1, e2, e3); err = 1; }
    printf(err ? "FALHOU\n" : "glyph_test ok\n");
    return err;
}
