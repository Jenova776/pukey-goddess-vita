#ifndef PK_CHECK_H
#define PK_CHECK_H

/* "Ver status" e "Ver mao" (BCS_StatusCheckButton / BCS_StatusCheckWidget) e glifos de botao, sem GL.
 *  - Clique 0x144d35400: Phase 1 (WB_MainGame.StatusCheckButton, texto ING_090) -> 0x144e8e1b0; Phase 3
 *    (WB_Choise.HandCheckButton, ING_091) -> 0x144e8d6a0 (so com cartas na mao). Abre WB_MainGame_StatusCheck /
 *    WB_MainGame_HandCheck (0x144e8d7c0), esconde o HUD e grava +0x351 = 1 no gerente de camera = camera WatchBoard.
 *  - Glifos: BCS_DeveloperSettings_ButtonGuide ctor 0x144e4acd0, coluna PlayStation (fonte promptfont): Action 0 menu U+21E8,
 *    1 confirmar U+21E3, 3 interagir U+21E3. O 5 (voltar) nao esta no ctor: aqui U+21E2 (circulo, o botao que volta no Vita).
 *  APROXIMACAO: os botoes aparecem sem o deslize (SlideInSeconds 0,35); atalho Triangulo; a mao usa a tela
 *  WB_MainGame_BeforeStart_V2 so para leitura. UNIMPL: dicas ao passar o cursor sobre o placar (OnBeginCursorOver). */

#include "pk_widget.h"
#include "pk_confirm.h"

#define PK_GLYPH_MENU "\xE2\x87\xA8"
#define PK_GLYPH_OK   "\xE2\x87\xA3"
#define PK_GLYPH_BACK "\xE2\x87\xA2"

void pk_glyph_set(PkWidgetSys *ws, PkWNode *n, const char *glyph);

enum { PK_CHECK_NONE = 0, PK_CHECK_STATUS = 1, PK_CHECK_HAND = 3 };
typedef struct {
    PkWidgetSys ws;
    int   mode;
    float t;
} PkCheck;

int  pk_check_open(PkCheck *c, int mode, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host);
/* 1 = pediu para fechar (O, X, Triangulo ou toque em Voltar) */
int  pk_check_input(PkCheck *c, float dt, int back, int ok, int tap, float tx, float ty);
void pk_check_close(PkCheck *c);

#endif /* PK_CHECK_H */
