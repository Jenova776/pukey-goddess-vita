#ifndef PK_CREDITS_H
#define PK_CREDITS_H
/* Tela de creditos do titulo: WB_Credits / BCS_CreditsDialog, aberta por OpenCreditsDialog(WB_Credits, ZOrder 120). Do exe:
 *   ctor 0x144e817a0: WheelScrollAmount 120, HoldScrollSpeed 900, StickDeadZone 0,2; RollData = DA_StaffRoll;
 *   Construct 0x144e81e90: BCS_StaffRollWidget no RollArea em modo de rolagem manual (0x144e85260), comeca no topo;
 *   conteudo = 40 + linhas + 40 (ctor 0x144d31360: +0x374 / +0x378), limite 0x144e85150;
 *   Tick 0x144e826f0: cima/baixo e analogicos somam HoldScrollSpeed * dt * altura / 1080; barra = 1 - pos / limite;
 *   teclas 0x144e82490: PageUp/PageDown = uma altura (aqui L/R). Voltar: O, X no botao (unico foco) ou toque. */
#include "pk_overlay.h"
#include "pk_widget.h"

typedef struct {
    PkWidgetSys ws;
    PkOverlay  *roll;       /* lista de desenho recortada na area area[] */
    float       area[4];    /* x, y, w, h do RollArea (1920x1080) */
    float       pos, max;
} PkCredits;

int  pk_credits_open(PkCredits *c, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host);
void pk_credits_close(PkCredits *c);
/* axis: -1..1 (cima/baixo segurado ou analogico); page: -1/1; tap/hold em (tx, ty). Devolve 1 = fechar */
int  pk_credits_input(PkCredits *c, float dt, float axis, int page, int back, int tap, int hold, float tx, float ty);
#endif
