#ifndef PK_RABBIT_H
#define PK_RABBIT_H

/* Coelhos (BP_InteractObject_Rabbit), recados/dicas (DA_Tips) e quadros especiais da exploracao, sem GL.
 *
 * Origem (executavel / assets):
 *  - Sorteio 0x144e1e490 (chamado por 0x144e16ae0 ao entrar na busca) com RabbitRules, CoinRabbitSpots e CoinRabbitChance do
 *    ctor BCS_MainGameRuleDataAsset 0x144de7ff0. RNG = FRandomStream (x = x*0xbb38435 + 0x3619636b; fracao dos 23 bits
 *    altos). O coelho de moedas so existe na vitoria e com os 14 recados ja obtidos (0x144e36c30 / 0x144e36790).
 *  - Recados: TextKey do DA_Tips; titulo "<chave>_TITLE", corpo "<chave>_TEXT" (0x144e36ab0 / 0x144e36850).
 *  - Quadros: tabela 0x14793cd6c = pares (ponto, pre-requisito) (32,0), (19,32), (31,19); liberado sem pre-requisito, com
 *    o final 7 alcancado (0x144e0c480) ou com o quadro anterior visto (0x144e0c000).
 * ModoDesafio (ChallengeMode) nao portado: outra lista de pontos e chance 0,3. */

#include <stdint.h>

#define PK_RABBIT_MAX    8
#define PK_RABBIT_SPOTS 34     /* SpotID < 34 */
#define PK_TIP_MEMOS    14     /* Memo000 .. Memo120 (de 10 em 10) e Memo140; depois PaintingMemo01..03 */
#define PK_TIP_COUNT    17
#define PK_TIP_LUST     31     /* "LustSoul" (CS_EVENT_090_00): fora do DA_Tips, so libera as DA_Soul_Unique_Lust* */

typedef struct { int spot, memo; } PkRabbitDraw;   /* memo = indice da dica ou -1 (coelho de moedas) */

typedef struct {
    const uint8_t *present;    /* [PK_RABBIT_SPOTS]: ponto com coelho na cena */
    int            win, level, fam_won;
    uint32_t       tips;       /* dicas obtidas (bit = indice) */
    uint32_t       seed;
} PkRabbitIn;

int         pk_rabbit_draw(const PkRabbitIn *in, PkRabbitDraw out[PK_RABBIT_MAX]);
/* RabbitSprite.SpriteColor (linear) da instancia no LV_Sandbox_MainGame_InteractObject */
void        pk_rabbit_color(int spot, float rgb[3]);
int         pk_tip_find(const char *id);                       /* "Memo000", "PaintingMemo01", "LustSoul" -> indice ou -1 */
void        pk_tip_key(int tip, char *out, int cap);           /* TextKey do DA_Tips ("SYS_MEMO_000") */
int         pk_painting_find(const char *id);                  /* "FamRoomPainting" 0, "ToiletPainting" 1, "BarPainting" 2 */
uint32_t    pk_painting_open(uint32_t seen, uint32_t endings); /* bits liberados */
int         pk_painting_bit(int spot);                         /* 32 -> 0, 19 -> 1, 31 -> 2; senao -1 */

#endif /* PK_RABBIT_H */
