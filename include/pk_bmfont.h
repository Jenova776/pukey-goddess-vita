#ifndef PK_BMFONT_H
#define PK_BMFONT_H

#include <stdint.h>

/* Letras 5x7 proprias do port (desenhadas a mao aqui, sem copiar de lugar nenhum) para as telas de erro: nao dependem dos arquivos do jogo, do
 * vitaGL nem do compilador de shaders. UTF-8, ASCII + Latin-1 (acentos montados por cima da letra). */
#define PK_BMF_W 6     /* avanco por letra, em pontos (multiplicar pela escala) */
#define PK_BMF_H 12    /* altura da linha: 3 de acento, 7 da letra, 2 de cedilha */

/* desenha uma linha num buffer 0xAABBGGRR de w x h; devolve o x final. Nada sai do buffer */
int pk_bmfont_draw(uint32_t *fb, int stride, int w, int h, int x, int y, int scale, uint32_t color, const char *utf8);
/* idem com quebra por palavra em 'width' pontos de tela; devolve o y da proxima linha */
int pk_bmfont_wrap(uint32_t *fb, int stride, int w, int h, int x, int y, int width, int scale, uint32_t color, const char *utf8);

#endif
