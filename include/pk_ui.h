#ifndef PK_UI_H
#define PK_UI_H

#include <stdint.h>

#include "pk_font.h"
#include "pk_glyph.h"   /* PkUiFamily */

/* Desenho 2D da UI (sobre a cena): texto com atlas de glifos dinamico + retangulos. Coordenadas em pixels da tela
 * do Vita (960x544, origem no canto superior esquerdo). Cor = 0xRRGGBBAA. */

int   pk_ui_init(int screen_w, int screen_h);
void  pk_ui_shutdown(void);

/* Escala do layout da UE (desenhado em 1920x1080) para a tela do Vita. */
float pk_ui_layout_scale(void);
/* Tamanho de fonte da UE (pontos a 96 DPI, layout 1080p) -> pixels por em na tela do Vita. */
float pk_ui_points_to_px(float points);

void  pk_ui_begin(void);
/* y = linha de base. Retorna a largura em pixels. */
float pk_ui_text(const PkUiFamily *fam, float px, float x, float y, uint32_t rgba, const char *utf8);
/* idem; native = 0: tamanho vindo de uma escala (animada?), ver pk_glyph_raster_size */
float pk_ui_text_ex(const PkUiFamily *fam, float px, float x, float y, uint32_t rgba, const char *utf8, int native);
/* espaco a mais entre as letras (pixels) dos proximos pk_ui_text*; 0 = nenhum */
void  pk_ui_set_letter(float px);
float pk_ui_text_width(const PkUiFamily *fam, float px, const char *utf8);
/* metricas da face principal em pixels (ascendente positivo, descendente negativo) */
void  pk_ui_metrics(const PkUiFamily *fam, float px, float *ascent, float *descent);
void  pk_ui_rect(float x, float y, float w, float h, uint32_t rgba);
/* textura GL (RGBA) com coordenadas UV, cor multiplicada */
void  pk_ui_image(unsigned int tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                  uint32_t rgba);
/* parte da textura com alfa 255 e sem cor: sem mistura (e a GPU pode descartar o que esta atras) */
void  pk_ui_image_opaque(unsigned int tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1);
/* video com fundo verde (chroma key aproximado, igual ao do mundo) */
void  pk_ui_image_chroma(unsigned int tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                         uint32_t rgba);
/* carta queimando (pk_cardburn.h): prepare compila o programa na 1a vez e guarda a textura do padrao; burn = Dissolve, Preheat,
 * fase (fase > 1 espelha o padrao) */
void  pk_ui_burn_warm(void);   /* so compila (tela preta da carga) */
void  pk_ui_burn_prepare(unsigned int pattern);
void  pk_ui_image_burn(unsigned int tex, float x, float y, float w, float h, const float burn[3], float alpha);
/* rotacao (c, s, tx, ty em pixels da tela) aplicada aos proximos quads; NULL = desliga */
void  pk_ui_set_rotation(const float rot[4]);
/* transformacao geral: x' = m0 x + m4 y + m2; y' = m1 x + m5 y + m3 (rotacao = c, s, tx, ty, -s, c); NULL = desliga */
void  pk_ui_set_affine(const float m[6]);
/* depois dela, perspectiva: (x, y) em pixels -> (X, Y, W), colunas em h[0..2], h[3..5], h[6..8]; pixel = X/W, Y/W. NULL desliga */
void  pk_ui_set_persp(const float h[9]);
/* so com a perspectiva: o desenho acompanha a lente do video da carta (k do P_SKILL no pk_post.c); 0 desliga */
void  pk_ui_set_lens(float k);
/* as faces de uma familia mudaram (idioma): esquece medidas e glifos */
void  pk_ui_fonts_changed(void);
void  pk_ui_end(void);

/* estatisticas: glifos no atlas, reconstrucoes do atlas */
void  pk_ui_stats(int *glyphs, int *rebuilds);

#endif /* PK_UI_H */
