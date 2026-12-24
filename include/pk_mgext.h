#ifndef PK_MGEXT_H
#define PK_MGEXT_H

/* Parte do jogo principal chamada pelos comandos e condicoes do pk_chobi_ext.inc (sem GL):
 *  - condicoes: SeenFirstPlayHelp (save +0x17a) (TrickOveruse e do pk_trickui),
 *    FamAlcoholPercent, ChallengeCanAdvance5/10 (AdvanceCondition ligada, custo <= moedas e
 *    LevelWinCount + 1 + n <= 99), ChallengeBGMLevel;
 *  - telas: ShowGrowthScreen/LeftOnly, ShowLevelUp, ShowEnding, HideEnding (pk_growth.h);
 *  - trilha: BCS_AudioDirector_MainGame 0x144d4c090 (partida = BattleBGMByAlcohol pelo alcool da Fam, 0x144de6b40, 2 s;
 *    busca = SearchBGM do nivel, derrota = LoseSearchBGM bgm160 do BP_MainGame_AudioDirector, 1 s). */
#include "pk_maingame.h"

/* prop = nome da condicao sem o prefixo; 0 = achou */
int  pk_mgext_get(const PkMainGame *m, const char *prop, double *out);
/* 1 = tratado; senao loga [UNIMPLEMENTED] */
int  pk_mgext_set(PkMainGame *m, const char *prop, double v);
/* comando com tela: phase 0 comeca, 1 a cada quadro. 1 = terminou, 0 = espera, -1 = nao e daqui */
int  pk_mgext_cmd(PkMainGame *m, const PkChobiCmd *k, int phase, float t, int next);
/* trilha de fundo da fase: search 0 partida, 1 busca vencida (ou EventScene), 2 busca perdida, -1 nenhuma */
void pk_mgext_bgm(PkMainGame *m, int search);

#endif /* PK_MGEXT_H */
