#ifndef PK_CARDBURN_H
#define PK_CARDBURN_H

/* Queima da carta descartada (BCS_HandCardsWidget, tick 0x144e72a00; sem GL).
 *  - padrao "PTex" = M_BurnPBake (shader compilado): ruido de valor de 5 oitavas + distancia da borda; o original o assa em 225x400
 *    por carta (Seed propria), aqui um so de 112x200 para todas, espelhado conforme a carta (APROXIMACAO);
 *  - cor = M_SkillCardBurn (shader compilado, parametros padrao do material): carvao, calor e brilho na frente da queima;
 *  - tempos (ctor 0x144d10897): DiscardBurnDelay 0,05, DiscardBurnSeconds 0,55, DiscardBurnFXLinger 0,4.
 *  - faiscas do WB_CardBurnFX (NS_CardBurnFX, emissor Embers): literais lidos dos scripts (vida 0,35..0,8 s, subida 60..140
 *    px/s, tamanho ate 6 px numa carta de 225x400), nascendo na frente da queima. APROXIMACAO: so um calculo por carta, sem
 *    ruido, em retangulos; acabam com a carta (o original ainda as deixa 0,4 s).
 * UNIMPL: labaredas do M_UI_BurnFireField (32 amostras por pixel). */

#include <stdint.h>

#define PK_BURN_W 112
#define PK_BURN_H 200
#define PK_BURN_DELAY 0.05f
#define PK_BURN_SECS  0.55f

/* linhas y0..y1-1 do padrao em px (RGBA): R = (P + 0,25)/1,5; depois de todas, pk_cardburn_finish faz G = P suavizado e
 * B = (escala da faixa - 1)/5 */
void  pk_cardburn_rows(uint8_t *px, int y0, int y1);
void  pk_cardburn_finish(uint8_t *px);
/* t desde a confirmacao -> Dissolve e Preheat */
void  pk_cardburn_time(float t, float *dissolve, float *preheat);
/* a mesma conta do shader (pk_ui.c, modo 3), para o teste no PC: rgba da carta (sRGB 0..1) -> resultado */
void  pk_cardburn_shade(float c[4], const float pat[3], float u, float v, float dissolve, float preheat, float phase);

#define PK_BURN_EMBERS 18
/* faisca i com a queima em 'dissolve': x, y (0..1 da carta, y para baixo), lado (px de 225x400) e cor sRGB + alfa. 0 = apagada */
int   pk_cardburn_ember(int i, float dissolve, int mirror, float *x, float *y, float *size, float rgba[4]);

#endif /* PK_CARDBURN_H */
