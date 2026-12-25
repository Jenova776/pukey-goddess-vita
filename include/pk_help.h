#ifndef PK_HELP_H
#define PK_HELP_H

/* Botoes "?" (WB_Guide_Button, BCS_HelpOpenButton.HelpKind) do jogo principal, sem GL.
 * EBCS_HelpKind: 0 DrinkDeck, 1 FamTrick, 2 Round, 3 Coin, 4 DrunkTrick, 5 ActiveFamTrick, 7 BarDrink, 8 Level, 9 SoulTrick.
 * Visivel (0x144e673a0) por estado: 0 e 2 na escolha das bebidas; 1 na sugestao de regra; 3 nas duas e nas cartas com custo;
 * 4 nas cartas de truque e no "Ver mao"; 5 com regra da Fam ativa. (7 = pk_chobi list_help, 8 = pk_growth, 9 = alma com truque novo ou subindo, 0x144e2fff0)
 * Texto (0x144e68000): HELP_0x0_TITLE/_TEXT no WB_TutorialDialog; Round no Modo Desafio = SYS_DIALOGUE_99inHELL; ActiveFamTrick =
 * WB_MainGame_FamTrickHelpDialog (0x144e66f70; FadeInSeconds 0,2, ctor 0x144e66480).
 * Escolha das bebidas (0x144e50610, BCS_HandChoiceWidget): fila de baixo para cima com os "?" e, logo depois do DrinkDeck (0), a fileira de
 * garrafas. Cima e baixo andam na fila; baixo no primeiro volta a mao; entra na fileira pela ultima garrafa vista, senao a do meio;
 * esquerda/direita entre as garrafas, nas pontas "?" das moedas (3) e da rodada (2), que voltam para elas. X na garrafa nao faz nada (ninguem
 * escuta Event.Drink.Selected). O "Ver mao" fica no Triangulo, fora da fila. Toque na garrafa = foco (o cursor do original).
 * Nos outros estados: no original proxies HelpNav_* invisiveis sobre os botoes (0x144e50610) entram na navegacao do Slate. APROXIMACAO: cima =
 * "?" mais perto, setas = vizinho mais perto naquela direcao, baixo sem vizinho ou O = volta. */

#include "pk_chobi.h"
#include "pk_hud.h"
#include "pk_maingame.h"

#define PK_HELP_MAX 8

typedef struct {
    PkWidgetSys *ws[PK_HELP_MAX];
    PkWNode     *node[PK_HELP_MAX];
    uint8_t      kind[PK_HELP_MAX], idx[PK_HELP_MAX];
    int          n, focus;       /* focus -1 = nenhum */
    int          bottle;         /* garrafa com foco (-1 = nenhuma) */
    int          tap_bottle;     /* host: garrafa sob o toque deste quadro ou -1 */
    int          back;           /* mao focada antes (-1 = nenhuma) */
    int          soul;           /* alma do ponto aberto + 1 (host; 0 = nenhuma): "?" do WB_CommonDialogue_ForSearch */
    int          soul_seen, soul_ok;   /* 0x144e2fff0 da ultima alma */
    PkWidgetSys  dlg;            /* WB_MainGame_FamTrickHelpDialog ou WB_SoulTrickHelpDialog */
    int          dlg_on;
    float        dlg_t;
} PkHelp;

void pk_help_init(PkHelp *h);
/* chamar todo quadro. dir 1 cima 2 baixo 3 esq 4 dir. 1 = a entrada do quadro foi usada aqui */
int  pk_help_tick(PkHelp *h, PkMainGame *m, PkHud *hud, PkChobi *c, float dt, int dir, int ok, int cancel, int tap, float tx, float ty);
/* a partida acabou (os widgets foram soltos) */
void pk_help_free(PkHelp *h);

#endif /* PK_HELP_H */
