#ifndef PK_LIQUID_H
#define PK_LIQUID_H
/* Liquido dos tubos do placar (BCS_Board, struct LiquidSettings em +0x344, padroes do ctor 0x144e3eef0; o CDO do BP_Board
 * nao os muda) e bolhas (NS_BoardLiquidBubbles). Sem GL.
 *
 * Alvo do nivel = alcool atual / maximo, ate 1 (0x144e448c0); placar escondido, troca sem animacao ou 1o quadro: vai direto
 * (0x144e476b0). Simulacao por tubo (0x144e46ba0): nivel e inclinacao = molas amortecidas exatas (0x144e46620/0x144e468d0);
 * o tubo que anda ou gira empurra a superficie. Beber: +12 bolhas em 0,3 s (maximo 30) e +0,02 na velocidade do nivel
 * (0x144e42690/0x144e426f0; previa 0x144d71c20 = 8). ShakeBoard -> SloshLiquids 0x144e44440. Saida para o material
 * M_BoardLiquid: 0x144e47360.
 * Bolhas: os parametros User.* e os literais dos scripts foram lidos; a ligacao de cada literal com tamanho e subida e
 * deduzida (APROXIMACAO): 0,08..0,36 cm a 1,2..3 cm/s; rajada 0,1..0,46 cm a 4..7 cm/s; somem na superficie. */

#include "pk_fx.h"

#define PK_LIQ_BUBBLES 20

typedef struct {
    float x, z, vz, size;         /* x = lateral visto da camera; size 0 = livre */
} PkBubble;

typedef struct {
    int   ok, set;                /* set: alvo ja aplicado uma vez */
    float pos[3], ax[3], vel[3];  /* ponto seguido (0,0,19.735), eixo X e velocidade suavizada */
    float fill, fvel, goal, dir;
    float s[2], sv[2];            /* inclinacao no mundo e velocidade */
    float agit, rot;
    float burst, bsec, bacc;      /* rajada que falta, tempo dela, sobra */
    PkBubble b[PK_LIQ_BUBBLES];
} PkLiqTube;

typedef struct {
    PkLiqTube t[2];               /* 0 Fam (esquerda), 1 jogador */
    float     time, slosh_t, slosh_sign;
} PkLiquid;

/* o que o desenho precisa */
typedef struct {
    float height;                 /* cm; <= 0,05 = escondido */
    float slope[2], wave, k;      /* inclinacao no espaco do tubo, onda (cm) */
} PkLiqOut;

void pk_liquid_goal(PkLiquid *l, int i, int alcohol, int max, int snap);
void pk_liquid_burst(PkLiquid *l, int i, int n);     /* n < 1 = 12 */
void pk_liquid_slosh(PkLiquid *l, const float right[3], float force);
/* m = matriz do tubo (colunas X, Y, Z, posicao) */
void pk_liquid_tick(PkLiquid *l, int i, const float m[16], float dt);
int  pk_liquid_points(const PkLiquid *l, int i, const float m[16], const float cam[3], PkFxPoint *out, int max);
void pk_liquid_out(const PkLiquid *l, int i, const float m[16], PkLiqOut *o);
#endif
