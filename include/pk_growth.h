#ifndef PK_GROWTH_H
#define PK_GROWTH_H

/* Tela de crescimento (WB_GameOver, BCS_GrowthScreenWidget) e tela de final (WB_Ending, BCS_EndingWidget). Sem GL.
 *
 * WB_GameOver (bytecode): Construct -> botao Pular desligado; so escolha (desafio) -> esconde VerticalBox/SkipButton, 0,2 s,
 * escolha; senao Init do gauge com TotalXP/nivel atuais, FadeIn (bPlayFadeIn; GA GameOver = falso), 0,2 s, um StatusUp por
 * parametro (GetLevelParams 0x144e03c10, tabela 0x14793c9e0: AlcoholMax, TrickCount, HandLimit, LP), AddBattleXP(RunAlcohol)
 * (0x144e05570), Gauge.StartUpdate, AsyncSave, Pular ligado.
 * WB_GameOver_Gauge: timer de 0,05 s, 1 XP por passo; Need = tabela acumulada (GetCumulativeXPTable); XP == Need[nivel] ->
 * nivel++, OnLevelUp, animacao LevelUp a 0,5x, SEs LevelUp + LevelCountUp; SEs ExpGauge_Loop / ExpGauge_Stop.
 * Fim: 0,2 s -> bLevelUpOnly ? NotifyGrowthFinished : escolha (esq. SYS_05BTN_END_000, dir. SYS_05BTN_TTL_000 ou RetryText;
 * bHideRetryButton 0x144d872c0 = sem mao direita), eventos Fast -> FadeOut a 0,5x -> FadeOut da escolha -> 0,6 s -> resultado.
 * ShowLevelUp 0x144d890b0: bLevelUpOnly; ao terminar WB_LevelUpOk (0x144d89ac0) e, ao fechar, tela escondida por 0,5 s
 * (0x144d88b00).
 *
 * WB_Ending: 0x144d99e70 (Show), 0x144d99770 (Hide), 0x144d99b30 (zoom/foco -> regiao da textura). */

#include "pk_maingame.h"

enum { PKGR_GAME_OVER = 0, PKGR_SCREEN, PKGR_LEFT_ONLY, PKGR_LEVEL_UP, PKGR_CHOICE_ONLY };
enum { PKGR_RUNNING = 0, PKGR_FINISHED, PKGR_RETRY, PKGR_TITLE };

/* retry_key = chave do texto da mao direita ("" = padrao). 0 ou <0. */
int  pk_growth_open(PkMainGame *m, int kind, const char *retry_key);
void pk_growth_close(PkMainGame *m);
/* devolve PKGR_*; ao sair de RUNNING a tela segue aberta ate pk_growth_close */
int  pk_growth_update(PkMainGame *m, float dt);
PkWidgetSys *pk_growth_ws(PkMainGame *m);      /* tela a desenhar ou NULL (abaixo da escolha) */
PkWidgetSys *pk_growth_ok_ws(PkMainGame *m);   /* WB_LevelUpOk por cima ou NULL */

/* ShowEnding: chaves de texto; layout 1 = Full */
typedef struct {
    const char *image, *heading, *voice, *name;
    float       fade, zoom, focus[2];
    int         full;
} PkEndingArgs;
int  pk_ending_show(PkMainGame *m, const PkEndingArgs *a);
void pk_ending_hide(PkMainGame *m, float fade, float keep_back);
int  pk_ending_busy(PkMainGame *m);            /* 1 = fade em andamento (Wait) */
void pk_ending_update(PkMainGame *m, float dt);
void pk_ending_close(PkMainGame *m);
PkWidgetSys *pk_ending_ws(PkMainGame *m);      /* ou NULL */

#endif
