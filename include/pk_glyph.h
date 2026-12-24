#ifndef PK_GLYPH_H
#define PK_GLYPH_H

/* Cache de glifos da UI (sem GL; testado em tools/pc/glyph_test.c): atlas G8, medidas por caractere e a escolha do
 * tamanho em que cada texto e rasterizado.
 *
 * Tamanho: texto parado usa o tamanho exato (passos de 1/4 de pixel). Texto cujo tamanho muda a cada quadro (escala
 * animada do UMG, placar do BP_Board visto com o jogador andando) usa degraus de 2^(1/4) e e desenhado reduzido: antes
 * cada quadro criava todos os glifos num tamanho novo e enchia o atlas (18 reconstrucoes numa exploracao no Vita real). */

#include <stdint.h>

#include "pk_font.h"

#define PK_GLYPH_ATLAS  1024
#define PK_GLYPH_HASH   4096     /* potencia de 2 */
#define PK_GLYPH_METR   2048
#define PK_GLYPH_KERN   2048
#define PK_GLYPH_SIZES  32
#define PK_GLYPH_STABLE_US 100000u   /* tamanho igual por este tempo = texto parado */
#define PK_GLYPH_GAP_US    250000u   /* sem uso por este tempo = recomeca a contagem */

#define PK_UI_MAX_FACES 8

/* Familia = face principal + faces de reserva (glifo ausente na 1a -> procura nas seguintes). */
typedef struct {
    const PkFont *faces[PK_UI_MAX_FACES];
    int           nfaces;
    int           metric;     /* face que da a altura da linha e a linha de base (a padrao do CompositeFont) */
} PkUiFamily;

typedef struct {
    const PkFont *face;       /* NULL = vazio */
    uint32_t      gi;         /* indice do glifo na face */
    int           px4;        /* tamanho em 1/4 de pixel */
    int16_t       x, y, w, h; /* no atlas */
    int16_t       xoff, yoff;
    int           ok;         /* 0 = glifo sem bitmap (espaco) ou falhou */
} PkGlyphSlot;

typedef struct {
    const PkUiFamily *fam;
    uint32_t          cp;
    const PkFont     *face;   /* NULL = nenhuma face tem o caractere */
    uint32_t          gi;
    float             adv;    /* avanco em unidades da fonte */
} PkGlyphMetr;

typedef struct { const PkFont *face; uint32_t a, b; float k; } PkGlyphKern;
typedef struct { int px4; uint64_t first, last; } PkGlyphSize;

typedef struct {
    uint8_t    *pix;          /* PK_GLYPH_ATLAS^2 bytes (linear), do chamador */
    int         cx, cy, row_h, nglyphs, rebuilds, rasters;
    PkGlyphSlot hash[PK_GLYPH_HASH];
    PkGlyphMetr metr[PK_GLYPH_METR];
    PkGlyphKern kern[PK_GLYPH_KERN];
    PkGlyphSize size[PK_GLYPH_SIZES];
} PkGlyphCache;

/* Zera o atlas (com um bloco branco 4x4 em (0,0) para os retangulos). As medidas continuam validas. */
void pk_glyph_clear(PkGlyphCache *c);
/* Troca de fontes: esquece tudo. */
void pk_glyph_reset(PkGlyphCache *c);
/* px4 em que o texto de tamanho 'px' deve ser rasterizado; native = texto sem escala (exato desde o 1o quadro). */
int  pk_glyph_raster_size(PkGlyphCache *c, float px, int native, uint64_t now_us);
/* Medida do caractere na familia (nunca NULL; face == NULL se nao ha glifo). */
const PkGlyphMetr *pk_glyph_metric(PkGlyphCache *c, const PkUiFamily *fam, uint32_t cp);
/* Kerning entre dois glifos da mesma face, em unidades da fonte. */
float pk_glyph_kern(PkGlyphCache *c, const PkFont *f, uint32_t gi_a, uint32_t gi_b);
/* Glifo no atlas (rasteriza na 1a vez). NULL = atlas cheio: o chamador desenha o que falta, pk_glyph_clear e repete. */
const PkGlyphSlot *pk_glyph_get(PkGlyphCache *c, const PkFont *f, uint32_t gi, int px4);

/* Tailandes: troca o caractere pela forma de contexto do subconjunto (codigos privados de tools/convert_fonts_lang.py).
 * st comeca zerado em cada texto; rest = o que vem depois do caractere. Fora do tailandes devolve cp. */
typedef struct { uint8_t tall, upper, tone; } PkThai;
uint32_t pk_thai_shape(PkThai *st, uint32_t cp, const char *rest);

#endif /* PK_GLYPH_H */
