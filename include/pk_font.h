#ifndef PK_FONT_H
#define PK_FONT_H

#include <stddef.h>
#include <stdint.h>

/* Face de fonte do jogo (.ufont = u32 tamanho + sfnt TTF/OTF), rasterizada com stb_truetype.
 * Sem GL: testavel no PC. O atlas/desenho fica em src/gfx/pk_ui.c. */
typedef struct {
    void    *info;      /* stbtt_fontinfo */
    uint8_t *data;      /* .ufont inteiro (o sfnt comeca em data + 4) */
    int      ascent, descent, line_gap;   /* unidades da fonte */
    int      units_per_em;
    char     name[64];
} PkFont;

typedef struct {
    int      w, h;          /* bitmap */
    int      xoff, yoff;    /* do ponto de origem (linha de base) ate o canto superior esquerdo */
    float    advance;       /* em pixels */
    uint8_t *bitmap;        /* cobertura 8 bits (malloc; pk_font_glyph_free) */
} PkGlyph;

/* Toma posse de 'ufont' (malloc). 0 ou <0. */
int   pk_font_load_mem(PkFont *f, uint8_t *ufont, size_t size, const char *name);
/* face = caminho sem extensao a partir de Bacchus/Gameplay/Font/ (ex. "Oswald-Medium/Oswald-Medium").
 * Tenta o .pak do jogo (se pak_path != NULL e existir) e depois <conv_dir>/<face>.ufont. */
int   pk_font_load(PkFont *f, const char *face, const char *pak_path, const char *conv_dir);
void  pk_font_free(PkFont *f);

/* Escala da UE: tamanho em pontos a 96 DPI -> pixels por em = pt * 96 / 72. */
float pk_font_scale_for_points(const PkFont *f, float points);
int   pk_font_has_glyph(const PkFont *f, uint32_t cp);
int   pk_font_glyph(const PkFont *f, uint32_t cp, float scale, PkGlyph *g);
void  pk_font_glyph_free(PkGlyph *g);
/* idem pelo indice do glifo (o cache do pk_glyph.c guarda o indice); medidas em unidades da fonte */
uint32_t pk_font_glyph_index(const PkFont *f, uint32_t cp);
int   pk_font_glyph_gi(const PkFont *f, uint32_t gi, float scale, PkGlyph *g);
float pk_font_advance_gi(const PkFont *f, uint32_t gi);
float pk_font_kern_gi(const PkFont *f, uint32_t a, uint32_t b);
float pk_font_kern(const PkFont *f, uint32_t a, uint32_t b, float scale);

/* Decodifica 1 codepoint UTF-8 e avanca *s (byte invalido -> U+FFFD). */
uint32_t pk_utf8_next(const char **s);

#endif /* PK_FONT_H */
