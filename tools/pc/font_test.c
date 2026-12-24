/* font_test <pak> <utoc> <conv_dir> <out.pgm>
 * Carrega Oswald-Medium (Font_Main) e NotoSerif-Black (Font_Heading), pega textos pt-BR do jogo com acentos e
 * compoe um PGM (fundo preto) para conferir a rasterizacao, a cobertura e as metricas. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_font.h"
#include "pk_iostore.h"
#include "pk_text.h"

#define W 1400
#define H 900

static uint8_t g_img[W * H];

/* desenha uma linha; retorna a largura. Glifos ausentes viram contagem em *missing. */
static float draw_line(const PkFont *f, float pts, float x, float y, const char *s, int *missing)
{
    float sc = pk_font_scale_for_points(f, pts), x0 = x;
    uint32_t prev = 0;
    while (*s) {
        uint32_t cp = pk_utf8_next(&s);
        if (cp == '\n') break;
        if (prev) x += pk_font_kern(f, prev, cp, sc);
        PkGlyph g;
        if (pk_font_glyph(f, cp, sc, &g) != 0) { (*missing)++; prev = 0; continue; }
        int gx = (int)(x + 0.5f) + g.xoff, gy = (int)(y + 0.5f) + g.yoff;
        for (int j = 0; j < g.h; j++)
            for (int i = 0; i < g.w; i++) {
                int px = gx + i, py = gy + j;
                if (px < 0 || py < 0 || px >= W || py >= H) continue;
                int v = g_img[py * W + px] + g.bitmap[j * g.w + i];
                g_img[py * W + px] = (uint8_t)(v > 255 ? 255 : v);
            }
        x += g.advance;
        pk_font_glyph_free(&g);
        prev = cp;
    }
    return x - x0;
}

static int has_non_ascii(const char *s)
{
    for (; *s; s++) if ((unsigned char)*s >= 0x80) return 1;
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "uso: font_test <pak> <utoc> <conv_dir> <out.pgm>\n"); return 2; }
    PkFont fm, fh;
    if (pk_font_load(&fm, "Oswald-Medium/Oswald-Medium", argv[1], argv[3]) != 0) return 1;
    if (pk_font_load(&fh, "NotoSerif/NotoSerif-Black", argv[1], argv[3]) != 0) return 1;
    PkIoStore ios;
    if (pk_ios_open(&ios, argv[2]) != 0) return 1;
    PkText t;
    if (pk_text_load(&t, &ios, "pt-BR") != 0) return 1;

    int missing = 0;
    float y = 70;
    draw_line(&fh, 36, 20, y, "Ação, coração e pão — ÁÉÍÓÚ ÂÊÔ ÃÕ Ç à", &missing);
    y += 60;
    draw_line(&fm, 24, 20, y, "Ação, coração e pão — ÁÉÍÓÚ ÂÊÔ ÃÕ Ç à 0123456789 !?.,:;()%", &missing);
    y += 50;
    /* textos reais do jogo (pt-BR) com acentos */
    int shown = 0;
    for (uint32_t i = 0; i < t.count && shown < 14; i++) {
        const char *s = t.texts[i];
        if (!s || !has_non_ascii(s) || strlen(s) > 90 || strchr(s, '\n') || strchr(s, '<')) continue;
        draw_line(&fm, 18, 20, y, s, &missing);
        printf("%s = %s\n", t.keys[i], s);
        y += 40;
        shown++;
    }
    /* cobertura total dos textos pt-BR na fonte principal */
    int total = 0, miss_main = 0;
    uint32_t seen_missing[64];
    int nseen = 0;
    for (uint32_t i = 0; i < t.count; i++) {
        const char *s = t.texts[i];
        while (s && *s) {
            uint32_t cp = pk_utf8_next(&s);
            if (cp < 0x20) continue;
            total++;
            if (!pk_font_has_glyph(&fm, cp)) {
                miss_main++;
                int k;
                for (k = 0; k < nseen && seen_missing[k] != cp; k++) {}
                if (k == nseen && nseen < 64) seen_missing[nseen++] = cp;
            }
        }
    }
    printf("cobertura Oswald-Medium nos textos pt-BR: %d/%d caracteres; ausentes:", total - miss_main, total);
    for (int k = 0; k < nseen; k++) printf(" U+%04X", seen_missing[k]);
    printf("\nglifos ausentes no desenho: %d\n", missing);

    FILE *o = fopen(argv[4], "wb");
    if (!o) return 1;
    fprintf(o, "P5\n%d %d\n255\n", W, H);
    fwrite(g_img, 1, sizeof(g_img), o);
    fclose(o);
    pk_text_free(&t);
    pk_ios_close(&ios);
    pk_font_free(&fm);
    pk_font_free(&fh);
    return 0;
}
