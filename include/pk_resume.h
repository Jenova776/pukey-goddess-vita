#ifndef PK_RESUME_H
#define PK_RESUME_H

/* Busca em andamento no save (BCS_SearchSaveState), sem GL.
 *  - gravada em todo save feito durante a busca que nao e EventScene (0x144e20ec0): bInProgress, bWin, buscas restantes,
 *    almas por ponto, coelhos (ponto, recado, achado), alcool da Fam;
 *  - Continuar roda CS_Search_Continue: CanResumeSearch (0x144e181a0: bInProgress) -> ResumeSearchMode (0x144e1e040), que
 *    repoe tudo sem novo sorteio e sem DecreaseLP (GA_SearchMode_Player_StartFromLose testa SearchResumed); senao
 *    StartMainGame.
 * A alma ja comprada sai do sorteio na hora da compra, para o save seguinte nao a oferecer de novo. */

#include "pk_rabbit.h"
#include "pk_save.h"
#include "pk_soul.h"

typedef struct {
    int          win, left, fam_alcohol, nrab;
    PkRabbitDraw rab[PK_RABBIT_MAX];
    uint8_t      found[PK_RABBIT_MAX];
} PkResume;

void pk_resume_export(PkSave *sv, const PkSoulSys *ss, const PkResume *r);
/* 0 = havia busca em andamento: preenche r e ss->assign */
int  pk_resume_apply(const PkSave *sv, PkSoulSys *ss, PkResume *r);

#endif /* PK_RESUME_H */
