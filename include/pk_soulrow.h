#ifndef PK_SOULROW_H
#define PK_SOULROW_H

/* Almas recentes nas telas (sem GL): SoulPanel + SoulPopup do WB_GameMenu (0x144e5f640) e do WB_SoulResult (0x144e7e930), com
 * WB_GameMenu_SoulButton (SoulButtonClass dos dois CDOs). Icone = Flipbook do menu tocando no brush de tamanho fixo.
 * Foco (0x144e60340): SoulPopup visivel com SoulName e DescriptionSub; sem foco (0x144e60430): Collapsed.
 * E o WB_SoulTrickHelpDialog ("?" da alma, 0x144e805f0). */

#include "pk_glass.h"
#include "pk_maingame.h"

typedef struct PkSoulRow {
    int         n, focus;            /* focus -1 = nenhum */
    PkWNode    *btn[PK_SOUL_RECENT], *im[PK_SOUL_RECENT], *popup;
    PkFlipbook  fb[PK_SOUL_RECENT];
    int         soul[PK_SOUL_RECENT], cur[PK_SOUL_RECENT];
    float       t;
    PkWAnim     in;                  /* WB_SoulResult: animacao In ao abrir (0x144e7f140) */
    int         in_on;
    float       in_t;
} PkSoulRow;

/* le mg->soul.recent; retorna quantos */
int  pk_soulrow_open(PkSoulRow *r, PkWidgetSys *ws, PkMainGame *mg);
void pk_soulrow_free(PkSoulRow *r);
int  pk_soulrow_tick(PkSoulRow *r, PkWidgetSys *ws, float dt);          /* 1 = mudou o quadro (refazer o layout) */
void pk_soulrow_focus(PkSoulRow *r, PkWidgetSys *ws, const PkMainGame *mg, int i);
int  pk_soulrow_hit(const PkSoulRow *r, float tx, float ty);            /* -1 = nenhum */

/* 0x144e2fff0: truques que a alma libera (bebidas dela) ou sobe de nivel; retorna quantos (indices em mg->skills) */
int  pk_soul_tricks(const PkMainGame *mg, int soul, int *skill, int *rank, int max);
/* WB_SoulTrickHelpDialog em ws (pk_widget_free do chamador). 0 = abriu */
int  pk_soulhelp_open(PkWidgetSys *ws, PkMainGame *mg, int soul);

#endif /* PK_SOULROW_H */
