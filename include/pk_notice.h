#ifndef PK_NOTICE_H
#define PK_NOTICE_H

/* Avisos curtos por cima do jogo (sem GL).
 *
 * 1) Salvamento automatico: WB_AutoSaveToast (BCS_AutoSaveToastWidget, ctor 0x144cc9110: DisplaySeconds 2,5). O
 *    BCS_AutoSaveToastSubsystem escuta o fim do salvamento (0x144e69df0) e chama ShowToast 0x144cd2480: escondido ou saindo ->
 *    toca In; o relogio recomeca a cada pedido; no fim 0x144e69eb0 toca Out e, terminada a animacao, o widget sai.
 *
 * 2) Portas: BCS_ApproachMessageActor (ctor 0x144dc7450: bRequireFacing 1, MaxFacingAngle 60; caixa do Trigger 90 x 90 x 120).
 *    Com o jogador dentro da caixa e a camera virada para o ator (0x144dc78a0: so no plano XY; em cima do ator vale como de
 *    frente), 0x144dc7c60 escolhe: Fam no quarto ou desafio e MessageWhileFamUnavailable -> ela; senao a 1a KeyVariant com chave
 *    possuida e MinGameLevel <= nivel -> fala da Fam com voz, so com a fala livre; senao ApproachMessage. Saiu ou virou: some.
 *    Atores do LV_Sandbox_MainGame_InteractObject: BP_ApproachMessage (porta do banheiro) e BP_Event000_DoorMessage (entrada; textos
 *    do CDO, KeyVariants da instancia). Texto no WB_ApproachMessage do WB_SharedDialogue, opacidade em 0,2 s (ctor 0x144cc8c30,
 *    0x144e76790). */

#include "pk_scene.h"
#include "pk_widget.h"

typedef struct {
    PkWidgetSys ws;
    PkWAnim     in, out;
    int         ok, st;            /* st: 0 escondido, 1 na tela, 2 saindo */
    float       t, left;           /* tempo da animacao; ate sair */
} PkToast;

int  pk_toast_init(PkToast *t, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host);
void pk_toast_free(PkToast *t);
void pk_toast_show(PkToast *t);
/* 1 = desenhar t->ws */
int  pk_toast_tick(PkToast *t, float dt);

#define PK_APPROACH_KEY_GOLD 17    /* ponto da chave de ouro (pk_maingame_key_spots) */
typedef struct {
    float    pos[3];               /* centro da capsula */
    float    eye[2], fwd[2];       /* camera no plano XY */
    int      fam_away;             /* Fam no quarto ou desafio */
    int      level;
    unsigned keys;                 /* pk_maingame_key_spots */
} PkApproachIn;

/* ator com mensagem agora (indice em sc->actors) ou -1; *key = chave do texto; *speech = fala da Fam com voz */
int  pk_approach_pick(const PkScene *sc, const PkApproachIn *in, const char **key, int *speech);

/* texto do WB_ApproachMessage com o fade: node = widget dentro de ws. key NULL = esconder */
typedef struct { float a, from, to, t; char key[48]; } PkApproachText;
/* 1 = mudou (refazer o layout) */
int  pk_approach_text(PkApproachText *s, PkWidgetSys *ws, const PkText *text, const char *key, float dt);

#endif /* PK_NOTICE_H */
